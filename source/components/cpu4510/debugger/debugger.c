// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   4510 and 6510 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Running, the CPU runs at full speed. The breakpoint and the step over address are in
//      the CPU's breakAddress[] : it stops before running either. Scroll Lock is checked between
//      calls of DBGExecute() (a line's worth, at most). Stopped, it waits here
//      (keeping the display, USB and keys going) until it is told to step or run.
//
//          Scroll Lock Stop (running), and show the debugger ; stopped, run
//          F5, ESC     Run
//          F7          Step one instruction
//          F8          Step over a JSR or BSR
//          F9          Breakpoint at the top of the disassembly (again : none)
//          F2          The disassembly back to the PC
//          F1          Reset the machine
//          0-9 A-F     The disassembly's address ; with SHIFT or CTRL, the memory's
//          F3          The memory is a RAM bank, or a part of the ROM (again : what the CPU sees)
//          F4, F6      The one before, and after
//          TAB         Held, shows the machine's display
//

#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "c65_module.h"
#include "c65_c64.h"
#include "cpu_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

#define REDRAW          (100)                                                       // Milliseconds, while stopped
#define KEY_CALLS   (64)                                                            // Running, the keys are checked every so many
                                                                                    // calls : a few times a frame.

static int callsLeft = 0;
static bool anyBreaks = false;

DEBUGGERSTATE dbg = {
    .running = true,
    .page = -1,
    .breakpoint = -1,
    .stepBreakpoint = -1
};

uint8_t (*dbgPeek)(uint16_t address) = NULL;
DBGINFOFUNCTION dbgInfo = NULL;
static void (*machineReset)(void) = NULL;
static uint8_t (*pageRead)(int page,uint16_t offset) = NULL;                        // The machine's pages (DBGSetPages())
static int pageCount = 0,pageShown = 0;
static void (*idle)(void) = NULL;

static bool startStopped = false,started = false;
static bool stepRequest = false,resetRequest = false,runRequest = false;
static bool runOnRelease = false;                                                   // Run when the key that asked is up.
static uint32_t lastKeyCheck,lastDraw;
static volatile bool pressed[256];                                                  // Since they were last looked at : DBGKeyPressed()
static bool hit[256];                                                               // Those that were, at this look

/**
 * @brief      The machine's part : reading memory, its own lines, and resetting it.
 */
void DBGSetMachine(uint8_t (*peek)(uint16_t address),DBGINFOFUNCTION info,void (*reset)(void)) {
    dbgPeek = peek;dbgInfo = info;machineReset = reset;
}

/**
 * @brief      The machine's memory in pages, for the dump to show.
 *
 * @param[in]  read   Reads a page
 * @param[in]  pages  How many there are
 * @param[in]  first  The one shown first
 */
void DBGSetPages(uint8_t (*read)(int page,uint16_t offset),int pages,int first) {
    pageRead = read;pageCount = pages;pageShown = first;
}

/**
 * @return     A byte for the memory dump.
 */
uint8_t DBGReadData(uint16_t address) {
    return (dbg.page >= 0) ? pageRead(dbg.page,address) : dbgPeek(address);
}

void DBGSetIdle(void (*function)(void)) { idle = function; }

void DBGStartStopped(void) {
    startStopped = true;
}

bool DBGIsShowing(void) {
    return dbg.showing;
}

bool DBGIsStopped(void) {
    return !dbg.running;
}

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

uint16_t DBGGetPC(void) { return C64IsOn() ? cpu6510.pc : cpu4510.pc; }

static int _RunCPU(int cycles) { return C64IsOn() ? C64CPUExecute(cycles) : CPUExecuteInstructions(cycles); }

//
//      The 6510 looks for its breakpoints itself. The 4510's are CLV, written over what is there.
//
static struct { uint8_t *where;uint8_t original; } patches[2];
static int patchCount = 0;

