// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   4510 debugger, on the board and in the runtime.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined (the library and the runtime define it).
//      cpu_execute.h then calls its run loop CPUExecuteInstructions(), and defines
//      CPUExecute() to call DBGExecute(), which runs it at full speed. The 4510 has no spare
//      opcode, so breakpoints are CLV ($B8) patched into memory : the emulator stops on a
//      CLV at a break address (cpu4510.breakAddress[]), and anywhere else it is a CLV. It
//      starts off : the function keys do nothing until it is turned on, by the Windows key,
//      or by holding CTRL, SHIFT and ALT together. Then F6 stops it. The runtime's -debug option starts it on
//      and stopped. See documents/components/cpu4510.md
//
//      The screen is drawn in the middle of the display's frame buffer, over what is there,
//      which is put back when it goes. While it shows, the application should not draw
//      (DBGIsShowing()).
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define DBG_BREAK_OPCODE    (0xB8)                                                  // CLV, which stops at a break address.

void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
void DBGEnable(void);                                                               // Turn it on : the function keys work.
int DBGExecute(int cycles);                                                         // CPUExecute(), under the debugger
bool DBGIsShowing(void);                                                            // The debugger's screen is on the display.
int DBGDisassemble(uint16_t address,char *buffer);                                  // One instruction, returns its length.
int DBGStepOverAddress(uint16_t address);                                           // After a JSR/BSR there, else -1.

//
//      Defined in cpu_execute.h, with the application's memory macros.
//
int CPUExecuteInstructions(int cycles);                                             // The emulator's run loop.
uint8_t CPUPeek(uint16_t address);                                                  // Read memory, no I/O (CPU_FETCH).
uint8_t *CPUPointer(uint16_t address);                                              // Where that byte is (CPU_POINTER).
