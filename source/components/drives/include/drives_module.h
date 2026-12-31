// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drives_module.h
//      Purpose :   The drives' disk images (image.c), and what is on the serial bus (drive.c).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define IMG_PATH_SIZE   (160)

#define IMG_D64         (1)
#define IMG_D71         (2)
#define IMG_D81         (3)
#define IMG_G64         (4)                                                         // Only for the 1541

typedef struct {
    char path[IMG_PATH_SIZE];                                                       // The file (absolute)
    int type;                                                                       // IMG_xxx
    int tracks;
    int dirTrack;                                                                   // 18, or 40
} IMAGE;

typedef struct {                                                                    // A place in the directory
    int track,sector,index;                                                         // (index 0-7 in the sector)
    int count;                                                                      // Sectors read : stops a loop
} IMGDIRPOS;

bool IMGOpen(IMAGE *img,const char *path);
void IMGRelease(void);
int IMGSectors(IMAGE *img,int track);
bool IMGRead(IMAGE *img,int track,int sector,uint8_t *data);
bool IMGWrite(IMAGE *img,int track,int sector,const uint8_t *data);
bool IMGHeader(IMAGE *img,uint8_t *name,uint8_t *id);
int IMGBlocksFree(IMAGE *img);
bool IMGAllocate(IMAGE *img,bool directory,int *track,int *sector);
bool IMGFreeSector(IMAGE *img,int track,int sector);
void IMGFreeChain(IMAGE *img,int track,int sector);
bool IMGFormat(IMAGE *img,const uint8_t *name,int length,const uint8_t *id);
bool IMGDirectoryStart(IMAGE *img,IMGDIRPOS *pos);
bool IMGDirectoryNext(IMAGE *img,IMGDIRPOS *pos,uint8_t *entry);
bool IMGDirectoryUpdate(IMAGE *img,IMGDIRPOS *pos,const uint8_t *entry);
bool IMGDirectoryFree(IMAGE *img,IMGDIRPOS *pos);

#define DRV_UNITS       (4)                                                         // 8 to 11
#define DRV_EMPTY       "-"                                                         // Where a drive is with no disk in it

uint8_t DRVTrap(int function,uint8_t a,uint8_t *st);                                // One of the KERNAL's routines, 0 to 7 : A, and ST's new bits
void DRVReset(void);
bool DRVInsert(int drive,const char *path);                                         // An image, or a directory (NULL : the top), or DRV_EMPTY
bool DRVIsEmpty(int drive);
bool DRVIs1541Disk(int drive);                                                      // A D64 or G64
const char *DRVWhere(int drive);                                                    // An image, or a directory (ending in /), or DRV_EMPTY
