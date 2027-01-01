// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_c64.c
//      Purpose :   C64 mode : the 6510, VIC-II, CIAs, SIDs and 1541 together.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A real C65's C64 mode is its 4510 and VIC-III, in a C64's clothes, and many of a C64's programs don't
//      work on it. This is a C64 instead : the C128's 6502 core, its VIC (vic2e, as a VIC-II), and a 1541 that
//      runs its own ROM. It is c128_machine.c, without the C128. "As a real C65" in the menu, or -4510, has
//      the 4510 and VIC-III as before.
//
//      The C65 starts it : its 4510 runs the C64 KERNAL's reset, which is patched to say so (c65_patches.c).
//      The RAM, colour RAM and ROMs are the C65's own, so there is nothing to copy. A reset, or a program that
//      jumps through ($FFFC), ends it.
//
//      Time is counted in cycles of the 1MHz clock, which goes on from C65 mode's. The 6510 is run up to the next
//      thing that will happen, and when it uses a chip, the chip is told the exact cycle.
//

#include <string.h>
#include "c65_module_local.h"
#include "c65_c64.h"
#include "vic_module.h"
#include "drives_module.h"
#include "drive1541_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define LINE            (C65_LINE)                                                  // Cycles in a line, and lines
#define LINES           (C65_LINES)
#define FETCH_AT        (17)                                                        // Cycles in a line
#define FETCHED_AT      (57)
#define BAD_AT          (14)                                                        // A bad line stops the CPU
#define SPRITE_FOR      (5)
#define SPRITE_AT(s)    (57 + (s) * 2)                         // Each sprite does, for 5 cycles
#define LOOK_AT         (49)                                                        // More than an instruction before that
#define INSTRUCTION     (8)                                                         // The most cycles in one
#define SPRITES_AT      (58)

#define TURBO_LEAST     (4)                                                         // CPU cycles in each of the 1MHz clock
#define TURBO_MOST      (64)

static int64_t clock = 0,lineStart = 0,frameStart = 0;
static int rate = 1,over = 0;                                                       // over : CPU cycles done past clock
static int turboRate = TURBO_LEAST;                                                 // What there is time for
static int budget = 0;                                                              // Of this run of the 6510
static bool running = false;                                                        // The 6510 is, now
static bool isOn = false;                                                           // C64 mode is this
static int irqs = 0;

#define IRQ_VIC         (1)
#define IRQ_CIA         (2)

//
//      The VIC stops the CPU, for a bad line or sprites, at the first cycle that reads, but it can go on
//      writing. So one instruction at a time is run near a stop, and when each of its cycles is is worked out.
//
typedef struct { int64_t from,to; } STOP;
#define STOPS           (12)
static STOP stops[STOPS];
static int stopCount = 0;
static bool stepping = false;
static int64_t cycleAt[16];                                                         // This instruction's cycles

bool C64IsOn(void) { return isOn; }
int C64FrameCycle(void) { return (int)(clock - frameStart); }

static inline __attribute__((always_inline)) int _Rate(void) { return (c65Turbo && !D41IsBusy()) ? turboRate : 1; }
bool C64IsTurbo(void) { return c65Turbo && !D41IsBusy(); }

/**
 * @brief      After a frame : change turbo's speed for what is left of the time.
 */
void C64AdjustTurbo(int taken,int most) {
    if (!C64IsTurbo() || taken <= 0) return;
    int better = turboRate * most / taken;
    if (better > turboRate + 1) better = turboRate + 1;                             // Slowly up, but straight down.
    turboRate = (better < TURBO_LEAST) ? TURBO_LEAST : (better > TURBO_MOST) ? TURBO_MOST : better;
}

/**
 * @brief      Have the CPU stop after this instruction, as what it was going to run up to has changed.
 */
static void KEEPINRAM(_Stop)(void) {
    if (running) M65Stop(&cpu6510);
}

/**
 * @return     The time, when an instruction uses a chip.
 */
static inline __attribute__((always_inline)) int64_t _Now(int left) {
    if (!running) return clock;
    if (stepping) return cycleAt[(budget - left - 1) & 15];
    const int done = over + budget - left - 1;
    return clock + ((rate == 1) ? done : done / rate);
}

