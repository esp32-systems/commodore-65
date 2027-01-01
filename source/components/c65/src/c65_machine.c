// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_machine.c
//      Purpose :   The Commodore 65 : memory, the CPU, and running a scanline at a time.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's C65 emulator (targets/c65/commodore_65.c), by LGB (Gabor
//      Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "c65_module_local.h"
#include "c65_c64.h"
#include "vic3_module.h"
#include "vic_module.h"
#include "drives_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

uint8_t *c65Memory;
uint8_t *c65Expansion = NULL;
uint8_t c65ExpansionControl = 0;

//
//      The expansion RAM (the RAM Expansion Controller, C65 specification 2.8) : 1MB. The
//      CPU sees 512K of it at $80000-$FFFFF, the half bit 3 of its register ($D0A0) picks ;
//      the DMA controller sees all of it at $400000 (repeated, to 8MB), where the ROM
//      looks for it.
//
//      Its other three bits are the VIC-III's : bit 2 set, it sees 128K of the expansion
//      RAM in place of the RAM (colour RAM too), the upper 256K of a half : bit 0 picks
//      the half, bit 1 the 128K. This is the specification's table ; its PAL equations
//      have bit 0 as the enable and bit 2 as the half. Nothing known uses them.
//
#define CPU_WINDOW      (0x80000)                                                   // 512K
#define IS_EXPANSION(p) ((p) >= C65_EXPANSION_START && (p) <= 0xFFFFF && c65Expansion != NULL)
#define EXPANSION(p)    c65Expansion[(p) - C65_EXPANSION_START + ((c65ExpansionControl & 8) ? CPU_WINDOW : 0)]
#define DMA_EXPANSION   (0x400000)
#define IS_DMA_EXPANSION(p) ((p) - DMA_EXPANSION < DMA_EXPANSION && c65Expansion != NULL)

static void _SetPages(bool all);
static void _SetTurbo(bool on);

/**
 * @brief      Write the RAM expansion controller's register ($D0A0).
 *
 * @param[in]  data  The value (4 bits)
 */
void C65SetExpansionControl(uint8_t data) {
    c65ExpansionControl = data & 15;
    _SetPages(true);                                                                // (Which half the CPU sees.)
    if (c65Expansion == NULL || !(data & 4)) { VIC3SelectRAM(NULL);return; }
    VIC3SelectRAM(c65Expansion + ((data & 1) ? CPU_WINDOW : 0) + 0x40000 + ((data & 2) ? 0x20000 : 0));
}

int64_t c65Clock = 0;                                                               // Cycles of the 1MHz clock, ever
bool c65Turbo = false;

static uint32_t readMap[16],writeMap[16];                                           // Added to an address, for each 4K
static uint32_t mapMask,mapLow,mapHigh;                                             // MAP's mask and offsets
static uint8_t notMemory;                                                           // CPU_POINTER for I/O and nothing
static int cyclesPerLine = VIC3_FAST_CYCLES,cyclesOver;
static int trapFunction = -1;                                                       // The ROM's patches : one has stored to $D6Fn
static bool irqCIA,irqVIC;
static int nmiLevel;                                                                // 1 CIA2, 2 RESTORE

// *******************************************************************************************
//
//                                  The memory, as the CPU sees it
//
// *******************************************************************************************

//
//      Most memory is reached through readPage and writePage : for each 4K, where address 0
//      would be if all of it were like that 4K, so an address is just added. They are NULL if
//      the 4K isn't all plain memory (I/O, or ROM to write) ; that goes by readMap and
//      writeMap. $00 and $01 are never written directly, as they may be the CPU port.
//
static uint8_t *readPage[16],*writePage[16];

static __attribute__((noinline)) KEEPINRAM(uint8_t _ReadOther(uint16_t a)) {
    uint32_t p = readMap[a >> 12] + a;
    if (p < MEMORY_SIZE) return c65Memory[p];
    if (p >= IO_START) return C65IORead(p);
    return C65ReadPhysical(p & 0xFFFFF);
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a) {
    const uint8_t *page = readPage[a >> 12];
    return __builtin_expect(page != NULL,1) ? page[a] : _ReadOther(a);
}

