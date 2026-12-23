// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_module_local.h
//      Purpose :   The Commodore 65, shared between its files.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's C65 emulator (targets/c65/commodore_65.c), by LGB (Gabor
//      Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "c65_module.h"
#include "cpu_module.h"
#include "cia_module.h"
#include "dma_module.h"
#include "vic3_module.h"
#include "sid_module.h"

//
//      The memory : RAM $00000-$1FFFF (the colour RAM is its last 2K, $1F800), the ROM
//      $20000-$3FFFF. Anything else in the 1M reads $FF.
//
#define MEMORY_SIZE     (C65_RAM_SIZE + C65_ROM_SIZE)
#define COLOUR_RAM_IO   (0x1F000)                                                   // + I/O address $800-$FFF
#define IO_VIRTUAL      (0x110000)                                                  // $D000-$DFFF is mapped here,
#define IO_START        (0x10FF00)                                                  // and anything from here is I/O.

extern uint8_t *c65Memory;
extern uint8_t *c65Expansion;                                                       // The expansion RAM (NULL : none)
extern uint8_t c65ExpansionControl;                                                 // Its controller's register ($D0A0)
void C65SetExpansionControl(uint8_t data);                                          // Write it
extern CIASTATE c65CIA1,c65CIA2;
extern SIDSTATE c65SID[2];                                                          // $D400 (right), $D440 (left)
extern uint8_t c65PortD607;

void C65ApplyMemoryConfig(void);
void C65PatchROM(uint8_t *rom);                                                    // Fix the ROM's bugs, in memory
bool C65PatchDrives(uint8_t *rom);                                                  // The kernal's disk routines to the drives
void C65WritePhysical(uint32_t address,uint8_t data);
uint8_t C65IORead(uint32_t address);
void C65IOWrite(uint32_t address,uint8_t data);
void C65FDCInitialise(void);
void C65DriveTrap(int function,bool c64);                                           // A patched kernal serial routine
void C65DriveReset(void);
void C65DriveBusy(void);                                                            // Flat out for a while
void C65DriveTrapRequest(int function);                                             // ($D6F0-$D6F9 written)
#define C65_TRAP_C65MODE    (8)                                                     // $D6F8 : the C65's reset is running
#define C65_TRAP_C64MODE    (9)                                                     // $D6F9 : the C64 kernal's is
#define C65_MODE_CODE       (0xFB97)                                                // Where the patches that write them are
uint8_t C65FetchCPU(uint16_t address);                                              // For the 6510 core (c65_6510.c)
void C65WriteCPUTwice(uint16_t address,uint8_t old,uint8_t data);
extern const uint16_t c65DriveTraps[2][8];                                          // The patched routines : C65, C64
void C65FDCReset(void);
uint8_t C65FDCRead(int reg);
void C65FDCWrite(int reg,uint8_t data);
void C65KeyboardUpdate(void);
bool C65KeyboardRestore(void);
uint8_t C65KeyboardReadB(uint8_t select,uint8_t effect);
uint8_t C65KeyboardReadA(uint8_t select,uint8_t effect);
void C65UartReset(void);                                                            // The UART, $D600-$D606
uint8_t C65UartRead(int reg);
void C65UartWrite(int reg,uint8_t data);
void C65UartUpdate(void);                                                           // (Each scanline.)
void C65UartInterrupts(bool irq,bool nmi);                                          // (Its interrupt lines.)
uint8_t C65MousePot(int axis);                                                      // (1351 mouse)
extern uint8_t c65FramesDrawn;                                                      // Frames drawn, ever (the low byte)
extern bool c65FastMode;                                                            // Flat out                                                      // 1351 mouse : 0 X, 1 Y
