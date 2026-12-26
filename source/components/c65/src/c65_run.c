// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_run.c
//      Purpose :   Running the C65 in real time, or faster.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include "storage_module.h"
#include "common_module.h"
#include "sound_module.h"
#include "display_module.h"
#include "c65_module_local.h"
#include "c65_c64.h"
#include "vic3_module.h"
#include "drive1541_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

#define SEEN_US         (16000)                                                     // Faster than real : drawn this often,
#define TURBO_PERCENT   (95)                                                        // Of a frame, for turbo. The rest is USB and so on
#define LATE_US         (80000)                                                     // and when late, at least this often

static int speed = 1;
static bool paused = false,drawNext = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static uint64_t startTime = 0,framesSince = 0;                                      // The next is due at the start + these
static C65STATISTICS statistics;

/**
 * @brief      Keep in step with the display, if its frames are as long as the C65's (or nearly) : each is begun a
 *             little before the display gets to it. Drawing is quicker than that is shown, and later than the one
 *             before, so a picture is never seen half drawn.
 */
#define BEFORE_US       (1800)                                                      // Before the display's sync
#define NEARLY_US       (100)                                                       // How different they can be
#define NUDGE_US        (100)                                                       // The most a frame is moved

static void _KeepInStep(uint64_t due,uint32_t frameTime) {
    uint64_t sync;
    uint32_t period;
    statistics.outOfStep = -1;
    if (speed != 1 || !DSPGetSync(&sync,&period) || abs((int)period - (int)frameTime) > NEARLY_US) return;
    int late = (int)((int64_t)(due - sync) % (int)period) + BEFORE_US;              // How long after the ideal time
    late %= (int)period;
    if (late > (int)period / 2) late -= period;
    if (late < -(int)period / 2) late += period;
    statistics.outOfStep = abs(late);
    int move = -late / 8;
    if (move > NUDGE_US) move = NUDGE_US;
    if (move < -NUDGE_US) move = -NUDGE_US;
    if (move == 0) move = -late;
    startTime += move;
}

static void _StartAgain(void) { startTime = COMClockMicroseconds();framesSince = 0; }

void C65SetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > C65_MAX_SPEED) ? C65_MAX_SPEED : times;
    _StartAgain();
}
int C65GetSpeed(void) { return speed; }

void C65Pause(bool on) { paused = on;framesLeft = 0;_StartAgain(); }
bool C65IsPaused(void) { return paused; }
void C65RunFrames(uint32_t frames) { C65Pause(true);framesLeft = frames; }
uint32_t C65FramesLeft(void) { return framesLeft; }
void C65DrawNextFrame(void) { drawNext = true;if (C64IsOn()) VIDRedraw(); else VIC3Redraw(); }
C65STATISTICS *KEEPINRAM(C65GetStatistics)(void) { statistics.cycles = c65Cycles;return &statistics; }

//
//      It runs flat out as the C65's ROM starts (READY_FRAMES at most), and while the drives are in use, and for
//      half a second after : a loader's gaps between files are covered.
//
#define READY_FRAMES    (600)
#define LOOK_EVERY      (8)                                                         // Frames, for READY.
static int busyFrames = 0,startingFrames = 0;

void C65DriveBusy(void) { busyFrames = 25; }
void C65Starting(bool on) { startingFrames = on ? READY_FRAMES : 0; }

static int _Speed(void) {
    if (busyFrames > 0) busyFrames--;
    if (startingFrames > 0 && --startingFrames % LOOK_EVERY == 0 && C65IsReady()) startingFrames = 0;
    const bool isDrive = C64IsOn() && C65Get1541Loading() == C65_LOAD_FLAT_OUT && D41IsBusy();
    if (busyFrames == 0 && startingFrames == 0 && !isDrive) return speed;
    _StartAgain();
    return 0;
}

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 */
bool C65Update(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    bool draw = true;
    static bool isFrameDue = true;
    static int speedNow = 1;
    if (isFrameDue) { speedNow = _Speed();isFrameDue = false; }                     // (Once a frame)
    if (speedNow != 0) {
        const uint64_t frameTime = C65_FRAME * 1000000ULL / C65_CLOCK;
        uint64_t due = startTime + framesSince * C65_FRAME * 1000000ULL / C65_CLOCK / speedNow;
        if (now < due) return false;
        if (now - due > frameTime * 10) { _StartAgain();due = now; }                // Far too late : start again from here.
        _KeepInStep(due,frameTime);
        draw = now - due < frameTime || now - lastDrawn >= LATE_US;
    }
    if (speedNow != 1) draw = now - lastDrawn >= SEEN_US;
    isFrameDue = true;
    if (C64IsOn() && !VIDReady()) draw = false;                                     // The machine never waits for the picture.
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // Don't draw over its screen.
    const bool isShowing = DBGIsShowing();
    if (isShowing) draw = false; else if (wasShowing) C65DrawNextFrame();
    wasShowing = isShowing;
    #endif
    if (draw) statistics.drawn++;
    C65RunFrame(draw);
    if (C64IsOn() && D41IsBusy()) STGLoading();                                     // Flash the LED
    if (draw) lastDrawn = COMClockMicroseconds();                                   // (The VIC-III's can take 40ms to draw, so from
                                                                                    // its end : then some are skipped, to keep up.)
    framesSince++;statistics.frames++;
    const int taken = COMClockMicroseconds() - now;
    statistics.busy += taken;
    if (speedNow != 0) C65AdjustTurbo(taken,C65_FRAME * 1000000ULL / C65_CLOCK / speedNow * TURBO_PERCENT / 100);
    if (framesLeft != 0) framesLeft--;
    return true;
}
