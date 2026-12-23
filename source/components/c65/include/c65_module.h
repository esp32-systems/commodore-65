// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_module.h
//      Purpose :   The Commodore 65 : the chips, memory and I/O together, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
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
#define C65_EXPANSION_START (0x80000)                                               // 1MB of expansion RAM : the CPU sees
#define C65_EXPANSION_SIZE  (0x100000)                                              // half, at $80000-$FFFFF.

#ifndef C65_ROM_PATCHES                                                             // Fix the 911210 ROM's bugs
#define C65_ROM_PATCHES (1)                                                         // (c65_patches.c) : 0, as it is.
#endif

bool C65Initialise(const uint8_t *rom);                                             // The machine, reset.
void C65Reset(void);
bool C65RunScanline(void);                                                          // true at the end of a frame
extern uint64_t c65Cycles;                                                          // The CPU's cycles run, ever
extern uint64_t c65TimeCPU,c65TimeDMA,c65TimeVIC,c65TimeOther;                      // Microseconds in each (C65RunScanline)
bool C65RunFrame(bool late);                                                        // A frame (not drawn, if late) : true if drawn
uint8_t C65ReadPhysical(uint32_t address);                                          // 20 bit address
void C65WritePhysicalMemory(uint32_t address,uint8_t data);                         // (RAM only)
uint8_t C65ReadCPU(uint16_t address);                                               // As the CPU sees it now (I/O too)
void C65WriteCPU(uint16_t address,uint8_t data);
#define C65_UNITS       (4)                                                         // Drives 0-3 : units 8-11
const char *C65GetDisk(int drive);                                                  // Where a unit is : an image, or a directory (ending /)
bool C65GetTextScreen(uint8_t **chars,int *columns,int *rows);                      // The text screen, if it is one
void C65TypeText(const char *text);                                                  // Type, as on the keyboard
bool C65DiskMenuUpdate(void);
void C65SetFast(bool fast);                                                         // Flat out (also $D6FF bit 0)
bool C65IsFast(void);
bool C65IsTurbo(void);                                                              // POKE 0,65 : only the CPU is faster
void C65SetOnly4510(bool only);                                                     // No 6510 in C64 mode (also $D6FF bit 1)
bool C65IsRunningFast(void);                                                        // Flat out, or the drives busy
bool C65IsReady(void);                                                              // The screen says READY.
void C65ResetAndType(const char *text);                                             // Reset, then type when READY.                                                       // Print Screen : the disk menu (true : open)
bool C65IsTyping(void);                                                             // Still typing
bool C65InsertDisk(int drive,const char *path);                                     // A D64/D71/D81 image, or a directory (NULL : the top)