static __attribute__((noinline)) KEEPINRAM(void _WriteOther(uint16_t a,uint8_t d)) {
    uint32_t p = writeMap[a >> 12] + a;
    if (p >= 2 && p < C65_RAM_SIZE) c65Memory[p] = d;
    else if (p >= IO_START) C65IOWrite(p,d);
    else if (p == 0 && (d & 0xFE) == 0x40) _SetTurbo(d & 1);                        // As the MEGA65 : 64 or 65, not the port.
    else C65WritePhysical(p & 0xFFFFF,d);
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d) {
    uint8_t *page = writePage[a >> 12];
    if (__builtin_expect(page != NULL && a >= 2,1)) page[a] = d; else _WriteOther(a,d);
}

//
//      A read-modify-write writes I/O twice, the old value then the new (as xemu, and the
//      6502 : some programs rely on it).
//
static __attribute__((noinline)) KEEPINRAM(void _WriteRMWOther(uint16_t a,uint8_t old,uint8_t d)) {
    uint32_t p = writeMap[a >> 12] + a;
    if (p >= IO_START) C65IOWrite(p,old);
    _WriteOther(a,d);
}

static inline __attribute__((always_inline)) void _WriteRMW(uint16_t a,uint8_t old,uint8_t d) {
    uint8_t *page = writePage[a >> 12];
    if (__builtin_expect(page != NULL && a >= 2,1)) page[a] = d; else _WriteRMWOther(a,old,d);
}

//
//      Where the CPU reads an address, for the debugger (and its instructions : I/O is
//      never run, so the debugger reads it without the side effects of reading I/O).
//
static __attribute__((noinline)) uint8_t *_Pointer(uint16_t a) {
    uint32_t p = readMap[a >> 12] + a;
    if (p < MEMORY_SIZE) return c65Memory + p;
    if (IS_EXPANSION(p)) return &EXPANSION(p);                                      // (Code can run there.)
    notMemory = 0xFF;
    return &notMemory;
}

//
//      An instruction's 3 bytes, if they are all in one plain 4K (else NULL).
//
static inline __attribute__((always_inline)) const uint8_t *_Code(uint16_t a) {
    const uint8_t *page = readPage[a >> 12];
    return __builtin_expect(page != NULL && (a & 0xFFF) <= 0xFFD,1) ? page + a : NULL;
}

/**
 * @brief      Work out readPage and writePage from readMap and writeMap.
 *
 * @param[in]  all  All of them, not just those whose map has changed
 */
static uint8_t *_FindPage(int n,uint32_t offset,uint32_t limit) {
    uint32_t first = offset + (n << 12),last = first + 0xFFF;                       // (MAP moves by 256s, so it can be
    if (last < limit) return c65Memory + offset;                                    // part one thing, part another.)
    if (first >= C65_EXPANSION_START && last <= 0xFFFFF && c65Expansion != NULL) return &EXPANSION(first) - (n << 12);
    return NULL;
}

static KEEPINRAM(void _SetPages(bool all)) {
    static uint32_t readWas[16],writeWas[16];
    for (int n = 0;n < 16;n++) {
        if (all || readMap[n] != readWas[n]) {
            readWas[n] = readMap[n];readPage[n] = _FindPage(n,readMap[n],MEMORY_SIZE);
        }
        if (all || writeMap[n] != writeWas[n]) {
            writeWas[n] = writeMap[n];writePage[n] = _FindPage(n,writeMap[n],C65_RAM_SIZE);
        }
    }
}

static void _Map(uint8_t a,uint8_t x,uint8_t y,uint8_t z) {
    mapLow = (a << 8) | ((x & 15) << 16);
    mapHigh = (y << 8) | ((z & 15) << 16);
    mapMask = (z & 0xF0) | (x >> 4);
    C65ApplyMemoryConfig();
}

#define CPU_READ(a)             _Read(a)
#define CPU_WRITE(a,d)          _Write(a,d)
#define CPU_WRITE_RMW(a,o,d)    _WriteRMW(a,o,d)
#define CPU_FETCH(a)            (*_Pointer(a))
#define CPU_POINTER(a)          _Pointer(a)
#define CPU_CODE(a)             _Code(a)
#define CPU_MAP(a,x,y,z)        _Map(a,x,y,z)
#include "cpu_execute.h"

