// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Tests the 65C02 core on the board, and times it : Klaus Dormann's 6502
//                  functional test and 65C02 extended opcodes test, each in flat memory and
//                  in the Commander X16's memory map (its bank registers at $00 and $01, I/O
//                  at $9F00, banked RAM and ROM, in PSRAM). Logs the results, every 5 seconds.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "c65pc.h"
#include "cpu65c02.h"
#include "x16_memory.h"

extern const uint8_t test6502[],test65C02[];

typedef struct {
    const char *name;
    const uint8_t *image;
    uint16_t success;                                                               // Its "jmp *" when passed
} TEST;

static const TEST tests[] = {
    { "6502 functional",test6502,0x3469 },
    { "65C02 extended",test65C02,0x24F1 },
};

static void RunAll(void) {
    bool ok = true;
    for (int i = 0;i < 2;i++) {
        for (int x16 = 0;x16 < 2;x16++) {
            uint64_t t0 = COMClockMicroseconds();
            uint16_t pc = DormannRun(tests[i].image,x16);
            uint64_t us = COMClockMicroseconds() - t0;
            bool passed = pc == tests[i].success;
            ok &= passed;
            LOG("65C02 %-16s %-4s %s at $%04X : %u cycles in %u ms, %u.%u MHz",tests[i].name,x16 ? "X16" : "flat",
                    passed ? "passed" : "FAILED",pc,(unsigned)c02.totalCycles,(unsigned)(us / 1000),
                    (unsigned)(c02.totalCycles / us),(unsigned)(c02.totalCycles * 10 / us % 10));
        }
    }
    LOG(ok ? "65C02 all passed" : "65C02 FAILED");
}

int MAINPROGRAM(void) {
    uint32_t next = COMClock();
    while (COMAppRunning()) {
        if (COMClock() >= next) {
            RunAll();
            next = COMClock() + 5000;
        }
        COMUpdate();
    }
    return 0;
}