static void _Patch(int address) {
    if (address < 0) return;
    cpu4510.breakAddress[patchCount] = address;
    uint8_t *p = CPUPointer(address);
    for (int i = 0;i < patchCount;i++) if (patches[i].where == p) return;           // Already (both at the same place)
    patches[patchCount].where = p;patches[patchCount].original = *p;patchCount++;
    *p = DBG_BREAK_OPCODE;
}

static void _SetBreaks(bool on) {
    while (patchCount > 0) { patchCount--;*patches[patchCount].where = patches[patchCount].original; } // Last first
    cpu4510.breakAddress[0] = cpu4510.breakAddress[1] = -1;
    cpu6510.breakAddress[0] = on ? dbg.breakpoint : -1;
    cpu6510.breakAddress[1] = on ? dbg.stepBreakpoint : -1;
    anyBreaks = on && (dbg.breakpoint >= 0 || dbg.stepBreakpoint >= 0);
    if (anyBreaks) cpu6510.lines |= M65_LINE_BREAK; else cpu6510.lines &= ~M65_LINE_BREAK;
    cpu4510.breakEnabled = anyBreaks;
    if (on && !C64IsOn()) { _Patch(dbg.breakpoint);_Patch(dbg.stepBreakpoint); }
}

static void _Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

/**
 * @brief      Stop : sound off, the screen showing the PC.
 */
static void _Stop(void) {
    _SetBreaks(false);
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = DBGGetPC();
    DBGPlatformSound(false);
    dbg.showing = true;
    for (int i = 0;i < 256;i++) pressed[i] = false;                                 // (Those were for the machine.)
    _Redraw();
    lastDraw = COMClock() - REDRAW;                                                 // (The machine's time isn't known until
                                                                                    // this returns, so it is drawn again then.)
}

/**
 * @brief      One instruction (and an interrupt before it, if there is one).
 *
 * @return     Cycles
 */
static int _StepOne(void) {
    _SetBreaks(false);
    return _RunCPU(1);
}

/**
 * @brief      Run (F5, or stepping over). If the PC is on a breakpoint, that instruction is
 *             run first.
 *
 * @return     Cycles run getting off it.
 */
static int _Run(void) {
    int cycles = 0;
    if (DBGGetPC() == dbg.breakpoint || DBGGetPC() == dbg.stepBreakpoint) cycles = _StepOne();
    _SetBreaks(true);
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();
    DBGPlatformSound(true);
    return cycles;
}

/**
 * @brief      Where step over stops : after a call at the address, else -1 (it is just a step).
 */
int DBGStepOverAddress(uint16_t address) {
    const uint8_t op = dbgPeek(address);
    return (op == 0x20 || (!C64IsOn() && (op == 0x22 || op == 0x23))) ? (uint16_t)(address + 3)
                    : (!C64IsOn() && op == 0x63) ? (uint16_t)(address + 3) : -1;    // JSR, and the 4510's others and BSR
}

//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};

/**
 * @brief      A key has been pressed. (This is in the keyboard's task.) It is kept until the debugger looks, so one that is
 *             let go again before that isn't missed.
 *
 * @param[in]  code  Its USB code
 */
void DBGKeyPressed(uint8_t code) { pressed[code] = true; }

/**
 * @brief      Take the keys pressed since last time, into hit[].
 */
static void _TakeKeys(void) {
    for (int i = 0;i < 256;i++) {
        hit[i] = pressed[i];
        if (hit[i]) pressed[i] = false;
    }
}

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down.
 */