// *******************************************************************************************
//
//                                  What the chips are joined to
//
// *******************************************************************************************

static void KEEPINRAM(_IRQ)(int which,bool on) {
    irqs = on ? irqs | which : irqs & ~which;
    M65SetIRQ(&cpu6510,irqs != 0);
    if (!running) cpu6510.lines &= ~M65_LINE_NEW;                                   // (It has been long enough already.)
}
static bool lineStarting = false;
void KEEPINRAM(VICSetInterrupt)(bool on) { if (!(on && lineStarting)) _IRQ(IRQ_VIC,on); }
static bool between = false;                                                        // Instructions : cpu6510.last can be used

void KEEPINRAM(C64Interrupt1)(bool on,bool early) {
    if (on && between && cpu6510.last == M65_LAST_CLI) early = false;
    const bool was = (cpu6510.lines & M65_LINE_IRQ) != 0;
    _IRQ(IRQ_CIA,on);
    if (on && !was) { if (early) cpu6510.lines &= ~M65_LINE_NEW; else cpu6510.lines |= M65_LINE_NEW; }
    if (!on && early && was && running) cpu6510.lines |= M65_LINE_LATE;
}
void C64Interrupt2(bool on,bool early) {
    if (!on) return;
    const uint8_t lines = cpu6510.lines;
    M65NMI(&cpu6510);
    const int last = between ? cpu6510.last : 0;
    if ((lines & (M65_LINE_IRQ|M65_LINE_NEW)) == M65_LINE_IRQ && (!(cpu6510.p & M65_P_I) || (lines & M65_LINE_SEI))) {
        cpu6510.lines &= ~M65_LINE_NEW;return;                                      // An IRQ is about to begin : it takes that over.
    }
    if (!early || last == M65_LAST_NMI) return;
    cpu6510.lines &= ~M65_LINE_NEW;
    if (last == M65_LAST_VECTOR) {                                                  // It takes over what an IRQ or BRK began.
        cpu6510.lines &= ~M65_LINE_NMI;
        cpu6510.pc = C64Peek(0xFFFA) | (C64Peek(0xFFFB) << 8);
    }
}
void C64PressNMI(void) { M65NMI(&cpu6510); }

/**
 * @brief      What the VIC sees, and the CPU's speed, after anything they depend on has changed.
 */
static void _Changed(void) {
    const int bank = ~CIAOutA(&cia2) & 3;
    vic.memory = c65Memory + bank * 0x4000;
    vic.characters = (bank & 1) ? NULL : C64_CHARACTERS;vic.cartridge = NULL;
    vic.colour = c65Memory + COLOUR_RAM;
    const int now = _Rate();
    if (now != rate && !running) { rate = now;over = 0; }
    _Stop();
}

static int64_t keysTime = 0;                                                        // When CIA 1 is being used
void C64KeysChanged(void) {                                                         // (Port 1's fire button is the light pen.)
    VICLightPen(!(KEYReadB(CIAOutA(&cia1),CIAOutB(&cia1),0xFF) & 0x10),(int)(keysTime - lineStart));
}

//
//      The serial bus : bits 6 and 7 are the clock and data lines, which bits 4 and 5 pull low.
//
static int64_t accessTime = 0;                                                      // When the 6510 is using it

uint8_t KEEPINRAM(C64SerialIn)(void) {
    const uint8_t out = CIAOutA(&cia2);
    const uint8_t low = D41Exists() ? D41GetBus(accessTime) : 0;
    return (out & 0x3F) | (((out & 0x10) || (low & D41_CLOCK)) ? 0 : 0x40) | (((out & 0x20) || (low & D41_DATA)) ? 0 : 0x80);
}

void KEEPINRAM(C64PortChanged)(void) {
    const uint8_t out = CIAOutA(&cia2);                                             // (An input floats high, which pulls its line low :
                                                                                    // some loaders use only $DD02.)
    D41SetBus(((out & 8) ? D41_ATN : 0) | ((out & 0x10) ? D41_CLOCK : 0) | ((out & 0x20) ? D41_DATA : 0),accessTime);
    _Changed();
}

// *******************************************************************************************
//
//                                          The 1541
//
// *******************************************************************************************

static const uint8_t *rom1541 = NULL;                                               // NULL if there isn't one
static bool real1541 = true;

