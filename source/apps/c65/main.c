// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Commodore 65.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the C65 in real time, a frame every 50th of a second. default.d81, in the top
//      directory of the SD card (the runtime's storage directory), is put in drive 0. The
//      Windows key (or CTRL SHIFT ALT) turns the debugger on (make run ARGS=-debug starts
//      it stopped).
//

#include "c65pc.h"
#include "cpu_module.h"

extern const uint8_t c65Rom[];                                                      // c65_rom.c, made from the ROM.
extern const uint32_t c65Rom_size;

#define FRAME_US        (20000)                                                     // 50 frames a second
#define STARTUP_DISK    "default.d81"                                               // In drive 0 at the start

/**
 * @brief      Run the C65.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    if (c65Rom_size != C65_ROM_SIZE || !C65Initialise(c65Rom)) {
        LOG("Cannot start the C65");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    if (STGIsAvailable()) C65InsertDisk(0,STARTUP_DISK);                            // (Logged if it isn't there.)
    LOG("C65 running at $%04X",cpu4510.pc);
    uint64_t next = COMClockMicroseconds(),busy = 0;
    uint32_t frames = 0;
    while (COMAppRunning()) {
        uint64_t now = COMClockMicroseconds();
        if (now >= next) {
            if (now - next > 10 * FRAME_US) next = now;                             // Too far behind : catch up.
            next += FRAME_US;
            C65RunFrame();
            busy += COMClockMicroseconds() - now;
            if (++frames == 250) {                                                  // Every 5 seconds, how busy.
                LOG("%u%% of the time running the C65",(unsigned)(busy * 100 / (250 * FRAME_US)));
                frames = 0;busy = 0;
            }
        }
        COMUpdate();
    }
    return 0;
}