static void _Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    _TakeKeys();
    #define PRESSED(k)  (hit[k])
    bool changed = false;
    if (dbg.running) {
        if (PRESSED(KEY_SCROLLLOCK)) _Stop();
    } else {
        if (PRESSED(KEY_F1)) resetRequest = true;
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT or CTRL the data address.
                bool data = KBDIsKeyDown(KBD_MODIFIER);
                uint16_t *a = data ? &dbg.dataAddress : &dbg.codeAddress;
                *a = (uint16_t)((*a << 4) | i);
                changed = true;
            }
        }
        if (PRESSED(KEY_F3) && pageRead != NULL) {
            dbg.page = (dbg.page < 0) ? pageShown : -1;changed = true;
        }
        if (dbg.page >= 0 && (PRESSED(KEY_F4) || PRESSED(KEY_F6))) {
            pageShown = dbg.page = (dbg.page + (PRESSED(KEY_F6) ? 1 : pageCount - 1)) % pageCount;changed = true;
        }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = DBGGetPC();changed = true; }
        if (PRESSED(KEY_F5) || PRESSED(KEY_ESC) || PRESSED(KEY_SCROLLLOCK)) runOnRelease = true;
        if (runOnRelease && !keys[KEY_F5] && !keys[KEY_ESC] && !keys[KEY_SCROLLLOCK]) {
            runOnRelease = false;runRequest = true;                                 // Run once the key is up, so the
        }                                                                           // program doesn't see it.
        if (PRESSED(KEY_F7)) stepRequest = true;
        if (PRESSED(KEY_F8)) {
            dbg.stepBreakpoint = DBGStepOverAddress(DBGGetPC());
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {
            dbg.breakpoint = (dbg.breakpoint == dbg.codeAddress) ? -1 : dbg.codeAddress;
            changed = true;
        }
        if (PRESSED(KEY_UP) || PRESSED(KEY_DOWN)) {                                 // The memory, a screen up or down.
            dbg.dataAddress = (dbg.dataAddress + (PRESSED(KEY_UP) ? -0x40 : 0x40)) & 0xFFFF;
            changed = true;
        }
        bool showing = !keys[KEY_TAB];                                              // TAB held : the display.
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    }
    if (changed) _Redraw();
}

// *******************************************************************************************
//
//                                      DBGExecute()
//
// *******************************************************************************************

/**
 * @brief      Run the CPU, under the debugger.
 *
 * @param[in]  cycles  Cycles to run
 *
 * @return     Cycles run : stopped, it waits here, returning 0 only if the application
 *             is being closed.
 */
static int __attribute__((noinline)) _Execute(int cycles) {
    if (!started) {
        started = true;
        DBGPlatformStart();
        _SetBreaks(true);
        if (startStopped) _Stop();
    }
    if (callsLeft < 0 || pressed[KEY_SCROLLLOCK] || !dbg.running) { callsLeft = KEY_CALLS;_Keys(); }
    int done = 0;
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            if (machineReset != NULL) machineReset();
            dbg.codeAddress = DBGGetPC();
            _Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {
            runRequest = false;
            done += _Run();
            break;
        }
        if (stepRequest) {
            stepRequest = false;
            done += _StepOne();
            dbg.codeAddress = DBGGetPC();
            lastDraw = COMClock() - REDRAW;                                         // Drawn next time, as in _Stop().
            return done;
        }
        if (!COMAppRunning()) return done;                                          // Closed : let the application end.
        COMUpdate();
        if (idle != NULL) idle();
        _Keys();
        if (COMClock() - lastDraw >= REDRAW) _Redraw();
    }
    done += _RunCPU(cycles);
    if (cpu6510.breakHit || cpu4510.breakHit) {
        cpu6510.breakHit = cpu4510.breakHit = false;
        _Stop();
    }
    return done;
}

/**
 * @brief      Run the CPU, under the debugger. Nearly always there is nothing for it to do : it is
 *             running, and it isn't time to look at the keys (all of them, so not at each line).
 */
int DBGExecute(int cycles) {
    if (--callsLeft < 0 || pressed[KEY_SCROLLLOCK] || !dbg.running || anyBreaks) return _Execute(cycles);
    return _RunCPU(cycles);
}

int DBGExecute6510(int cycles) { return DBGExecute(cycles); }

/**
 * @brief      The CPU has been reset, which forgets the breakpoints.
 */
void DBGAfterReset(void) { _SetBreaks(dbg.running); }
