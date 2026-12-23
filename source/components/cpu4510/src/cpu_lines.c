// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_lines.c
//      Purpose :   4510 state, interrupt lines and speed.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"

CPU4510STATE cpu4510;

/**
 * @brief      Set the IRQ line. It is a level : the interrupt is taken while it is asserted
 *             and I is clear.
 *
 * @param[in]  asserted  true if asserted
 */
void CPUSetIRQ(bool asserted) {
    if (asserted) {
        cpu4510.lines |= CPU_LINE_IRQ;
    } else {
        cpu4510.lines &= ~CPU_LINE_IRQ;
    }
}

/**
 * @brief      Pulse the NMI line : it is taken once, before the next instruction.
 */
void CPUNMI(void) {
    cpu4510.lines |= CPU_LINE_NMI;
}

/**
 * @brief      Set the speed : 1MHz uses the 6502's cycle counts, as the C64 did, 3.5MHz
 *             the 65CE02's.
 *
 * @param[in]  slow  true for 1MHz
 */
void CPUSetSlow(bool slow) {
    cpu4510.slow = slow;
}

/**
 * @brief      End CPUExecute() after the instruction running now. For something done by a
 *             write, which must be seen before the CPU carries on (e.g. starting a DMA).
 */
void CPUStopExecution(void) {
    cpu4510.lines |= CPU_LINE_STOP;
}

/**
 * @brief      Run code in RAM as a 6510, for a C64's programs, if the application has the
 *             6510 core (CPU_HAS_6510). A reset ends it.
 *
 * @param[in]  is6510  true to
 */
void CPUSet6510(bool is6510) {
    cpu4510.is6510 = is6510;
    if (!is6510) cpu4510.jammed = false;
}
