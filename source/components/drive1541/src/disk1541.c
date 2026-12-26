// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disk1541.c
//      Purpose :   The disk in the 1541 : D64 and G64 images, as tracks of what is on the surface.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The image is held in memory. A D64 has only the sectors' data, so a track is made of it as the 1541
//      would have written it, and read back when the drive has written to it. A G64 has the tracks themselves.
//
//      On the disk 4 bits are 5 (group code recording), so that there are never too many 0s together. A
//      sector is : sync (40 1s), its header (8 bytes, 10 as GCR), a gap, sync, its data (260 bytes, 325 as
//      GCR), and a gap.
//

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "common_module.h"
#include "storage_module.h"
#include "disk1541.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define MOST            (1024 * 1024)                                               // A file larger than this isn't one
#define DATA_GCR        (325)
#define G64_OFFSETS     (12)                                                        // Where it says where each track is

static uint8_t *image = NULL;
static int imageSize = 0,tracks = 0;
static bool isG64 = false;
static volatile bool isChanged = false;
static char fileName[FS_MAXFILENAMESIZE+1];

static const uint8_t toGCR[16] = { 0x0A,0x0B,0x12,0x13,0x0E,0x0F,0x16,0x17,0x09,0x19,0x1A,0x1B,0x0D,0x1D,0x1E,0x15 };
static const uint8_t fromGCR[32] = {
    255,255,255,255,255,255,255,255,255,8,0,1,255,12,4,5,255,255,2,3,255,15,6,7,255,9,10,11,255,13,14,255 };

static int _Sectors(int track) { return (track <= 17) ? 21 : (track <= 24) ? 19 : (track <= 30) ? 18 : 17; }
static int _Size(int track) { return (track <= 17) ? 7692 : (track <= 24) ? 7142 : (track <= 30) ? 6666 : 6250; }

static uint8_t *_Sector(int track,int sector) {
    int n = sector;
    for (int t = 1;t < track;t++) n += _Sectors(t);
    return image + n * 256;
}

bool DSKInitialise(void) { return true; }
void DSKClose(void) { DSKSave();free(image);image = NULL; }
bool DSKIsIn(void) { return image != NULL; }
bool DSKReadSector(int track,int sector,uint8_t *data) {
    if (image == NULL || isG64 || track < 1 || track > tracks || sector >= _Sectors(track)) return false;
    const uint8_t *from = _Sector(track,sector);
    if (from + 256 > image + imageSize) return false;
    memcpy(data,from,256);
    return true;
}
bool DSKIsChanged(void) { return isChanged; }

/**
 * @brief      Put a disk in, after saving the one that is there.
 *
 * @param[in]  path  A D64 or G64, or NULL for none
 */
bool DSKInsert(const char *path) {
    DSKSave();
    free(image);image = NULL;
    if (path == NULL) return true;
    const int32_t h = FSOpenMode((char *)path,FSMODE_READ);
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    uint8_t *data = NULL;
    if (size >= 174848 && size <= MOST) {
        #ifdef RUNTIME
        data = malloc(size);
        #else
        data = heap_caps_malloc(size,MALLOC_CAP_SPIRAM);
        #endif
    }
    const bool ok = data != NULL && FSRead(h,data,size) == size;
    FSClose(h);
    if (!ok) { free(data);return false; }
    isG64 = memcmp(data,"GCR-1541",8) == 0;
    tracks = isG64 ? 42 : (size >= 205312) ? 42 : (size >= 196608) ? 40 : 35;
    if (!isG64 && strlen(path) > 4 && strcasecmp(path + strlen(path) - 4,".d64") != 0) { free(data);return false; }
    imageSize = size;image = data;
    snprintf(fileName,sizeof(fileName),"%s",path);
    return true;
}

void DSKSave(void) {
    if (image == NULL || !isChanged) return;
    isChanged = false;
    const int32_t h = FSOpenMode(fileName,FSMODE_WRITE);
    const bool ok = h >= 0 && FSWrite(h,image,imageSize) == imageSize;
    if (h >= 0) FSClose(h);
    LOG("1541 : %s %s",fileName,ok ? "saved" : "can't be saved");
}

// *******************************************************************************************
//
//                                      Making a track
//
// *******************************************************************************************

/**
 * @brief      4 bytes as 5.
 */
static uint8_t *_Encode(uint8_t *to,const uint8_t *from,int count) {
    for (;count > 0;count -= 4,from += 4) {
        uint64_t bits = 0;
        for (int i = 0;i < 4;i++) bits = (bits << 10) | (toGCR[from[i] >> 4] << 5) | toGCR[from[i] & 15];
        for (int i = 32;i >= 0;i -= 8) *to++ = bits >> i;
    }
    return to;
}

