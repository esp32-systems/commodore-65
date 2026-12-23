// *******************************************************************************************
//
//      Name :      dormann.c
//      Purpose :   Runs one of Klaus Dormann's tests (a 64K image, started at $0400) on the
//                  65C02 core, in flat memory or the X16's map, until it traps : on its
//                  success address if it passed. For the PC harness and the board's test.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#include <string.h>
#include <stdbool.h>
#include "cpu65c02.h"
#include "x16_memory.h"

extern uint8_t flatMemory[0x10000];

static uint8_t _Peek(bool x16,uint16_t a) {
    if (!x16) return flatMemory[a];
    if (a < 0xA000) return x16Low[a];
    if (a < 0xC000) return x16BankedRAM[x16Low[0] % X16_RAM_BANKS][a - 0xA000];
    return x16ROM[x16Low[1] % X16_ROM_BANKS][a - 0xC000];
}

//
//      A trap : JMP to itself, or a branch to itself.
//
static bool _IsTrap(bool x16,uint16_t pc) {
    uint8_t op = _Peek(x16,pc);
    if (op == 0x4C) return (_Peek(x16,pc + 1) | (_Peek(x16,pc + 2) << 8)) == pc;
    if ((op & 0x1F) == 0x10 || op == 0x80) return _Peek(x16,pc + 1) == 0xFE;
    return false;
}

/**
 * @brief      Run a test.
 *
 * @param      image    Its 64K
 * @param[in]  x16      In the X16's memory map (else flat)
 *
 * @return     The address it trapped at (its success address if it passed). c02.totalCycles
 *             is the cycles it took.
 */
uint16_t DormannRun(const uint8_t *image,bool x16) {
    if (x16) {
        X16MemoryInitialise();
        memcpy(x16Low,image,0xA000);
        x16Low[0] = x16Low[1] = 0;                                                  // (Banks 0)
        memcpy(x16BankedRAM[0],image + 0xA000,0x2000);
        memcpy(x16ROM[0],image + 0xC000,0x4000);
        X16SetBanks();
        X16Reset();
    } else {
        memcpy(flatMemory,image,0x10000);
        FlatReset();
    }
    c02.pc = 0x0400;                                                                // The tests start here.
    while (c02.totalCycles < 2000000000ull) {                                       // (Not for ever.)
        if (x16) X16Execute(10000); else FlatExecute(10000);
        if (_IsTrap(x16,c02.pc)) {                                                  // A trap if it stays there.
            uint16_t pc = c02.pc;
            if (x16) X16Execute(1); else FlatExecute(1);
            if (c02.pc == pc) break;
        }
    }
    return c02.pc;
}
