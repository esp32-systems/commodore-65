// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu65c02.h
//      Purpose :   WDC 65C02 CPU emulation : its state, and the calls into it.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t a,x,y,s,p;                                                              // Registers
    uint16_t pc;
    volatile uint8_t lines;                                                         // Interrupt lines, C02_LINE_xxx
    bool waiting;                                                                   // WAI : until an interrupt line
    bool stopped;                                                                   // STP : until a reset
    uint64_t totalCycles;                                                           // Cycles run since the reset.
} C02STATE;

extern C02STATE c02;

#define C02_LINE_IRQ        (0x01)                                                  // IRQ line asserted
#define C02_LINE_NMI        (0x02)                                                  // NMI edge seen, not yet taken
#define C02_LINE_STOP       (0x04)                                                  // C02StopExecution() was called

#define C02_P_N             (0x80)                                                  // Status register bits.
#define C02_P_V             (0x40)
#define C02_P_U             (0x20)                                                  // (Always 1)
#define C02_P_B             (0x10)
#define C02_P_D             (0x08)
#define C02_P_I             (0x04)
#define C02_P_Z             (0x02)
#define C02_P_C             (0x01)

void C02Reset(void);                                                                // In c02_execute.h, so
int C02Execute(int cycles);                                                         // in the application.
void C02SetIRQ(bool asserted);                                                      // In the library.
void C02NMI(void);
void C02StopExecution(void);

extern const uint8_t c02Cycles[256];                                                // Base cycles of each opcode
