// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cia_module.h
//      Purpose :   MOS 6526 CIA emulation, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's CIA emulation (cia6526.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later. As xemu's, it is what the C64
//      and C65 need, not cycle exact : the timers run in steps (a scanline's cycles), and
//      the time of day clock is set from a clock rather than counted.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

typedef struct _CIAState {
    void (*outA)(uint8_t data);                                                     // Port A or B written (or its DDR).
    void (*outB)(uint8_t data);
    uint8_t (*inA)(void);                                                           // Port A or B read.
    uint8_t (*inB)(void);
    void (*setInterrupt)(bool asserted);                                            // The interrupt line changed.
    uint8_t pra,prb,ddra,ddrb;                                                      // Ports and their directions
    int32_t timerA,timerB;                                                          // Timer counts
    uint8_t latchAL,latchAH,latchBL,latchBH;                                        // Timer latches
    uint8_t cra,crb;                                                                // Control registers
    uint8_t icrMask,icrData;                                                        // Interrupt mask and flags
    bool interrupt;                                                                 // Interrupt line asserted
    uint8_t sdr;                                                                    // Serial data
    uint8_t tod[4],todAlarm[4];                                                     // Time of day : 10ths, s, m, h (BCD)
} CIASTATE;

void CIAInitialise(CIASTATE *cia,void (*outA)(uint8_t),void (*outB)(uint8_t),
                   uint8_t (*inA)(void),uint8_t (*inB)(void),void (*setInterrupt)(bool));
void CIAReset(CIASTATE *cia);
uint8_t CIARead(CIASTATE *cia,int reg);
void CIAWrite(CIASTATE *cia,int reg,uint8_t data);
void CIATick(CIASTATE *cia,int cycles);
void CIASetTimeOfDay(CIASTATE *cia,uint32_t ms);
