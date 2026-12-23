// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c02_state.c
//      Purpose :   WDC 65C02 : its state, interrupt lines and cycle table.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu65c02.h"

C02STATE c02;

/**
 * @brief      Set the IRQ line (level : held until the device clears it).
 */
void C02SetIRQ(bool asserted) {
    if (asserted) c02.lines |= C02_LINE_IRQ; else c02.lines &= ~C02_LINE_IRQ;
}

/**
 * @brief      An NMI (edge : taken once).
 */
void C02NMI(void) {
    c02.lines |= C02_LINE_NMI;
}

/**
 * @brief      End C02Execute() after the instruction running now.
 */
void C02StopExecution(void) {
    c02.lines |= C02_LINE_STOP;
}

//
//      Base cycles of each opcode (WDC W65C02S, with the Rockwell bit instructions). Added
//      when run : a page crossed by an indexed read, a branch taken (and to another page),
//      decimal ADC and SBC.
//
const uint8_t c02Cycles[256] = {
//  0 1 2 3 4 5 6 7 8 9 A B C D E F
    7,6,2,1,5,3,5,5,3,2,2,1,6,4,6,5,                                                // 0x
    2,5,5,1,5,4,6,5,2,4,2,1,6,4,6,5,                                                // 1x
    6,6,2,1,3,3,5,5,4,2,2,1,4,4,6,5,                                                // 2x
    2,5,5,1,4,4,6,5,2,4,2,1,4,4,6,5,                                                // 3x
    6,6,2,1,3,3,5,5,3,2,2,1,3,4,6,5,                                                // 4x
    2,5,5,1,4,4,6,5,2,4,3,1,8,4,6,5,                                                // 5x
    6,6,2,1,3,3,5,5,4,2,2,1,6,4,6,5,                                                // 6x
    2,5,5,1,4,4,6,5,2,4,4,1,6,4,6,5,                                                // 7x
    3,6,2,1,3,3,3,5,2,2,2,1,4,4,4,5,                                                // 8x
    2,6,5,1,4,4,4,5,2,5,2,1,4,5,5,5,                                                // 9x
    2,6,2,1,3,3,3,5,2,2,2,1,4,4,4,5,                                                // Ax
    2,5,5,1,4,4,4,5,2,4,2,1,4,4,4,5,                                                // Bx
    2,6,2,1,3,3,5,5,2,2,2,3,4,4,6,5,                                                // Cx
    2,5,5,1,4,4,6,5,2,4,3,3,4,4,7,5,                                                // Dx
    2,6,2,1,3,3,5,5,2,2,2,1,4,4,6,5,                                                // Ex
    2,5,5,1,4,4,6,5,2,4,4,1,4,4,7,5,                                                // Fx
};
