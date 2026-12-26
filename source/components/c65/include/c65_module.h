// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_module.h
//      Purpose :   The C65, whole : its interface.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"
#include <stdint.h>
#include <stdbool.h>

#define C65_ROM_SIZE    (0x20000)                                                   // 128K ROM,
#define C65_RAM_SIZE    (0x20000)                                                   // 128K RAM.
#define C65_EXPANSION_START (0x80000)                                               // 1MB of expansion RAM : the CPU sees
#define C65_EXPANSION_SIZE  (0x100000)                                              // half, at $80000-$FFFFF.

#define C65_CLOCK       (985248)                                                    // PAL's 1MHz clock, cycles a second
#define C65_LINE        (63)                                                        // and in a line
#define C65_LINES       (312)
#define C65_FRAME       (C65_LINE * C65_LINES)
#define C65_MAX_SPEED   (16)

#ifndef C65_ROM_PATCHES                                                             // Fix the 911210 ROM's bugs
#define C65_ROM_PATCHES (1)                                                         // (c65_patches.c) : 0, as it is.
#endif

typedef enum { START_C65,START_C64 } C65START;

typedef struct {
    uint64_t cycles,busy;                                                           // CPU cycles, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
} C65STATISTICS;

//      c65_machine.c
extern uint8_t *c65Memory;                                                          // 128K RAM, then the ROM
extern uint8_t *c65Expansion;                                                       // The expansion RAM (NULL : none)
bool C65Initialise(void);                                                           // Early, for its memory. false if there isn't enough
void C65SetROMs(const uint8_t *system,const uint8_t *rom1541);                      // Then these, before C65Reset()
void C65Reset(C65START start);
void C65RunFrame(bool draw);
bool C64IsOn(void);                                                                 // C64 mode, unless it is the 4510's
void C65SetOnly4510(bool only);                                                     // C64 mode as a real C65's (also $D6FF bit 1)
bool C65GetOnly4510(void);
void C65SetReal1541(bool on);                                                       // Have one, in C64 mode, for a D64 or G64
bool C65GetReal1541(void);
enum { C65_LOAD_REAL,C65_LOAD_QUICK,C65_LOAD_FLAT_OUT };                            // Its speed : a real one's, or LOAD is quick, or
void C65Set1541Loading(int how);                                                    // also everything is flat out while it is used
int C65Get1541Loading(void);
void C65DiskChanged(void);                                                          // What is in drive 8 is something else
void C65SetTurbo(bool on);                                                          // Only the CPU is faster (also POKE 0,65)
bool C65GetTurbo(void);
void C65AdjustTurbo(int taken,int most);
void C65PressNMI(void);
uint8_t C65Peek(uint16_t address);                                                  // As the CPU sees it now, but not the chips
void C65Poke(uint16_t address,uint8_t data);
uint8_t *C65Pointer(uint16_t address);                                              // Where the 4510 reads it
uint8_t C65PeekIO(uint16_t address);                                                // A chip's register, $D000 to $DFFF
void C65PokeIO(uint16_t address,uint8_t data);
uint8_t C65ReadPhysical(uint32_t address);                                          // 20 bit address
void C65WritePhysicalMemory(uint32_t address,uint8_t data);                         // (RAM only)
bool C65GetTextScreen(uint8_t **chars,int *columns,int *rows);                      // The text screen, if it is one
bool C65IsReady(void);                                                              // The screen says READY.
int C65FrameCycle(void);                                                            // The CPU's cycles since the frame began

//      c65_run.c
bool C65Update(void);                                                               // Run a frame, if it is time. true if it did
void C65SetSpeed(int times);                                                        // Times real speed, 0 for flat out (also $D6FF bit 0)
int C65GetSpeed(void);
void C65Pause(bool on);
bool C65IsPaused(void);
void C65RunFrames(uint32_t frames);                                                 // Run some, then pause
uint32_t C65FramesLeft(void);
void C65DrawNextFrame(void);
C65STATISTICS *C65GetStatistics(void);

//      c65_keyboard.c
void KEYType(const char *text);
bool KEYIsTyping(void);
void KEYSetJoystick(int port,uint8_t bits);                                         // 0 port 1, 1 port 2. Clear is pressed
void KEYHoldJoystick(int port,uint8_t bits);                                        // As well as those. Set is pressed
void KEYSetMouse(int port,int x,int y,bool left,bool right);                        // After those. -1 for none
