// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu6502.h
//      Purpose :   NMOS 6502 : its state. C64 mode's 6510, and the 1541's 6502.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define M65_LAST_BRANCH     (1)                                                     // A branch in one page looks for interrupts sooner
#define M65_LAST_VECTOR     (2)                                                     // BRK or an IRQ : an NMI can take it over
#define M65_LAST_NMI        (3)
#define M65_LAST_CLI        (4)                                                     // CLI or PLP cleared I : too late for an IRQ

typedef struct {
    uint8_t a,x,y,s,p;                                                              // Registers
    uint16_t pc;
    volatile uint8_t lines;                                                         // Interrupt lines, M65_LINE_xxx
    bool held;                                                                      // IRQ is asserted, but masked : not in lines
    bool jammed;                                                                    // An instruction stopped it, until a reset
    uint64_t totalCycles;                                                           // Cycles run since the reset.
    int32_t breakAddress[2];                                                        // The debugger's, while M65_LINE_BREAK is set :
    uint8_t last;                                                                   // What it stopped after (M65_LAST_xx)
    bool breakHit;                                                                  // it stopped at one.
} M65STATE;

#define M65_LINE_IRQ        (0x01)                                                  // IRQ line asserted
#define M65_LINE_NMI        (0x02)                                                  // NMI edge seen, not yet taken
#define M65_LINE_STOP       (0x04)                                                  // M65Stop() was called
#define M65_LINE_BREAK      (0x08)                                                  // There are breakpoints to look for
#define M65_LINE_NEW        (0x10)                                                  // Just asserted : one more instruction first
#define M65_LINE_SEI        (0x80)                                                  // SEI or PLP has just set I : not in time for an IRQ
#define M65_LINE_LATE       (0x40)                                                  // An IRQ taken back too late to stop it
#define M65_LINE_SO         (0x20)                                                  // The SO pin : sets V

#define M65_P_N             (0x80)                                                  // Status register bits.
#define M65_P_V             (0x40)
#define M65_P_U             (0x20)                                                  // (Always 1)
#define M65_P_B             (0x10)
#define M65_P_D             (0x08)
#define M65_P_I             (0x04)
#define M65_P_Z             (0x02)
#define M65_P_C             (0x01)

void M65SetIRQ(M65STATE *cpu,bool asserted);
void M65NMI(M65STATE *cpu);
void M65Stop(M65STATE *cpu);                                                        // End its run after this instruction
void M65SetOverflow(M65STATE *cpu);                                                 // SO

int M65Disassemble(uint16_t address,uint8_t (*read)(uint16_t a),char *buffer);      // One instruction, returns its length

extern const uint8_t m65Cycles[256];                                                // Base cycles of each opcode