/**
 * @brief      There is a 1541, if there is a D64 or G64 in drive 8. Otherwise the KERNAL's routines are caught, as in C65
 *             mode.
 */
static void _Look1541(void) {
    const char *disk = DRVWhere(0);
    const bool wanted = isOn && real1541 && rom1541 != NULL && DRVIs1541Disk(0);
    if (wanted && !D41Exists()) { if (D41Insert(disk) && !D41Create(rom1541,clock)) LOG("There is no memory for a 1541"); }
    if (!wanted) D41Destroy();
    if (isOn) C65PatchC64(D41Exists() ? C64_SERIAL_REAL : C64_SERIAL_CAUGHT);
}

void C64Set1541(const uint8_t *rom) { rom1541 = rom; }

void C65DiskChanged(void) {
    if (D41Exists() && DRVIsEmpty(0)) { D41Insert(NULL);return; }                   // (The 1541 is still there.)
    if (D41Exists() && DRVIs1541Disk(0)) { D41Insert(DRVWhere(0));return; }
    _Look1541();
}

void C65SetReal1541(bool on) { real1541 = on;_Look1541(); }
bool C65GetReal1541(void) { return real1541; }

// *******************************************************************************************
//
//                                      $D000 to $DFFF
//
// *******************************************************************************************

#define RASTER_AT       (3)                                                         // When in a line, as it is counted here, the VIC's
                                                                                    // line number changes, and its interrupt comes

/**
 * @brief      Read the VIC. An instruction can go past the end of a line before the next is started, and what it reads
 *             there is the next line's number : Mayhem in Monsterland times its scrolling by that.
 */
static uint8_t KEEPINRAM(_ReadVIC)(uint16_t a,int left) {
    const int reg = a & 0x3F;
    if (reg >= 0x2F) return 0xFF;                                                   // (A C128 has registers there.)
    if (reg != 0x11 && reg != 0x12) return VICRead(a);
    const int at = (int)(_Now(left) - lineStart) - RASTER_AT,line = vic.raster,last = LINES - 1;
    if (at >= LINE + (line == last)) vic.raster = (line == last) ? 0 : line + 1; // (Line 0's number is a cycle late.)
    else if (at == 0 && line == 0) vic.raster = last;
    const uint8_t d = VICRead(a);
    vic.raster = line;
    return d;
}

#define SID_AT(a)       (SID_USUAL | ((a) & 0x1F))                                  // A C64 has one, all the way to $D7FF.

static uint8_t KEEPINRAM(_Bus)(int left) { return VICBus((int)(_Now(left) - lineStart)); }

static uint8_t KEEPINRAM(_ReadChip)(uint16_t a,int left) {
    switch ((a >> 8) & 15) {
        case 0: case 1: case 2: case 3:
            return _ReadVIC(a,left);
        case 4: case 5: case 6: case 7:
            if ((a & 0x1F) == 0x19 || (a & 0x1F) == 0x1A) return KEYReadPaddle((a & 0x1F) - 0x19,CIAOutA(&cia1) >> 6);
            return SIDReadAt(SID_AT(a),_Now(left));
        case 8: case 9: case 10: case 11:
            return c65Memory[COLOUR_RAM + (a & 0x3FF)] | (_Bus(left) & 0xF0);
        case 12:    return CIARead(&cia1,a,_Now(left));
        case 13:    accessTime = _Now(left);return CIARead(&cia2,a,accessTime);
    }
    return _Bus(left);
}

static void _Scrolled(int64_t now);

static void KEEPINRAM(_WriteChip)(uint16_t a,uint8_t d,int left) {
    switch ((a >> 8) & 15) {
        case 0: case 1: case 2: case 3:
            if ((a & 0x3F) >= 0x2F) break;
            if ((a & 0x3F) == 0x11) vic.bus = C64Peek(cpu6510.pc);
            VICWrite(a,d,_Now(left) - lineStart);
            if ((a & 0x3F) < C64_CHIP_CODE) C64SetChipCode(a & 0x3F,d);
            if ((a & 0x3F) == 0x11) _Scrolled(_Now(left));
            break;
        case 4: case 5: case 6: case 7:
            if (a == 0xD6F0 + C65_TRAP_C65MODE) { C65WantC65Mode();_Stop();break; } // The KERNAL's way back (c65_patches.c)
            SIDWriteAt(SID_AT(a),d,_Now(left));break;
        case 8: case 9: case 10: case 11:
            c65Memory[COLOUR_RAM + (a & 0x3FF)] = d & 15;break;
        case 12:    keysTime = _Now(left);CIAWrite(&cia1,a,d,keysTime);_Stop();break;
        case 13:    accessTime = _Now(left);CIAWrite(&cia2,a,d,accessTime);_Stop();break;
    }
}

