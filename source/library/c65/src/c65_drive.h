// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_drive.h
//      Purpose :   The drives' disk images (c65_image.c), used by c65_drive.c.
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
bool IMGDirectoryStart(IMAGE *img,IMGDIRPOS *pos);
bool IMGDirectoryNext(IMAGE *img,IMGDIRPOS *pos,uint8_t *entry);
bool IMGDirectoryUpdate(IMAGE *img,IMGDIRPOS *pos,const uint8_t *entry);
bool IMGDirectoryFree(IMAGE *img,IMGDIRPOS *pos);
