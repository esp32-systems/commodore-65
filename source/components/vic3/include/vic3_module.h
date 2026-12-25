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

#define VIC3_LINES     (312)                                               // PAL
#define VIC3_FAST_CYCLES         (227)                                               // CPU cycles a line, 3.5MHz
#define VIC3_SLOW_CYCLES         (63)                                                // and 1MHz (a PAL C64's line)

//
//      What the VIC-III needs from the machine.
//
typedef struct _VIC3Access {
    void (*setInterrupt)(bool asserted);                                            // Its IRQ line changed.
    void (*romMappingChanged)(void);                                                // Register $30's ROM bits changed.
    void (*speedChanged)(bool fast);                                                // Register $31's FAST bit was written.
} VIC3ACCESS;

void VIC3Initialise(const VIC3ACCESS *access,uint8_t *memory);                        // RAM ($00000-$1FFFF), ROM ($20000-$3FFFF)
void VIC3Reset(void);
void VIC3Write(int reg,uint8_t data);                                                // reg $00-$7F
uint8_t VIC3Read(int reg);
void VIC3WritePalette(int index,uint8_t data);                                       // $000-$2FF : red, green, blue nibbles
void VIC3SelectBank(int bank);                                                       // VIC-II 16K bank 0-3, from CIA2
void VIC3SelectRAM(uint8_t *seen);                                                   // The 128K seen as RAM (NULL : the RAM)
bool VIC3IsNewMode(void);                                                            // The VIC-III's registers are unlocked.
uint8_t VIC3Register(int reg);                                                       // A register as written.
bool VIC3RenderScanline(void);                                                       // The next line : true at a frame's start
void VIC3Flush(void);                                                               // Wait for the lines given out to be drawn
bool VIC3IsOutputting(void);                                                        // This is the task that draws them
void VIC3Redraw(void);                                                              // Draw lines that haven't changed too
void VIC3CheckRasterInterrupt(void);
void VIC3SetFrameSkip(bool skip);                                                    // Don\'t draw (but keep counting)
void VIC3SkipDrawing(bool skip);                                                     // This frame not drawn (flat out)
bool VIC3GetTextScreen(uint8_t **chars,int *columns,int *rows);                      // The characters, if a text mode
