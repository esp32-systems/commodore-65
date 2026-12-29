// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_c64.h
//      Purpose :   C64 mode : a C64, made of the C128's parts. For the machine's own files.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "c65_module.h"
#include "cpu6502.h"
#include "cia_module.h"
#include "sid_module.h"

#define C64_BASIC       (c65Memory + C65_RAM_SIZE + 0xA000)                         // In the C65's ROM
#define C64_KERNAL      (c65Memory + C65_RAM_SIZE + 0xE000)
#define C64_CHARACTERS  (c65Memory + C65_RAM_SIZE + 0xD000)
#define COLOUR_RAM      (0x1F800)                                                   // In c65Memory
#define C64_RESET       (0xFCE2)                                                    // The KERNAL's
#define C64_IOINIT      (0xFDA3)                                                    // The KERNAL's, where C64 mode goes on from

//
//      The chips, which c65_c64.c gives. left is the cycles left after this instruction (m65_execute.h).
//
typedef struct {
    uint8_t (*read)(uint16_t a,int left);
    void (*write)(uint16_t a,uint8_t d,int left);
    void (*changed)(void);                                                          // The port
} C64CHIPS;

//      c65_c64memory.c
extern M65STATE cpu6510;
bool C64MemoryInitialise(const C64CHIPS *chips);
void C64MemoryStart(void);
uint8_t C64Port(void);                                                              // What $0001 puts out
#define C64_CHIP_CODE   (0x11)                                                      // $D000 to $D010, where the sprites are
void C64SetChipCode(int reg,uint8_t d);                                             // One has been written
uint8_t C64Peek(uint16_t a);                                                        // As the 6510 sees it, but not the chips
void C64Poke(uint16_t a,uint8_t d);
void C64Store(uint16_t a,uint8_t d);                                                // As an instruction does
void C64CPUReset(void);
int C64CPUExecute(int cycles);

//      c65_c64.c
bool C64Initialise(void);
void C64Set1541(const uint8_t *rom);                                                // It has to stay
void C64Start(void);                                                                // From the 4510's registers, and c65Clock
void C64Stop(void);
bool C64IsOn(void);
void C64RunFrame(bool draw);
void C64Interrupt1(bool on,bool early);                                             // The CIAs' connections, while it is on
void C64Interrupt2(bool on,bool early);
uint8_t C64SerialIn(void);
void C64PortChanged(void);
void C64KeysChanged(void);
void C64PressNMI(void);
uint8_t C64ReadIO(uint16_t a);
void C64WriteIO(uint16_t a,uint8_t d);
bool C64IsTurbo(void);
void C64AdjustTurbo(int taken,int most);
int C64FrameCycle(void);

//      c65_patches.c : the C64 KERNAL's serial routines
#define C64_LOAD_LOOP   (0xF4F3)                                                    // In the KERNAL : LOAD's, once it has the address,
#define C64_LOAD_DONE   (0xF528)                                                    // and after it
#define C64_CATCH       (0x02)                                                      // What jams the 6510, in place of each
typedef enum { C64_SERIAL_C65,C64_SERIAL_CAUGHT,C64_SERIAL_REAL } C64SERIAL;        // The 4510's, caught, or left alone
void C65PatchC64(C64SERIAL how);

//      c65_c64video.c
bool VIDInitialise(void);
void VIDShow(bool c64);                                                             // Its picture, or the VIC-III's. Clears the display
bool VIDReady(void);                                                                // All that was queued is drawn
void VIDFlush(void);                                                                // Wait for that
void VIDRedraw(void);                                                               // Draw lines that haven't changed too
void VIDStartFrame(bool draw);
void VIDEndLine(int line);