//
//      A real C65's C64 mode is its 4510 and VIC-III. That is only if it is asked for : otherwise it is a C64
//      (c65_c64.c). Two of the ROM's routines are patched (c65_patches.c) to say which mode it is.
//
static bool only4510 = false,startC64 = false,wantC65 = false;

void C65SetOnly4510(bool only) { only4510 = only; }                                 // From the next time C64 mode starts
bool C65GetOnly4510(void) { return only4510; }
void C65WantC65Mode(void) { wantC65 = true; }                                       // After this frame

/**
 * @brief      Write a physical address : the CPU port at 0 and 1, RAM, and not the ROM.
 */
void C65WritePhysical(uint32_t address,uint8_t data) {
    if (address < 2) {
        bool change = (c65Memory[address] & 7) != (data & 7);
        c65Memory[address] = data;
        if (change) C65ApplyMemoryConfig();
    } else if (address < C65_RAM_SIZE) {
        c65Memory[address] = data;
    } else if (IS_EXPANSION(address)) {
        EXPANSION(address) = data;
    }
}

uint8_t c65FramesDrawn = 0;

/**
 * @brief      Read or write memory as the CPU sees it now, I/O included (for the control
 *             link : between frames, not while the CPU runs).
 */
uint8_t C65ReadCPU(uint16_t address) { return _Read(address); }
void C65WriteCPU(uint16_t address,uint8_t data) { _Write(address,data); }

/**
 * @brief      The same without I/O, and for whichever CPU is running : for the debugger and the control link.
 */
uint8_t C65Peek(uint16_t address) { return C64IsOn() ? C64Peek(address) : *_Pointer(address); }
uint8_t *C65Pointer(uint16_t address) { return _Pointer(address); }
void C65Poke(uint16_t address,uint8_t data) {
    if (C64IsOn()) { C64Poke(address,data);return; }
    const uint32_t p = writeMap[address >> 12] + address;
    if (p < IO_START) _Write(address,data);
}

void C65WritePhysicalMemory(uint32_t address,uint8_t data) {
    C65WritePhysical(address & 0xFFFFF,data);
}

/**
 * @brief      The text screen : its characters (screen codes), 40 or 80 by 25.
 *
 * @return     false if it is not a text mode.
 */
bool C65GetTextScreen(uint8_t **chars,int *columns,int *rows) {
    if (!C64IsOn()) return VIC3GetTextScreen(chars,columns,rows);
    if (vic.reg[0x11] & 0x60) return false;
    *chars = (uint8_t *)vic.memory + (vic.reg[0x18] >> 4) * 0x400;*columns = 40;*rows = 25;
    return true;
}

/**
 * @return     true if the text screen says READY. (BASIC has started).
 */
bool C65IsReady(void) {
    static const uint8_t ready[] = { 18,5,1,4,25,46 };                              // "READY." as screen codes
    uint8_t *chars;
    int columns,rows;
    if (!C65GetTextScreen(&chars,&columns,&rows)) return false;
    for (int i = 0;i + 6 <= columns * rows;i++) if (memcmp(chars + i,ready,6) == 0) return true;
    return false;
}

/**
 * @brief      Read a physical address (as the DMA controller does).
 */
uint8_t C65ReadPhysical(uint32_t address) {
    if (address < MEMORY_SIZE) return c65Memory[address];
    if (IS_EXPANSION(address)) return EXPANSION(address);
    return 0xFF;
}

//
//      The DMA controller's addresses are 23 bits : the expansion RAM is also at $400000 up,
//      where the ROM looks for it (repeated every 1MB). Nothing else is above 1MB.
//
static uint8_t _DMAReadMemory(uint32_t a) {
    if (IS_DMA_EXPANSION(a)) return c65Expansion[(a - DMA_EXPANSION) % C65_EXPANSION_SIZE];
    return (a <= 0xFFFFF) ? C65ReadPhysical(a) : 0xFF;
}

/**
 * @brief      Work out what each 4K of the CPU's 64K is, from MAP, the CPU port ($00,$01,
 *             the C64's ROM and I/O switching) and the VIC-III's ROM bits (register $30).
 *             Called whenever one of them changes.
 */
