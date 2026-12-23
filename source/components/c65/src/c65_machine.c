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
#include "sound_module.h"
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
    if (c65Expansion == NULL || !(data & 4)) { VICSelectRAM(NULL);return; }
    VICSelectRAM(c65Expansion + ((data & 1) ? CPU_WINDOW : 0) + 0x40000 + ((data & 2) ? 0x20000 : 0));
}

CIASTATE c65CIA1,c65CIA2;
SIDSTATE c65SID[2];

static uint32_t readMap[16],writeMap[16];                                           // Added to an address, for each 4K
static uint32_t mapMask,mapLow,mapHigh;                                             // MAP's mask and offsets
static uint8_t notMemory;                                                           // CPU_POINTER for I/O and nothing
static int cyclesPerLine = VIC_FAST_CYCLES,cyclesOver;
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
#define CPU_HAS_6510                                                                // (c65_6510.c, for C64 mode)
#define CPU_IS_ROM(a)           (readMap[(a) >> 12] + (a) - C65_RAM_SIZE < C65_ROM_SIZE)
#include "cpu_execute.h"

//
//      The same for the 6510 core, which is slower and in flash.
//
uint8_t C65FetchCPU(uint16_t address) {
    return *_Pointer(address);
}

void C65WriteCPUTwice(uint16_t address,uint8_t old,uint8_t data) {
    _WriteRMW(address,old,data);
}

//
//      In C64 mode, code in RAM is run by the 6510, unless it has been asked not to be
//      ($D6FF bit 1, or -4510) : a real C65 has only the 4510. Two of the ROM's routines are
//      patched (c65_patches.c) to say which mode it is : the C64 kernal's reset, and the C65's.
//
static bool c64Mode = false,only4510 = false;

void C65SetOnly4510(bool only) {
    if (only == only4510) return;
    only4510 = only;
    CPUSet6510(c64Mode && !only4510);
    CPUStopExecution();
}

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
bool c65FastMode = false;

static char resetTyping[64];                                                        // Typed after a reset, when ready
static bool resetPending = false,resetWasFast,resetCleared;                         // (Cleared : READY has gone.)

/**
 * @return     true if the text screen says READY. (BASIC has started).
 */
bool C65IsReady(void) {
    static const uint8_t ready[] = { 18,5,1,4,25,46 };                              // "READY." as screen codes
    uint8_t *chars;
    int columns,rows;
    if (!C65GetTextScreen(&chars,&columns,&rows)) return false;
    for (int i = 0;i + 6 <= columns * rows;i++) {
        if (memcmp(chars + i,ready,6) == 0) return true;
    }
    return false;
}

/**
 * @brief      Reset the C65 and, when BASIC is ready (starting flat out), type something.
 *
 * @param      text  What to type (as C65TypeText())
 */
void C65ResetAndType(const char *text) {
    strncpy(resetTyping,text,sizeof(resetTyping) - 1);resetTyping[sizeof(resetTyping) - 1] = '\0';
    if (!resetPending) resetWasFast = c65FastMode;
    resetPending = true;resetCleared = false;                                       // (The old screen says READY.
    c65FastMode = true;                                                             // until the ROM clears it.)
    C65Reset();
}

/**
 * @brief      Run flat out (frames as fast as they can be, drawn every 50th of a second),
 *             or at the C65's speed. Also bit 0 of $D6FF.
 */
void C65SetFast(bool fast) {
    c65FastMode = fast;
}

bool C65IsFast(void) {
    return c65FastMode;
}

//
//      The drives run it flat out while they are in use, and for half a second (of the
//      C65's time) after : a loader's gaps between files are covered.
//
static int driveBusyFrames = 0;

void C65DriveBusy(void) {
    driveBusyFrames = 25;
}

/**
 * @brief      Running flat out now : set so (C65SetFast()), or the drives are busy.
 */
bool C65IsRunningFast(void) {
    return c65FastMode || driveBusyFrames > 0;
}

/**
 * @brief      Read or write memory as the CPU sees it now, I/O included (for the control
 *             link : between frames, not while the CPU runs).
 */
uint8_t C65ReadCPU(uint16_t address) {
    return _Read(address);
}

