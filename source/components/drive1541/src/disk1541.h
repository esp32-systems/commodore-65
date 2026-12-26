// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disk1541.h
//      Purpose :   The disk in the 1541, as the head sees it.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define DSK_TRACK_SIZE  (8192)                                                      // The most a track can be
#define DSK_HALF_TRACKS (84)

bool DSKInitialise(void);
void DSKClose(void);
bool DSKInsert(const char *path);
bool DSKIsIn(void);
int DSKReadTrack(int halfTrack,uint8_t *track);                                     // Its size in bytes (0 is track 1)
void DSKWriteTrack(int halfTrack,const uint8_t *track,int size);
bool DSKIsChanged(void);
bool DSKReadSector(int track,int sector,uint8_t *data);                              // As it is in a D64 : false for a G64
void DSKSave(void);                                                                 // Write the file, if it is changed
