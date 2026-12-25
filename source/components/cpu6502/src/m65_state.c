// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      m65_state.c
//      Purpose :   NMOS 6502 : interrupt lines and cycle table.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The table of cycles is partly from xemu, by LGB (Gabor Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//

#include "cpu6502.h"

/**
 * @brief      Set the IRQ line (level : held until the device clears it). One just asserted waits for
 *             one more instruction, as it is too late to stop that. Turrican needs it.
 */
void M65SetIRQ(M65STATE *cpu,bool asserted) {
    if (!asserted) { cpu->lines &= ~M65_LINE_IRQ;cpu->held = false; }
    else if (!(cpu->lines & M65_LINE_IRQ) && !cpu->held) cpu->lines |= M65_LINE_IRQ | M65_LINE_NEW;
}

void M65NMI(M65STATE *cpu) { cpu->lines |= M65_LINE_NMI | M65_LINE_NEW; }
void M65Stop(M65STATE *cpu) { cpu->lines |= M65_LINE_STOP; }
void M65SetOverflow(M65STATE *cpu) { cpu->lines |= M65_LINE_SO; }

//
//      Base cycles. Added when run : a page crossed by an indexed read, a branch taken (and to
//      another page).
//
const uint8_t m65Cycles[256] = {
//  0 1 2 3 4 5 6 7 8 9 A B C D E F
    7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6,                                                // 0x
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,                                                // 1x
    6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6,                                                // 2x
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,                                                // 3x
    6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6,                                                // 4x
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,                                                // 5x
    6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6,                                                // 6x
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,                                                // 7x
    2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,                                                // 8x
    2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,                                                // 9x
    2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,                                                // Ax
    2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,                                                // Bx
    2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,                                                // Cx
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,                                                // Dx
    2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,                                                // Ex
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,                                                // Fx
};