void C65ApplyMemoryConfig(void) {
    #define SET(n,v)    readMap[n] = writeMap[n] = (v)
    uint8_t cp = c65Memory[1] | ~c65Memory[0];                                      // The port's outputs
    uint8_t rom = VIC3Register(0x30);
    uint32_t low = mapLow,high = mapHigh;
    for (int i = 0;i < 8;i++) SET(i,(mapMask & (1 << (i >> 1))) ? low : 0);        // $0000-$7FFF
    if (rom & 8) { SET(8,0x30000);SET(9,0x30000); }                                 // $8000-$9FFF
    else { uint32_t v = (mapMask & 16) ? high : 0;SET(8,v);SET(9,v); }
    if (rom & 16) { SET(10,0x30000);SET(11,0x30000); }                              // $A000-$BFFF : BASIC
    else if (mapMask & 32) { SET(10,high);SET(11,high); }
    else {
        SET(10,0);SET(11,0);
        if ((cp & 3) == 3) readMap[10] = readMap[11] = 0x20000;
    }
    if (rom & 32) SET(12,0x20000);                                                  // $C000-$CFFF
    else SET(12,(mapMask & 64) ? high : 0);
    if (mapMask & 64) SET(13,high);                                                 // $D000-$DFFF : I/O
    else if ((cp & 7) > 4) SET(13,IO_VIRTUAL);
    else { SET(13,0);if (cp & 3) readMap[13] = 0x20000; }
    if (rom & 128) { SET(14,0x30000);SET(15,0x30000); }                             // $E000-$FFFF : KERNAL
    else if (mapMask & 128) { SET(14,high);SET(15,high); }
    else {
        SET(14,0);SET(15,0);
        if ((cp & 3) > 1) readMap[14] = readMap[15] = 0x20000;
    }
    #undef SET
    _SetPages(false);
}

// *******************************************************************************************
//
//                                      Interrupts
//
// *******************************************************************************************

static bool irqUART = false;

static void _SetIRQ(void) {
    CPUSetIRQ(irqCIA || irqVIC || irqUART);
}

static void KEEPINRAM(_Interrupt1)(bool on,bool early) {
    if (C64IsOn()) { C64Interrupt1(on,early);return; }
    irqCIA = on;_SetIRQ();
}
static void _VICInterrupt(bool on) { irqVIC = on;_SetIRQ(); }

//
//      NMI is an edge : CIA2 or RESTORE going active, when neither was.
//
static void _SetNMI(int mask,bool on) {
    int level = on ? (nmiLevel | mask) : (nmiLevel & ~mask);
    if (nmiLevel == 0 && level != 0) CPUNMI();
    nmiLevel = level;
}

static void _Interrupt2(bool on,bool early) { if (C64IsOn()) C64Interrupt2(on,early); else _SetNMI(1,on); }

/**
 * @brief      The UART's interrupt lines.
 *
 * @param[in]  irq   IRQ on
 * @param[in]  nmi   NMI on
 */
void C65UartInterrupts(bool irq,bool nmi) {
    irqUART = irq;_SetIRQ();
    _SetNMI(4,nmi);
}

// *******************************************************************************************
//
//                                  The chips' connections
//
// *******************************************************************************************

static uint8_t _KeysA(void) { return KEYReadA(CIAOutA(&cia1),CIAOutB(&cia1)); }
static uint8_t _KeysB(void) { return KEYReadB(CIAOutA(&cia1),CIAOutB(&cia1),C64IsOn() ? 0xFF : c65PortD607); }
static void _KeysChanged(void) { if (C64IsOn()) C64KeysChanged(); }

static uint8_t KEEPINRAM(_SerialA)(void) {
    if (C64IsOn()) return C64SerialIn();
    const uint8_t out = CIAOutA(&cia2);
    return (out & 0x3F) | ((out & 0x10) ? 0 : 0x40) | ((out & 0x20) ? 0 : 0x80);
}
static uint8_t _UserB(void) { return CIAOutB(&cia2); }                              // Inputs pulled up
static void KEEPINRAM(_PortChanged)(void) {
    if (C64IsOn()) C64PortChanged(); else VIC3SelectBank(~CIAOutA(&cia2) & 3);
}

