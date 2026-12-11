// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_module.h
//      Purpose :   The Commodore 65 : the chips, memory and I/O together, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
//      Adapted from xemu's C65 emulator (targets/c65/commodore_65.c), by LGB (Gabor
//      Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

#define C65_ROM_SIZE    (0x20000)                                                   // 128K ROM,
#define C65_RAM_SIZE    (0x20000)                                                   // 128K RAM.

bool C65Initialise(const uint8_t *rom);                                             // The machine, reset.
void C65Reset(void);
bool C65RunScanline(void);                                                          // true at the end of a frame
void C65RunFrame(void);                                                             // A frame (1/50s), and the keyboard.
uint8_t C65ReadPhysical(uint32_t address);                                          // 20 bit address
void C65TypeText(const char *text);                                                  // Type, as on the keyboard
bool C65InsertDisk(int drive,const char *image);                                    // A D81 file in drive 0 or 1 (NULL : out)