uint8_t C64ReadIO(uint16_t a) { return _ReadChip(a,0); }
void C64WriteIO(uint16_t a,uint8_t d) { _WriteChip(a,d,0); }

static const C64CHIPS chips = { _ReadChip,_WriteChip,_Changed };

//
//      LOAD from the 1541. The drive has found the file and opened it, and sent its address, all as a real one does.
//      Then the rest is copied from the image, and the KERNAL closes the file. So the drive is left as it would be, for a
//      loader that comes next. It isn't for a directory, VERIFY, or a G64.
//
#define MOST_SECTORS    (802)

static int loading1541 = C65_LOAD_QUICK;
void C65Set1541Loading(int how) { loading1541 = how; }
int C65Get1541Loading(void) { return loading1541; }

//
//      The KERNAL calls STOP for each byte. A program that starts itself by being loaded over its vector is given the rest of
//      the file that way, and can send it somewhere else : F-14 Tomcat does. That has to be the KERNAL's own loading.
//      If the vector still leads into the KERNAL, only the key has been turned off, as many do (Turrican), and it needn't be.
//
#define STOP_VECTOR     (0x328)
#define KERNAL_ROM      (0xE000)

static bool _ChangesStop(const uint8_t *data,int start) {
    uint8_t sector[256],vector[2] = { C64Peek(STOP_VECTOR),C64Peek(STOP_VECTOR + 1) };
    memcpy(sector,data,sizeof(sector));
    for (int from = 4;start <= STOP_VECTOR + 1;from = 2) {
        const int last = (sector[0] == 0) ? sector[1] : 255;
        for (int i = from;i <= last;i++,start++) if (start == STOP_VECTOR || start == STOP_VECTOR + 1) vector[start - STOP_VECTOR] = sector[i];
        if (sector[0] == 0) break;
        D41ReadSector(sector[0],sector[1],sector);
    }
    return (vector[0] | (vector[1] << 8)) < KERNAL_ROM;
}

static bool _QuickLoad(void) {
    uint8_t data[256];
    int track,sector;
    const uint8_t *zero = c65Memory;
    if (zero[0x93] != 0 || (zero[0xBA] & 0x1F) != 8 || C64Peek(zero[0xBB] | (zero[0xBC] << 8)) == '$') return false;
    if (!D41FileStart(&track,&sector) || !D41ReadSector(track,sector,data)) return false;
    const bool own = zero[0xAE] == data[2] && zero[0xAF] == data[3];                // Its own address, or the one asked for
    if (!own && (zero[0xAE] != zero[0xC3] || zero[0xAF] != zero[0xC4])) return false;
    if (data[0] == 0 && data[1] < 4) return false;
    uint8_t next[256];                                                              // Is all of it there ? Nothing is changed if not
    int t = data[0],s = data[1],count = 1;
    while (t != 0) {
        if (++count > MOST_SECTORS || !D41ReadSector(t,s,next)) return false;
        t = next[0];s = next[1];
    }
    if (_ChangesStop(data,zero[0xAE] | (zero[0xAF] << 8))) return false;
    for (int from = 4;;from = 2) {
        const int last = (data[0] == 0) ? data[1] : 255;
        for (int i = from;i <= last;i++) {
            C64Store(zero[0xAE] | (zero[0xAF] << 8),data[i]);                       // (As the KERNAL does : it can load over these)
            if (++c65Memory[0xAE] == 0) c65Memory[0xAF]++;
        }
        if (data[0] == 0) break;
        D41ReadSector(data[0],data[1],data);
    }
    c65Memory[0x90] |= 0x40;                                                        // The end of the file
    return true;
}