//
//      Turbo is the MEGA65's : POKE 0,65 runs only the CPU (and the DMA) faster, POKE 0,64
//      stops it. It is more cycles in each line, up to 40MHz, so the raster, the CIAs and the
//      SIDs keep their speed (flat out, everything is faster). It is as many as there is time
//      for (_AdjustTurbo) : a PC has it for them all, the board doesn't.
//
#define TURBO_MAX       (2564)                                                      // Cycles a line : 40MHz
#ifdef RUNTIME
#define TURBO_START     (TURBO_MAX)
#else
#define TURBO_START     (VIC3_FAST_CYCLES * 2)
#endif

static bool vicFast = true;                                                         // Register $31's FAST
static int turboCycles = TURBO_START;

static void _SetSpeed(void) {
    cyclesPerLine = c65Turbo ? turboCycles : vicFast ? VIC3_FAST_CYCLES : VIC3_SLOW_CYCLES;
    CPUSetSlow(!c65Turbo && !vicFast);
}

static void _SpeedChanged(bool fast) {
    vicFast = fast;
    _SetSpeed();
}

static void _SetTurbo(bool on) {
    c65Turbo = on;
    _SetSpeed();
    CPUStopExecution();                                                             // (The rest of the line at this speed.)
}

void C65SetTurbo(bool on) { if (C64IsOn()) c65Turbo = on; else _SetTurbo(on); }
bool C65GetTurbo(void) { return c65Turbo; }

/**
 * @brief      After a frame : change turbo's speed for what is left of the time.
 *
 * @param[in]  taken  Microseconds the frame took, and
 * @param[in]  most   what it can take
 */
void C65AdjustTurbo(int taken,int most) {
    if (C64IsOn()) { C64AdjustTurbo(taken,most);return; }
    if (!c65Turbo || taken <= 0) return;
    int better = (int)((int64_t)turboCycles * most / taken);
    if (better > turboCycles + turboCycles / 32) better = turboCycles + turboCycles / 32; // Slowly up, but straight down.
    turboCycles = (better < VIC3_FAST_CYCLES) ? VIC3_FAST_CYCLES : (better > TURBO_MAX) ? TURBO_MAX : better;
    _SetSpeed();
}

//
//      The DMA controller's memory.
//
static uint8_t _DMAReadIO(uint32_t a) { return C65IORead(a); }
static void _DMAWriteIO(uint32_t a,uint8_t d) { C65IOWrite(a,d); }
static void _DMAWriteMemory(uint32_t a,uint8_t d) {
    if (IS_DMA_EXPANSION(a)) c65Expansion[(a - DMA_EXPANSION) % C65_EXPANSION_SIZE] = d;
    else if (a <= 0xFFFFF) C65WritePhysical(a,d);                                   // (Not above 1MB : nothing there.)
}

//
//      Where count bytes from a are, if the two above would just read (or write) them there :
//      not $00 and $01 (the CPU port) or the ROM, to write. Else NULL.
//
static uint8_t *_DMAMemory(uint32_t a,int count,bool write) {
    uint32_t last = a + count - 1;
    if (last < (write ? C65_RAM_SIZE : MEMORY_SIZE)) return (write && a < 2) ? NULL : c65Memory + a;
    if (IS_DMA_EXPANSION(a) && IS_DMA_EXPANSION(last)) {
        uint32_t offset = (a - DMA_EXPANSION) % C65_EXPANSION_SIZE;
        return offset + count <= C65_EXPANSION_SIZE ? c65Expansion + offset : NULL;
    }
    if (IS_EXPANSION(a) && IS_EXPANSION(last)) return &EXPANSION(a);
    return NULL;
}

// *******************************************************************************************
//
//                                      Set up and run
//
// *******************************************************************************************

/**
 * @brief      Make the machine. Its memory is internal, so this is done before the network and USB have had time to
 *             break that up. Then it is given its ROMs, and reset.
 *
 * @return     false if there is not the memory for it.
 */