static int32_t _G64Offset(int halfTrack) {
    if (halfTrack >= image[9]) return 0;
    const uint8_t *p = image + G64_OFFSETS + halfTrack * 4;
    const int32_t offset = p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24);
    return (offset <= 0 || offset + 2 > imageSize) ? 0 : offset;
}

/**
 * @brief      What is on a track.
 *
 * @param[in]  halfTrack  0 is track 1, 1 is halfway to track 2
 * @param      track      DSK_TRACK_SIZE bytes
 *
 * @return     How many bytes it is, or 0 if there is nothing there.
 */
int DSKReadTrack(int halfTrack,uint8_t *track) {
    if (image == NULL) return 0;
    if (isG64) {
        const int32_t offset = _G64Offset(halfTrack);
        if (offset == 0) return 0;
        const int size = image[offset] | (image[offset + 1] << 8);
        if (size == 0 || size > DSK_TRACK_SIZE || offset + 2 + size > imageSize) return 0;
        memcpy(track,image + offset + 2,size);
        return size;
    }
    const int t = halfTrack / 2 + 1;
    if ((halfTrack & 1) || t > tracks) return 0;
    const int size = _Size(t),sectors = _Sectors(t),gap = (size - sectors * 354) / sectors;
    const uint8_t *id = _Sector(18,0) + 0xA2;
    uint8_t *to = track;
    for (int s = 0;s < sectors;s++) {
        const uint8_t *data = _Sector(t,s);
        const uint8_t header[8] = { 0x08,s ^ t ^ id[1] ^ id[0],s,t,id[1],id[0],0x0F,0x0F };
        uint8_t block[260] = { 0x07 },sum = 0;
        memcpy(block + 1,data,256);
        for (int i = 0;i < 256;i++) sum ^= data[i];
        block[257] = sum;
        memset(to,0xFF,5);to = _Encode(to + 5,header,8);
        memset(to,0x55,9);to += 9;
        memset(to,0xFF,5);to = _Encode(to + 5,block,260);
        memset(to,0x55,gap);to += gap;
    }
    memset(to,0x55,track + size - to);
    return size;
}

// *******************************************************************************************
//
//                                      Reading it back
//
// *******************************************************************************************

typedef struct { const uint8_t *data;int bits; } SURFACE;

static inline int _Bit(const SURFACE *s,int at) { at %= s->bits;return (s->data[at >> 3] >> (7 - (at & 7))) & 1; }

/**
 * @return     Where the first 0 after a sync is, from a place, or -1 if there isn't one before the end.
 */
static int _AfterSync(const SURFACE *s,int at,int end) {
    for (int ones = 0;at < end;at++) {
        if (_Bit(s,at)) ones++; else { if (ones >= 10) return at;ones = 0; }
    }
    return -1;
}

static bool _Decode(const SURFACE *s,int at,uint8_t *to,int count) {
    for (int i = 0;i < count * 2;i++) {
        int five = 0;
        for (int b = 0;b < 5;b++) five = (five << 1) | _Bit(s,at++);
        const uint8_t four = fromGCR[five];
        if (four > 15) return false;
        if (i & 1) to[i >> 1] |= four; else to[i >> 1] = four << 4;
    }
    return true;
}

/**
 * @brief      The drive has written on a track.
 */
void DSKWriteTrack(int halfTrack,const uint8_t *track,int size) {
    if (image == NULL || size == 0) return;
    if (isG64) {
        const int32_t offset = _G64Offset(halfTrack);
        if (offset != 0) { memcpy(image + offset + 2,track,size);isChanged = true; }
        return;
    }
    const int t = halfTrack / 2 + 1;
    if ((halfTrack & 1) || t > tracks) return;
    const SURFACE s = { track,size * 8 };
    uint8_t block[258];
    for (int at = 0;(at = _AfterSync(&s,at,s.bits + 100)) >= 0;) {
        if (!_Decode(&s,at,block,6) || block[0] != 0x08 || block[2] >= _Sectors(t)) continue;
        const int sector = block[2],data = _AfterSync(&s,at,at + 2000);
        if (data < 0) break;
        if (!_Decode(&s,data,block,258) || block[0] != 0x07) continue;
        uint8_t *to = _Sector(t,sector);
        if (memcmp(to,block + 1,256) != 0) { memcpy(to,block + 1,256);isChanged = true; }
        at = data;
    }
}
