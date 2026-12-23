// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dma_module.h
//      Purpose :   C65 DMA controller ("DMAgic", F018A or F018B) emulation, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's (targets/c65/dma65.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

//
//      Modulo (rectangular) addressing, as the C65 specification describes it. 0 ignores it,
//      as the MEGA65 does (its DMAgic reads the modulo bits but doesn't use them) : jobs are
//      then linear, with a 16 bit count.
//
#ifndef DMA_MODULO
#define DMA_MODULO      (1)
#endif

//
//      The machine's memory, as the DMA controller sees it : 20 bit addresses (it has no
//      MAP), and the 4K of I/O ($000-$FFF for $D000-$DFFF).
//
typedef struct _DMAAccess {
    uint8_t (*readMemory)(uint32_t address);
    void (*writeMemory)(uint32_t address,uint8_t data);
    uint8_t (*readIO)(uint32_t address);
    void (*writeIO)(uint32_t address,uint8_t data);
    uint8_t *(*memory)(uint32_t address,int count,bool write);                      // Where that many bytes are, if all are
} DMAACCESS;                                                                        // plain memory in one piece, or NULL.

void DMAInitialise(const DMAACCESS *access,const uint8_t *rom);                     // The ROM picks the revision.
void DMAReset(void);
void DMAWrite(int reg,uint8_t data);                                                // Writing register 0 starts it.
uint8_t DMARead(int reg);                                                           // The status
bool DMAIsBusy(void);                                                               // A job is running : the CPU waits.
int DMARun(int cycles);                                                             // Run it for about that many cycles.