bool C65Initialise(void) {
    #ifndef RUNTIME
    c65Memory = heap_caps_malloc(MEMORY_SIZE,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); // PSRAM is slower.
    if (c65Memory == NULL) c65Memory = heap_caps_malloc(MEMORY_SIZE,MALLOC_CAP_SPIRAM);
    c65Expansion = heap_caps_malloc(C65_EXPANSION_SIZE,MALLOC_CAP_SPIRAM);          // (Only reached by the slower paths)
    #else
    c65Memory = malloc(MEMORY_SIZE);c65Expansion = malloc(C65_EXPANSION_SIZE);
    #endif
    if (c65Memory == NULL) return false;
    if (c65Expansion == NULL) LOG("No memory for the expansion RAM"); else memset(c65Expansion,0xFF,C65_EXPANSION_SIZE);
    cia1.inA = _KeysA;cia1.inB = _KeysB;cia1.changed = _KeysChanged;cia1.setInterrupt = _Interrupt1;
    cia2.inA = _SerialA;cia2.inB = _UserB;cia2.changed = _PortChanged;cia2.setInterrupt = _Interrupt2;
    static const VIC3ACCESS access = { _VICInterrupt,C65ApplyMemoryConfig,_SpeedChanged };
    VIC3Initialise(&access,c65Memory);
    if (!C64Initialise()) return false;
    C65FDCInitialise();
    return true;
}

/**
 * @brief      Give it its ROMs.
 *
 * @param[in]  system   The C65's, 128K. It is copied
 * @param[in]  rom1541  A 1541's, 16K. It has to stay
 */
void C65SetROMs(const uint8_t *system,const uint8_t *rom1541) {
    memcpy(c65Memory + C65_RAM_SIZE,system,C65_ROM_SIZE);
    C65PatchROM(c65Memory + C65_RAM_SIZE);
    C65PatchDrives(c65Memory + C65_RAM_SIZE);
    static const DMAACCESS dma = { _DMAReadMemory,_DMAWriteMemory,_DMAReadIO,_DMAWriteIO,_DMAMemory };
    DMAInitialise(&dma,system);
    C64Set1541(rom1541);
}

static void _SetSIDs(bool c64) {                                                    // $D400 on the right and $D440 on the left,
    SIDCHIP chip;                                                                   // or in C64 mode, one in the middle
    SIDGetChip(0,&chip);chip.left = c64 ? 255 : 0;chip.right = 255;SIDSetChip(0,&chip);
    chip.address = c64 ? 0 : SID_USUAL + 0x40;chip.left = 255;chip.right = 0;SIDSetChip(1,&chip);
}

/**
 * @brief      Turn it off and on, so nothing of the last program is in its 128K : in C64 mode the KERNAL starts what is at
 *             $8000 if it has CBM80 there. (The expansion RAM is left.) For START_C64 the 4510 goes straight to the C64 KERNAL's reset, as GO64 does.
 */
void C65Reset(C65START start) {
    C64Stop();
    memset(c65Memory,0xFF,C65_RAM_SIZE);
    c65Memory[0] = c65Memory[1] = 0xFF;
    mapMask = mapLow = mapHigh = 0;
    VIC3Reset();
    CIASet8521(true);CIAReset(&cia1);CIAReset(&cia2);
    DMAReset();
    _SetSIDs(false);SIDReset(c65Clock);
    C65FDCReset();
    DRVReset();
    C65UartReset();
    C65SetExpansionControl(0);
    c65PortD607 = 0xFF;
    irqCIA = irqVIC = false;nmiLevel = 0;
    cpu4510.lines = 0;
    startC64 = wantC65 = false;trapFunction = -1;
    _SpeedChanged(true);
    cyclesOver = 0;
    KEYUpdate();
    C65ApplyMemoryConfig();
    CPUReset();
    if (start == START_C64) cpu4510.pc = C64_RESET;
    #ifdef CPU_DEBUGGER
    DBGAfterReset();
    #endif
    C65Starting(start == START_C65);
}

uint64_t c65Cycles;                                                                 // The CPU's cycles, ever (the DMA's too)

void C65DriveTrapRequest(int function) {
    trapFunction = function;
    CPUStopExecution();
}

