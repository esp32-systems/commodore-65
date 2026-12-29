// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   CPU debugger, on the board and in the runtime.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined. The machine calls DBGExecute() to run the 4510 or 6510, whichever
//      it is, at full speed, with the breakpoints in its breakAddress[] : it stops before running one. Scroll
//      Lock stops it and shows the debugger's screen ; the runtime's -debug option starts it stopped.
//
//      The screen is drawn in the middle of the display's frame buffer, over what is there,
//      which is put back when it goes. While it shows, the machine should not draw
//      (DBGIsShowing()).
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef void (*DBGINFOFUNCTION)(int item,const char **name,char *value);            // Some of the machine's own : 0-5 are in
                                                                                    // the first column, 6-8 in the second

void DBGSetMachine(uint8_t (*peek)(uint16_t address),DBGINFOFUNCTION info,void (*reset)(void));
void DBGSetPages(uint8_t (*read)(int page,uint16_t offset),int pages,int first);    // Memory the CPU may not see (F3)
void DBGSetIdle(void (*function)(void));                                            // Called all the time while stopped
void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
int DBGExecute(int cycles);                                                         // The CPU, under the debugger : the 4510 (CPUExecute()),
bool DBGIsShowing(void);                                                            // The debugger's screen is on the display.
void DBGKeyPressed(uint8_t code);                                                   // For every key, as it goes down, that isn't the menu's
bool DBGIsStopped(void);
int DBGStepOverAddress(uint16_t address);                                           // After a JSR there, else -1.
int DBGExecute6510(int cycles);                                                     // or the 6510, which is C64 mode's
void DBGAfterReset(void);                                                           // Call it when the CPU has been reset.

#define DBG_BREAK_OPCODE (0xB8)                                                     // The 4510 has no spare one. This is CLV, which stops
                                                                                    // at a break address, and elsewhere is a CLV.
//
//      Defined in cpu_execute.h, with the application's memory macros.
//
int CPUExecuteInstructions(int cycles);                                             // The 4510's run loop
uint8_t CPUPeek(uint16_t address);                                                  // Read memory, no I/O (CPU_FETCH)
uint8_t *CPUPointer(uint16_t address);                                              // Where that byte is (CPU_POINTER)
