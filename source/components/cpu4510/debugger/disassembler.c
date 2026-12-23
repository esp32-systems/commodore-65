// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disassembler.c
//      Purpose :   4510 debugger : disassembly, and where step over stops.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "common_module.h"
#include "cpu_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

/**
 * @brief      Disassemble one instruction, from memory as the CPU sees it (no I/O side
 *             effects). A breakpoint is shown as the instruction it replaced, as memory is
 *             only patched while running.
 *
 * @param[in]  address  Where it is
 * @param      buffer   The text
 *
 * @return     The instruction's length
 */
int DBGDisassemble(uint16_t address,char *buffer) {
    return CPUIs6510(address) ? CPUDisassemble6510(address,CPUPeek,buffer) : CPUDisassemble(address,CPUPeek,buffer);
}

/**
 * @brief      Where step over stops : after a subroutine call (JSR in any of its modes, or
 *             BSR), all of which are 3 bytes long.
 *
 * @param[in]  address  The instruction
 *
 * @return     The address after it, or -1 if it is not a call.
 */
int DBGStepOverAddress(uint16_t address) {
    uint8_t op = CPUPeek(address);
    if (CPUIs6510(address) && op != 0x20) return -1;                                // (The 6510's only call.)
    if (op == 0x20 || op == 0x22 || op == 0x23 || op == 0x63) return (address + 3) & 0xFFFF;
    return -1;
}