static void _DriveTrap(void) {
    const int f = trapFunction;
    trapFunction = -1;
    const uint16_t at = cpu4510.pc - 3;
    if (f >= C65_TRAP_C65MODE) {                                                    // Not a drive's : C65 or C64 mode.
        if (at == C65_MODE_CODE + (f - C65_TRAP_C65MODE) * 6) startC64 = f == C65_TRAP_C64MODE && !only4510;
        return;
    }
    const bool c64 = at == c65DriveTraps[1][f];
    if (!c64 && at != c65DriveTraps[0][f]) return;
    const uint16_t zp = cpu4510.b << 8;
    if (f < 2) {                                                                    // "Not the C65's own drive" : so LOAD doesn't
        const uint16_t flag = zp | (c64 ? 0xC0 : 0xA2);                             // use its DOS.
        _Write(flag,_Read(flag) | 0x80);
    }
    uint8_t st;
    const uint8_t a = DRVTrap(f,cpu4510.a,&st);
    if (!(st & 0x80)) C65DriveBusy();                                               // (Not for a missing unit)
    if (st != 0) _Write(zp | 0x90,_Read(zp | 0x90) | st);
    if (c64) cpu4510.p &= ~CPU_P_I;                                                 // The C64's all end with CLI, and programs
                                                                                    // rely on it (Turrican).
    cpu4510.a = a;                                                                  // As if the routine ended with LDA : callers
    cpu4510.p &= ~(CPU_P_C | CPU_P_N | CPU_P_Z);                                    // test the byte by the flags.
    if (a == 0) cpu4510.p |= CPU_P_Z;
    if (a & 0x80) cpu4510.p |= CPU_P_N;
}

/**
 * @brief      Run a scanline : the VIC-III draws it (with the registers as they are at its start, and raises its
 *             raster interrupt), then the CPU (or the DMA controller, which stops it) runs a line's cycles.
 *
 * @return     true at the end of a frame.
 */
static KEEPINRAM(bool _RunScanline(void)) {
    const bool endFrame = VIC3RenderScanline();
    if (endFrame) cpu4510.frameStart = cpu4510.totalCycles;                         // (Line 0, before its cycles.)
    c65Clock += C65_LINE;                                                           // The CIAs' line is before the CPU's, so a timer's
    while (CIANext() <= c65Clock) CIARun(c65Clock);                                 // interrupt is seen in the line it is in.
    while (cyclesOver < cyclesPerLine && !startC64) {
        if (DMAIsBusy()) {
            const int cycles = DMARun(cyclesPerLine - cyclesOver);
            cyclesOver += cycles;
            cpu4510.frameStart -= cycles;                                           // (In the frame's cycles, not the CPU's.)
        } else {
            cyclesOver += CPUExecute(cyclesPerLine - cyclesOver);
            if (trapFunction >= 0) _DriveTrap();
        }
    }
    c65Cycles += cyclesOver;
    cyclesOver -= cyclesPerLine;
    if (cyclesOver > VIC3_FAST_CYCLES || cyclesOver < 0) cyclesOver = 0;            // (Turbo turned off part way through.)
    c65Cycles -= cyclesOver;
    C65UartUpdate();
    return endFrame;
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  Show it
 */
void C65RunFrame(bool draw) {
    if (draw) c65FramesDrawn++;
    if (C64IsOn()) C64RunFrame(draw);
    else {
        KEYUpdate();
        _SetNMI(2,KEYRestore());
        VIC3SkipDrawing(!draw);
        while (!_RunScanline() && !startC64) { }
        CIAFrame(&cia1);CIAFrame(&cia2);
        SIDAdvance(c65Clock);
        if (startC64) { startC64 = false;_SetSIDs(true);C64Start(); }
    }
    if (wantC65) C65Reset(START_C65);
}

void C65PressNMI(void) { if (C64IsOn()) C64PressNMI(); else CPUNMI(); }
int C65FrameCycle(void) { return C64IsOn() ? C64FrameCycle() : (int)(cpu4510.totalCycles - cpu4510.frameStart); }
uint8_t C65PeekIO(uint16_t a) { return C64IsOn() ? C64ReadIO(a) : C65IORead(IO_VIRTUAL + a); }
void C65PokeIO(uint16_t a,uint8_t d) { if (C64IsOn()) C64WriteIO(a,d); else C65IOWrite(IO_VIRTUAL + a,d); }