void C65WriteCPU(uint16_t address,uint8_t data) {
    _Write(address,data);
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
    return VICGetTextScreen(chars,columns,rows);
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
    uint8_t rom = VICRegister(0x30);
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

static void _CIA1Interrupt(bool on) { irqCIA = on;_SetIRQ(); }
static void _VICInterrupt(bool on) { irqVIC = on;_SetIRQ(); }

//
//      NMI is an edge : CIA2 or RESTORE going active, when neither was.
//
static void _SetNMI(int mask,bool on) {
    int level = on ? (nmiLevel | mask) : (nmiLevel & ~mask);
    if (nmiLevel == 0 && level != 0) CPUNMI();
    nmiLevel = level;
}

static void _CIA2Interrupt(bool on) { _SetNMI(1,on); }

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

static uint8_t _CIA1InA(void) {
    return C65KeyboardReadA(c65CIA1.prb | ~c65CIA1.ddrb,c65CIA1.pra | ~c65CIA1.ddra);
}

static uint8_t _CIA1InB(void) {
    return C65KeyboardReadB(c65CIA1.pra | ~c65CIA1.ddra,c65CIA1.prb | ~c65CIA1.ddrb);
}

static void _CIA2OutA(uint8_t data) {                                               // The VIC bank
    VICSelectBank(~(data | ~c65CIA2.ddra) & 3);
}

static uint8_t _CIA2InA(void) {                                                     // (The serial bus, as xemu.)
    return (c65CIA2.pra & 0x3F) | ((~c65CIA2.pra << 2) & 0xC0);
}

static uint8_t _CIA2InB(void) {                                                     // Inputs pulled up
    return c65CIA2.prb | ~c65CIA2.ddrb;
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
#define TURBO_START     (VIC_FAST_CYCLES * 2)
#endif

static bool vicFast = true,turbo = false;                                           // Register $31's FAST ; POKE 0,65
static int turboCycles = TURBO_START;

static void _SetSpeed(void) {
    cyclesPerLine = turbo ? turboCycles : vicFast ? VIC_FAST_CYCLES : VIC_SLOW_CYCLES;
    CPUSetSlow(!turbo && !vicFast);
}

static void _SpeedChanged(bool fast) {
    vicFast = fast;
    _SetSpeed();
}

static void _SetTurbo(bool on) {
    turbo = on;
    _SetSpeed();
    CPUStopExecution();                                                             // (The rest of the line at this speed.)
}

bool C65IsTurbo(void) {
    return turbo;
}

/**
 * @brief      Before each frame : a few more cycles if they are being run in time, a lot
 *             fewer if not. (Late frames aren't drawn, so this settles with most drawn.)
 */
static void _AdjustTurbo(bool late) {
    if (!turbo || C65IsRunningFast()) return;
    turboCycles += late ? -(turboCycles / 16) : turboCycles / 64;
    if (turboCycles > TURBO_MAX) turboCycles = TURBO_MAX;
    if (turboCycles < VIC_FAST_CYCLES) turboCycles = VIC_FAST_CYCLES;
    _SetSpeed();
}

//
//      The sound task's source : the SIDs, $D400 on the right, $D440 on the left.
//
static void _SoundSource(int16_t *stereo,int frames) {
    memset(stereo,0,frames * 2 * sizeof(int16_t));
    SIDRender(&c65SID[1],stereo,frames,2);
    SIDRender(&c65SID[0],stereo + 1,frames,2);
}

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
 * @brief      Set up the machine, and reset it.
 *
 * @param[in]  rom   The 128K ROM
 *
 * @return     false if there is not the memory for it.
 */
bool C65Initialise(const uint8_t *rom) {
    #ifndef RUNTIME
    c65Memory = heap_caps_malloc(MEMORY_SIZE,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);    // Internal RAM : PSRAM is slower.
    if (c65Memory == NULL) c65Memory = heap_caps_malloc(MEMORY_SIZE,MALLOC_CAP_SPIRAM);
    #else
    c65Memory = malloc(MEMORY_SIZE);
    #endif
    if (c65Memory == NULL) return false;
    #ifndef RUNTIME                                                                 // The expansion RAM, in PSRAM (it is
    c65Expansion = heap_caps_malloc(C65_EXPANSION_SIZE,MALLOC_CAP_SPIRAM);          // only reached by the slower paths).
    if (c65Expansion == NULL) LOG("No memory for the expansion RAM");
    #else
    c65Expansion = malloc(C65_EXPANSION_SIZE);
    #endif
    if (c65Expansion != NULL) memset(c65Expansion,0xFF,C65_EXPANSION_SIZE);
    memset(c65Memory,0xFF,C65_RAM_SIZE);
    memcpy(c65Memory + C65_RAM_SIZE,rom,C65_ROM_SIZE);
    C65PatchROM(c65Memory + C65_RAM_SIZE);
    C65PatchDrives(c65Memory + C65_RAM_SIZE);

    static const VICACCESS vic = { _VICInterrupt,C65ApplyMemoryConfig,_SpeedChanged };
    VICInitialise(&vic,c65Memory);
    CIAInitialise(&c65CIA1,NULL,NULL,_CIA1InA,_CIA1InB,_CIA1Interrupt);
    CIAInitialise(&c65CIA2,_CIA2OutA,NULL,_CIA2InA,_CIA2InB,_CIA2Interrupt);
    static const DMAACCESS dma = { _DMAReadMemory,_DMAWriteMemory,_DMAReadIO,_DMAWriteIO,_DMAMemory };
    DMAInitialise(&dma,rom);
    SIDInitialise(&c65SID[0],SNDGetSampleFrequency());
    SIDInitialise(&c65SID[1],SNDGetSampleFrequency());
    C65FDCInitialise();
    C65Reset();
    SNDSetSource(_SoundSource);
    return true;
}

/**
 * @brief      Reset the machine.
 */
void C65Reset(void) {
    c65Memory[0] = c65Memory[1] = 0xFF;
    mapMask = mapLow = mapHigh = 0;
    VICReset();
    CIAReset(&c65CIA1);CIAReset(&c65CIA2);
    DMAReset();
    SIDReset(&c65SID[0]);SIDReset(&c65SID[1]);
    C65FDCReset();
    C65DriveReset();
    C65UartReset();
    C65SetExpansionControl(0);
    c65PortD607 = 0xFF;
    irqCIA = irqVIC = false;nmiLevel = 0;
    cpu4510.lines = 0;
    turbo = false;c64Mode = false;
    _SpeedChanged(true);
    cyclesOver = 0;
    C65KeyboardUpdate();
    C65ApplyMemoryConfig();
    CPUReset();
}

/**
 * @brief      Run a scanline : the VIC-III draws it (with the registers as they are at its
 *             start, and raises its raster interrupt), then the CPU (or the DMA controller,
 *             which stops it) runs a line's cycles, then the CIAs' timers.
 *
 * @return     true at the end of a frame.
 */
uint64_t c65TimeCPU,c65TimeDMA,c65TimeVIC,c65TimeOther;                             // Microseconds in each, for the log
uint64_t c65Cycles;                                                                 // The CPU's cycles, ever (the DMA's too)
static bool timing;                                                                 // Timed : one frame in TIMED_FRAMES,
#define TIMED_FRAMES    (8)                                                         // counted that many times (reading
                                                                                    // the clock costs, on the board).

//
//      The drives : a patched kernal serial routine stores to $D6F0-$D6F7 (c65_drive.c).
//      The CPU stops after the store ; if it came from a patch (the PC is on the RTS after
//      it), the drive does the routine's work, with the CPU's registers.
//
static int trapFunction = -1;

void C65DriveTrapRequest(int function) {
    trapFunction = function;
    CPUStopExecution();
}

static void _DriveTrap(void) {
    int f = trapFunction;
    trapFunction = -1;
    uint16_t at = cpu4510.pc - 3;
    if (f >= C65_TRAP_C65MODE) {                                                    // Not a drive's : C65 or C64 mode.
        if (at != C65_MODE_CODE + (f - C65_TRAP_C65MODE) * 6) return;
        c64Mode = (f == C65_TRAP_C64MODE);
        CPUSet6510(c64Mode && !only4510);
        return;
    }
    if (at == c65DriveTraps[0][f]) C65DriveTrap(f,false);
    else if (at == c65DriveTraps[1][f]) C65DriveTrap(f,true);
}

KEEPINRAM(bool C65RunScanline(void)) {
    uint64_t t0 = timing ? COMClockMicroseconds() : 0;
    bool endFrame = VICRenderScanline();
    if (endFrame) cpu4510.frameStart = cpu4510.totalCycles;                         // (Line 0, before its cycles.)
    uint64_t t1 = timing ? COMClockMicroseconds() : 0,dma = 0;
    CIATick(&c65CIA1,VIC_SLOW_CYCLES);                                              // The CIAs run at 1MHz : the line's
    CIATick(&c65CIA2,VIC_SLOW_CYCLES);                                              // ticks before the CPU's, so a timer's
    uint64_t c0 = timing ? COMClockMicroseconds() : 0;                              // interrupt is seen in the line it is in.
    while (cyclesOver < cyclesPerLine) {
        if (DMAIsBusy()) {
            uint64_t d0 = timing ? COMClockMicroseconds() : 0;
            int cycles = DMARun(cyclesPerLine - cyclesOver);
            cyclesOver += cycles;
            cpu4510.frameStart -= cycles;                                           // (In the frame's cycles, not the CPU's.)
            if (timing) dma += COMClockMicroseconds() - d0;
        } else {
            cyclesOver += CPUExecute(cyclesPerLine - cyclesOver);
            if (trapFunction >= 0) _DriveTrap();
        }
    }
    c65Cycles += cyclesOver;
    cyclesOver -= cyclesPerLine;
    if (cyclesOver > VIC_FAST_CYCLES) cyclesOver = 0;                               // (Turbo turned off part way through.)
    c65Cycles -= cyclesOver;
    if (!timing) { C65UartUpdate();return endFrame; }
    uint64_t t2 = COMClockMicroseconds();
    C65UartUpdate();
    uint64_t t3 = COMClockMicroseconds();
    c65TimeVIC += (t1 - t0) * TIMED_FRAMES;c65TimeCPU += (t2 - c0 - dma) * TIMED_FRAMES;c65TimeDMA += dma * TIMED_FRAMES;c65TimeOther += (c0 - t1 + t3 - t2) * TIMED_FRAMES;
    return endFrame;
}

/**
 * @brief      Run a frame (a 50th of a second), then read the keyboard.
 *
 * @param[in]  late  Behind the C65's speed : don't draw it, if some have been lately (one in
 *                   MAX_SKIPPED + 1 always is), to catch up. Flat out too, so that it is
 *                   never slower than the C65's speed for drawing.
 *
 * @return     true if it was drawn.
 */
#define MAX_SKIPPED     (4)

bool C65RunFrame(bool late) {
    #ifdef CPU_DEBUGGER
    VICSetFrameSkip(DBGIsShowing());                                                // Not over the debugger.
    #endif
    _AdjustTurbo(late);
    static uint32_t lastDrawn = 0;                                                  // Flat out : drawn a 50th of a second
    if (driveBusyFrames > 0) driveBusyFrames--;
    static int skipped = 0;                                                         // apart.
    bool draw = !late || skipped >= MAX_SKIPPED;
    if (C65IsRunningFast() && COMClock() - lastDrawn < 20) draw = false;
    skipped = draw ? 0 : skipped + 1;
    if (draw) { lastDrawn = COMClock();c65FramesDrawn++; }
    VICSkipDrawing(!draw);
    static uint32_t count[2] = { 0,0 };                                             // One in TIMED_FRAMES of those drawn, and
    timing = (count[draw ? 1 : 0]++ % TIMED_FRAMES) == 0;                           // of those not : they are very different.
    VICSetTiming(timing,TIMED_FRAMES);
    while (!C65RunScanline()) {}
    C65KeyboardUpdate();
    _SetNMI(2,C65KeyboardRestore());
    uint32_t ms = COMClock();
    CIASetTimeOfDay(&c65CIA1,ms);CIASetTimeOfDay(&c65CIA2,ms);
    if (resetPending && !resetCleared && !C65IsReady()) resetCleared = true;
    if (resetPending && resetCleared && C65IsReady()) {                             // Reset and type : ready.
        resetPending = false;
        c65FastMode = resetWasFast;
        C65TypeText(resetTyping);
    }
    return draw;
}
