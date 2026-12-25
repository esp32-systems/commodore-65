// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sid_module.h
//      Purpose :   SIDs : any number of 6581s and 8580s.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define SID_CLOCK       (985248)                                                    // Cycles a second (PAL's), until SIDSetClock()
#define SID_CHIPS       (4)                                                         // The most there can be
#define SID_USUAL       (0xD400)                                                    // Where the first is

typedef struct {
    uint16_t address;                                                               // 0 if there isn't one
    bool is8580;
    uint8_t left,right;                                                             // How loud it is on each side, 0 to 255
} SIDCHIP;

//
//      Core 0 : the times are in cycles of the 1MHz clock.
//
bool SIDInitialise(int sampleRate);                                                 // One 6581, at $D400. false if there is no memory
void SIDSetClock(int clock);
void SIDSetChip(int n,const SIDCHIP *chip);
void SIDGetChip(int n,SIDCHIP *chip);
void SIDReset(int64_t now);
void SIDWriteAt(uint16_t address,uint8_t data,int64_t now);
int SIDReadAt(uint16_t address,int64_t now);                                        // -1 if there isn't one there
void SIDAdvance(int64_t now);                                                       // The machine has got to here. Once a frame
//
//      Core 1 : the sound task calls it, for more samples.
//
void SIDFill(int16_t *stereo,int frames);
//
//      For tests : samples made now, from the writes up to a time.
//
void SIDMake(int64_t until,int16_t *stereo,int frames);