//
//      The KERNAL's serial routines, caught : each starts with an instruction that jams the 6510.
//
static void _Trapped(void) {
    if (cpu6510.pc == C64_LOAD_LOOP && C64Peek(cpu6510.pc) == C64_CATCH) {
        cpu6510.jammed = false;
        if (loading1541 != C65_LOAD_REAL && _QuickLoad()) { cpu6510.pc = C64_LOAD_DONE;return; }
        cpu6510.a = 0xFD;cpu6510.pc += 2;                                           // LDA #$FD, which was there
        cpu6510.p = (cpu6510.p & ~M65_P_Z) | M65_P_N;
        return;
    }
    for (int i = 0;i < 8;i++) {
        if (cpu6510.pc != c65DriveTraps[1][i] || C64Peek(cpu6510.pc) != C64_CATCH) continue;
        uint8_t st;
        cpu6510.jammed = false;
        cpu6510.a = DRVTrap(i,cpu6510.a,&st);
        C65DriveBusy();
        c65Memory[0x90] |= st;
        cpu6510.p &= ~(M65_P_I | M65_P_C | M65_P_N | M65_P_Z);                      // They all end with CLI, and programs rely on it
        if (cpu6510.a == 0) cpu6510.p |= M65_P_Z;                                   // (Turrican). Callers test the byte by the flags.
        cpu6510.p |= cpu6510.a & M65_P_N;
        const int low = c65Memory[0x100 + (uint8_t)(cpu6510.s + 1)],high = c65Memory[0x100 + (uint8_t)(cpu6510.s + 2)];
        cpu6510.s += 2;cpu6510.pc = low + high * 256 + 1;                           // RTS
        return;
    }
}

// *******************************************************************************************
//
//                                          Running
//
// *******************************************************************************************

/**
 * @brief      Add a stop, in order. Those that touch become one.
 */
static void KEEPINRAM(_AddStop)(int64_t from,int64_t to) {
    int at = stopCount;
    while (at > 0 && stops[at - 1].from > from) at--;
    if (at > 0 && stops[at - 1].to >= from) { if (stops[at - 1].to < to) stops[at - 1].to = to; }
    else {
        if (stopCount == STOPS) return;
        memmove(stops + at + 1,stops + at,(stopCount - at) * sizeof(STOP));
        stops[at] = (STOP){ from,to };stopCount++;at++;
    }
    while (at < stopCount && stops[at].from <= stops[at - 1].to) {
        if (stops[at].to > stops[at - 1].to) stops[at - 1].to = stops[at].to;
        stopCount--;memmove(stops + at,stops + at + 1,(stopCount - at) * sizeof(STOP));
    }
}

/**
 * @return     A bit for each cycle in which an instruction writes. 7 cycles for an interrupt.
 */
static uint32_t _Writing(uint8_t op) {
    const int last = m65Cycles[op] - 1,row = op >> 5,column = op & 0x1F;
    if (op == 0x20) return 0x18;                                                    // JSR
    if (op == 0x00) return 0x1C;                                                    // BRK
    if (op == 0x08 || op == 0x48) return 4;                                         // PHP, PHA
    if (row == 4) {                                                                 // STA and so on
        const int c = op & 15;
        return (c == 1 || c == 3 || (c >= 4 && c <= 7) || c >= 12 || op == 0x99 || op == 0x9B) ? 1 << last : 0;
    }
    if (row == 5) return 0;
    if ((column & 7) == 6 || (column & 7) == 7 || column == 3 || column == 0x13 || column == 0x1B) return 3 << (last - 1);
    return 0;                                                                       // (INC and so on write twice.)
}

/**
 * @brief      Work out when each cycle of the next instruction is.
 */
#define VECTOR_SOONER   (2)                                                         // An IRQ's vector is chosen this much sooner

static void _Cycles(void) {
    const bool interrupt = (cpu6510.lines & M65_LINE_NMI) || ((cpu6510.lines & M65_LINE_IRQ) && !(cpu6510.p & M65_P_I));
    uint32_t writes = (interrupt && !(cpu6510.lines & M65_LINE_NEW)) ? 0x1C : _Writing(C64Peek(cpu6510.pc));
    int64_t t = clock;
    for (int i = 0;i < 16;i++,t++,writes >>= 1) {
        for (int s = 0;s < stopCount && !(writes & 1);s++) if (t >= stops[s].from && t < stops[s].to) t = stops[s].to;
        cycleAt[i] = t;
    }
}

