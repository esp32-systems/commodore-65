// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module.h
//      Purpose :   CSG 4510 (65CE02 core, with the MAP instruction) CPU emulation, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      The behaviour and the cycle counts follow xemu's 65CE02 emulation (cpu65.c), by
//      LGB (Gabor Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <common_module.h>

//
//      The CPU's state. It can be read or changed between calls to CPUExecute(), not
//      during one (the registers are held in locals while it runs).
//
typedef struct _CPU4510State {
    uint8_t a,x,y,z;                                                                // Registers
    uint8_t b;                                                                      // Base page (high byte of the zero page)
    uint8_t s,sph;                                                                  // Stack pointer, low and high bytes
    uint8_t p;                                                                      // Status : N V E B D I Z C (B is never set here)
    uint16_t pc;
    bool slow;                                                                      // 1MHz : the 6502's cycle counts, not the 65CE02's.
    bool mapInhibit;                                                                // MAP run, no interrupts until EOM (NOP).
    uint8_t map[4];                                                                 // A X Y Z when MAP was last run (zero after a reset).
    uint8_t lastCycles;                                                             // Cycles of the last instruction : no interrupt after a 1 cycle one.
    bool breakEnabled;                                                              // Debugger : CLV at a break address stops,
    int32_t breakAddress[2];                                                        // (the breakpoint, the step over address, -1 none)
    bool breakHit;                                                                  // and sets this, the PC on the CLV.
    bool is6510;                                                                    // Code in RAM is the 6510's (CPUSet6510()),
    uint8_t linesSeen;                                                              // The 6510's : lines it has run an
                                                                                    // instruction since.
    bool jammed;                                                                    // and one of its JAMs has stopped it.
    volatile uint8_t lines;                                                         // Interrupt lines, CPU_LINE_xxx
    uint64_t totalCycles;                                                           // Cycles run since the reset.
    uint64_t frameStart;                                                            // It, when the display's frame began : the
                                                                                    // application sets it, for the debugger.
} CPU4510STATE;

extern CPU4510STATE cpu4510;

#define CPU_LINE_IRQ        (0x01)                                                  // IRQ line asserted
#define CPU_LINE_NMI        (0x02)                                                  // NMI edge seen, not yet taken
#define CPU_LINE_STOP       (0x04)                                                  // CPUStopExecution() was called : with
                                                                                    // the lines, so one test each instruction.

#define CPU_P_N             (0x80)                                                  // Status register bits.
#define CPU_P_V             (0x40)
#define CPU_P_E             (0x20)                                                  // 8 bit stack (the 6502's) when set.
#define CPU_P_B             (0x10)                                                  // Only in the byte pushed by BRK and PHP.
#define CPU_P_D             (0x08)
#define CPU_P_I             (0x04)
#define CPU_P_Z             (0x02)
#define CPU_P_C             (0x01)

void CPUSetIRQ(bool asserted);                                                      // Set the IRQ line (level)
void CPUNMI(void);                                                                  // Pulse NMI (edge)
void CPUSetSlow(bool slow);                                                         // 1MHz (6502 cycles) or 3.5MHz (65CE02 cycles)
void CPUStopExecution(void);                                                        // End CPUExecute() after this instruction.
void CPUSet6510(bool is6510);                                                       // Run code in RAM as a 6510 (a reset ends it)
bool CPUIs6510(uint16_t address);                                                   // Is the code there for the 6510 ?
int CPU6510Execute(int cycles);                                                     // cpu6510_execute.h : used by CPUExecute()

//
//      Disassembly (src/cpu_disassemble.c).
//
int CPUDisassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer);        // Returns the length.
int CPUDisassemble6510(uint16_t address,uint8_t (*read)(uint16_t),char *buffer);

//
//      These two are in cpu_execute.h, which one C file of the application includes after
//      defining CPU_READ(address) and CPU_WRITE(address,data). See documents/components/cpu4510.md
//
void CPUReset(void);                                                                // Reset : the PC is loaded from $FFFC.
int CPUExecute(int cycles);                                                         // Run for at least that many cycles, returns cycles run.
