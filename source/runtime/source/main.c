// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Runtime main program.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#include <string.h>
#include <SDL3/SDL_main.h>                                                         // Only in the file with main() : SDL3 needs it on some platforms.

bool isAppRunning = true;

#define FRAME_RATE  (60)                                                            // As the board's display (1280x720, 60Hz).

static uint32_t nextUpdateTime = 0,firstFrameTime = 0,frameNumber = 0;

/**
 * @brief      Is the app still running (for simulator)
 *
 * @return     true if the app is still running.
 */
bool COMAppRunning(void) {
    return isAppRunning;
}


static int exitCode = 0;

/**
 * @brief      Close the runtime, as ESC or closing the window does : COMAppRunning() is
 *             false from now on, so the application's loop ends, and the runtime exits with
 *             the code given. So a test can end itself, and say whether it passed.
 *
 * @param[in]  code  The exit code : 0 is success.
 */
void SYSExit(int code) {
    if (isAppRunning) {
        printf("Exiting with code %d.\n",code);
        exitCode = code;
    }
    isAppRunning = false;
}

/**
 * @brief      Yield, body executed at FRAME_RATE
 *
 * @return     true if a frame was drawn.
 */
bool SYSYield(void) {
    uint32_t now = COMClock();
    if (now >= nextUpdateTime) {                                                    // So do this to limit the repaint rate to the frame rate.
        if (firstFrameTime == 0 || now - nextUpdateTime > 100) {                    // First frame, or fallen behind : start timing again.
            firstFrameTime = now;frameNumber = 0;
        }
        frameNumber++;                                                              // Work out next VSync, from the first frame so
        if (frameNumber == FRAME_RATE) {                                            // it is FRAME_RATE exactly, not whole ms apart.
            firstFrameTime += 1000;frameNumber = 0;                                 // (A second's worth : start from there.)
        }
        nextUpdateTime = firstFrameTime + frameNumber * 1000 / FRAME_RATE;
        if (SYSPollUpdate() == 0) isAppRunning = false;                             // Redraw
        return true;
    }
    return false;
}

/**
 * @brief      Main program.
 *
 * @param[in]  argc  The count of arguments
 * @param      argv  The arguments array
 *
 * @return     { description_of_the_return_value }
 */


int main(int argc,char *argv[]) {
    bool headless = false,debug = false;
    SYSSetArguments(argc,argv);                                                     // (The application may have its own.)
    for (int i = 1;i < argc;i++) {                                                  // Options
        if (strcmp(argv[i],"-headless") == 0) headless = true;                      // -headless : no window or sound
        if (strcmp(argv[i],"-debug") == 0) debug = true;                            // -debug : start in the CPU debugger
        if (strcmp(argv[i],"-control") == 0 && !SERListen(6565)) {                  // -control : the serial link on TCP
            printf("Can't listen on port 6565.\n");
            return 1;
        }
        if (strcmp(argv[i],"-uart") == 0 && !SERListenUart(6511)) {                 // -uart : the C65's UART on TCP
            printf("Can't listen on port 6511.\n");
            return 1;
        }
    }
    if (headless && debug) {                                                        // It couldn't be seen, or left.
        printf("-debug and -headless can't be used together.\n");
        return 1;
    }
    #ifdef CPU_DEBUGGER
    if (debug) DBGStartStopped();
    #endif
    SYSOpen(false,headless);                                                        // Start SDL and Mouse/Controller/Sound that use it
    MAINPROGRAM();                                                                  // Run the program
    SYSClose();                                                                     // Close down
    return exitCode;
}