/**
 * @brief      Run the CPU up to a time. It can go a few cycles past it.
 */
static void KEEPINRAM(_RunTo)(int64_t to) {
    while (clock < to) {
        while (stopCount != 0 && stops[0].to <= clock) { stopCount--;memmove(stops,stops + 1,stopCount * sizeof(STOP)); }
        int64_t next = CIANext();
        if (next <= clock) { CIARun(clock);continue; }
        if (next > to) next = to;
        if (stopCount != 0 && next > stops[0].from - INSTRUCTION) {
            if (rate != 1) {                                    // (Not so exact, for these.)
                if (clock >= stops[0].from) { clock = stops[0].to;over = 0;continue; }
                if (next > stops[0].from) next = stops[0].from;
            } else if (clock <= stops[0].from - INSTRUCTION) next = stops[0].from - INSTRUCTION + 1;
            else { stepping = true;next = clock + 1;_Cycles(); }
        }
        budget = (int)(next - clock) * rate - over;
        running = true;
        #ifdef CPU_DEBUGGER
        const int used = DBGExecute6510(budget);
        #else
        const int used = C64CPUExecute(budget);
        #endif
        running = false;
        if (__builtin_expect(cpu6510.jammed,0)) _Trapped();                         // (The KERNAL wants a drive.)
        c65Cycles += used;
        const int total = over + used;
        if (stepping) { stepping = false;if (used > 0) clock = cycleAt[(used - 1) & 15] + 1; }
        else if (rate == 1) { clock += total; } else { clock += total / rate;over = total % rate; }
        const int now = _Rate();
        if (now != rate) { rate = now;over = 0; }
        static const uint8_t sooner[8] = { 0,1,VECTOR_SOONER,0,0 };                 // (By M65_LAST_xx)
        between = used > 0;
        CIARunAfter(clock,between ? sooner[cpu6510.last & 7] : 0);
        between = false;
    }
}

/**
 * @brief      The stops in a line, once they are known. An instruction can go on from one line to the next, so if
 *             the last sprites are just before a bad line, that and the next sprites are added too.
 */
static bool badAdded[2],spritesAdded[2];                                            // This line's, and the next's

static void KEEPINRAM(_AddBad)(int next,int64_t from) {
    const int64_t start = lineStart + next * LINE;
    if (!badAdded[next]) _AddStop((from > start + BAD_AT) ? from : start + BAD_AT,start + FETCHED_AT);
    badAdded[next] = true;
}

static void KEEPINRAM(_AddSprites)(int line) {
    if (spritesAdded[0]) return;
    spritesAdded[0] = true;
    uint8_t on = VICSpritesNext(false);
    if (on == 0) return;
    const bool goesOn = (on & 0xE0) && VICIsBad(line + 1);
    for (int next = 0;next <= (goesOn ? 1 : 0);next++) {
        for (int s = 0;s < 8;s++) {
            const int64_t at = lineStart + next * LINE + SPRITE_AT(s);
            if (on & (1 << s)) _AddStop(at,at + SPRITE_FOR);
        }
        if (goesOn && next == 0) { _AddBad(1,0);on = VICSpritesNext(true); }
    }
    spritesAdded[1] = goesOn;
}

/**
 * @brief      This line (0) or the next (1) isn't a bad one now. Its stop may have been joined to those of the sprites
 *             before and after it, so only its own cycles are taken out.
 */
static void _NotBad(int next) {
    const int64_t from = lineStart + next * LINE + BAD_AT,to = lineStart + next * LINE + FETCHED_AT;
    STOP left[STOPS * 2];
    int n = 0;
    for (int i = 0;i < stopCount;i++) {
        const STOP p = stops[i];
        if (p.to <= from || p.from >= to) { left[n++] = p;continue; }
        if (p.from < from) left[n++] = (STOP){ p.from,from };
        if (p.to > to) left[n++] = (STOP){ to,p.to };
    }
    if (n > STOPS) n = STOPS;
    memcpy(stops,left,n * sizeof(STOP));
    stopCount = n;badAdded[next] = false;
}

