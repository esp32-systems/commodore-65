// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic3_module.h
//      Purpose :   C65 VIC-III video chip emulation, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's (targets/c65/vic3.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

#define VIC_LINES_PER_FRAME     (312)                                               // PAL
#define VIC_FAST_CYCLES         (227)                                               // CPU cycles a line, 3.5MHz
#define VIC_SLOW_CYCLES         (63)                                                // and 1MHz (a PAL C64's line)

//
//      What the VIC-III needs from the machine.
//
typedef struct _VICAccess {
    void (*setInterrupt)(bool asserted);                                            // Its IRQ line changed.
    void (*romMappingChanged)(void);                                                // Register $30's ROM bits changed.
    void (*speedChanged)(bool fast);                                                // Register $31's FAST bit was written.
} VICACCESS;

void VICInitialise(const VICACCESS *access,uint8_t *memory);                        // RAM ($00000-$1FFFF), ROM ($20000-$3FFFF)
void VICReset(void);
void VICWrite(int reg,uint8_t data);                                                // reg $00-$7F
uint8_t VICRead(int reg);
void VICWritePalette(int index,uint8_t data);                                       // $000-$2FF : red, green, blue nibbles
void VICSelectBank(int bank);                                                       // VIC-II 16K bank 0-3, from CIA2
void VICSelectRAM(uint8_t *seen);                                                   // The 128K seen as RAM (NULL : the RAM)
bool VICIsNewMode(void);                                                            // The VIC-III's registers are unlocked.
uint8_t VICRegister(int reg);                                                       // A register as written.
bool VICRenderScanline(void);                                                       // The next line : true at a frame's start
void VICSetTiming(bool timed,int frames);                                           // Time this frame's output (standing for frames)
extern uint64_t vicTimeOutput,vicTimeSprites;                                       // Microseconds copying lines out, and
                                                                                    // drawing sprites (the log)
void VICCheckRasterInterrupt(void);
void VICSetFrameSkip(bool skip);
void VICSkipDrawing(bool skip);                                                     // This frame not drawn (flat out)
bool VICGetTextScreen(uint8_t **chars,int *columns,int *rows);                      // The characters, if a text mode                                                    // Don't draw (but keep counting).
