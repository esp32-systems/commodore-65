// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drive1541_module.h
//      Purpose :   A 1541, with its own 6502, for C64 mode.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define D41_ROM_SIZE    (0x4000)

#define D41_ATN         (1)                                                         // The serial bus's lines : set is pulled low
#define D41_CLOCK       (2)
#define D41_DATA        (4)

//
//      now is in cycles of the computer's clock. All but the first three are for the computer to call, on core 0.
//
bool D41Create(const uint8_t *rom,int64_t now);                                     // false if there isn't the memory
void D41Destroy(void);
bool D41Exists(void);
void D41SetClock(int clock);                                                        // The computer's, before there is one
void D41Reset(int64_t now);
bool D41Insert(const char *path);                                                   // A D64 or G64, or NULL to take it out
void D41SetBus(uint8_t lines,int64_t now);                                          // What the computer pulls low
uint8_t D41GetBus(int64_t now);                                                     // What is low : waits for the drive to get there
void D41Advance(int64_t now);                                                       // It can run up to now. Call it at each line
bool D41IsBusy(void);                                                               // It is being used
bool D41FileStart(int *track,int *sector);                                          // Where the last file it opened is, if that can be read
bool D41ReadSector(int track,int sector,uint8_t *data);                             // From the image, in no time. D64s only
void D41Update(void);                                                               // Once a frame : saves the disk, if it was written
uint32_t D41Position(void);                                                         // For looking at : half track, and flags