/**
 * @brief      $D011 has been written : this may be a bad line after all, from now, or not be one.
 */
static void _Scrolled(int64_t now) {
    if (!running) return;
    if (VICIsBad(vic.raster) && now < lineStart + FETCHED_AT - 1) {
        if (!badAdded[0]) { _AddBad(0,now + 1);_AddSprites(vic.raster); }
    } else if (badAdded[0] && now < lineStart + BAD_AT) _NotBad(0);
    if (badAdded[1] && !VICIsBad(vic.raster + 1)) _NotBad(1);                       // (Added early, because of sprites.)
    _Stop();
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  Show it
 */
void KEEPINRAM(C64RunFrame)(bool draw) {
    static bool wasRestore = false;
    KEYUpdate();
    keysTime = clock;C64KeysChanged();
    if (KEYRestore() && !wasRestore) C64PressNMI();
    wasRestore = KEYRestore();
    VIDStartFrame(draw);
    frameStart = lineStart;
    for (int line = 0;line < LINES;line++) {
        lineStarting = true;VICStartLine(line);lineStarting = false;
        if (vic.interrupt && !(irqs & IRQ_VIC)) {                                   // An instruction that ends sooner than 2 cycles
            _RunTo(lineStart + RASTER_AT + 2);                                      // from then doesn't see it.
            if (vic.interrupt) {
                _IRQ(IRQ_VIC,true);
                const bool branch = cpu6510.last == M65_LAST_BRANCH && clock == lineStart + RASTER_AT + 2;
                if (cpu6510.last == M65_LAST_CLI || branch) cpu6510.lines |= M65_LINE_NEW;
            }
        }
        badAdded[0] = badAdded[1];spritesAdded[0] = spritesAdded[1];
        badAdded[1] = spritesAdded[1] = false;
        if (C64IsTurbo()) { stopCount = 0;badAdded[0] = spritesAdded[0] = true; }  // Then nothing is stolen.
        if (VICIsBad(line)) { _AddBad(0,0);_AddSprites(line); }
        _RunTo(lineStart + FETCH_AT);
        VICFetch();
        _RunTo(lineStart + LOOK_AT);
        _AddSprites(line);
        _RunTo(lineStart + SPRITES_AT);
        VICEndLine();
        _RunTo(lineStart + LINE);
        VIDEndLine(line);
        D41Advance(clock);
        lineStart += LINE;
    }
    CIAFrame(&cia1);CIAFrame(&cia2);
    D41Update();
    SIDAdvance(clock);
    c65Clock = clock;
}

/**
 * @brief      Begin C64 mode : the 4510 is in the C64 KERNAL's reset, about to set up the CIAs.
 */
void C64Start(void) {
    D41Destroy();
    clock = lineStart = frameStart = c65Clock;                                      // (The clock goes on.)
    irqs = 0;over = 0;stopCount = 0;rate = 1;stepping = false;
    badAdded[0] = badAdded[1] = spritesAdded[0] = spritesAdded[1] = false;
    accessTime = keysTime = clock;
    isOn = true;
    vic.cycles = LINE;vic.lines = LINES;vic.ends = SPRITES_AT;
    CIASet8521(true);CIAReset(&cia1);CIAReset(&cia2);
    C64MemoryStart();
    for (int i = 0;i < C64_CHIP_CODE;i++) C64SetChipCode(i,0);
    VICReset();
    C64CPUReset();
    cpu6510.a = cpu4510.a;cpu6510.x = cpu4510.x;cpu6510.y = cpu4510.y;cpu6510.s = cpu4510.s;cpu6510.p = cpu4510.p | M65_P_U | M65_P_I;
    cpu6510.pc = C64_IOINIT;
    _Look1541();
    #ifdef CPU_DEBUGGER
    DBGAfterReset();
    #endif
    VIDShow(true);
}

/**
 * @brief      End it. The C65 is about to be reset.
 */
void C64Stop(void) {
    if (!isOn) return;
    D41Destroy();
    isOn = false;
    C65PatchC64(C64_SERIAL_C65);
    VIDShow(false);
}

bool C64Initialise(void) {
    D41SetClock(C65_CLOCK);
    return C64MemoryInitialise(&chips) && VIDInitialise();
}
