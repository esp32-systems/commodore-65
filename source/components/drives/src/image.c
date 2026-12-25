// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      image.c
//      Purpose :   Commodore disk images (D64, D71, D81) as file systems : their sectors,
//                  directories and block maps, for the drives (c65_drive.c).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A disk image is a file of 256 byte sectors, track by track :
//
//          D64     35 (or 40) tracks : 21 sectors on tracks 1-17, 19 on 18-24, 18 on
//                  25-30, 17 after. Directory on track 18 : header and block map 18/0.
//          D71     Two D64 sides : tracks 36-70 are the second, as 1-35. The second
//                  side's block counts are in 18/0 too, its bitmaps in 53/0.
//          D81     80 tracks of 40 sectors. Directory on track 40 : header 40/0, block
//                  map 40/1 (tracks 1-40) and 40/2 (41-80).
//
//      A file is a chain of sectors : each starts with the track and sector of the next,
//      or 0 and the index of its last byte. A directory entry is 32 bytes, 8 a sector.
//
//      Sectors are read through a small cache, and written straight to the file. The
//      image file is kept open until IMGRelease() (the end of a bus transaction), so a
//      LOAD opens it once.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <strings.h>
#include "storage_module.h"
#include "drives_module.h"

#define CACHE_SIZE      (4)

typedef struct {
    IMAGE *image;
    int track,sector;
    uint32_t age;
    uint8_t data[256];
} CACHEENTRY;

static CACHEENTRY cache[CACHE_SIZE];
static uint32_t cacheClock;
static int32_t handle = -1;                                                         // The image file open now,
static char handlePath[IMG_PATH_SIZE];                                              // and its name.

// *******************************************************************************************
//
//                                  Geometry and the file
//
// *******************************************************************************************

/**
 * @brief      Sectors on a track.
 */
int IMGSectors(IMAGE *img,int track) {
    if (track < 1 || track > img->tracks) return 0;
    if (img->type == IMG_D81) return 40;
    if (img->type == IMG_D71 && track > 35) track -= 35;
    if (track <= 17) return 21;
    if (track <= 24) return 19;
    if (track <= 30) return 18;
    return 17;
}

//
//      Where a sector is in the file, or -1.
//
static int32_t _Offset(IMAGE *img,int track,int sector) {
    if (sector < 0 || sector >= IMGSectors(img,track)) return -1;
    if (img->type == IMG_D81) return ((track - 1) * 40 + sector) * 256;
    int32_t base = 0;
    if (img->type == IMG_D71 && track > 35) { base = 683 * 256;track -= 35; }
    int32_t blocks = 0;
    for (int t = 1;t < track;t++) blocks += IMGSectors(img,t);
    return base + (blocks + sector) * 256;
}

static bool _OpenFile(IMAGE *img) {
    if (handle >= 0 && strcmp(handlePath,img->path) == 0) return true;
    IMGRelease();
    handle = FSOpen(img->path);
    if (handle < 0) return false;
    strcpy(handlePath,img->path);
    return true;
}

/**
 * @brief      The end of a bus transaction : close the file, forget the cache (the image
 *             could be changed by something else before the next).
 */
void IMGRelease(void) {
    if (handle >= 0) FSClose(handle);
    handle = -1;handlePath[0] = '\0';
    for (int i = 0;i < CACHE_SIZE;i++) cache[i].image = NULL;
}

/**
 * @brief      Look at a file : is it a disk image, and which ?
 *
 * @param      img   Filled in
 * @param[in]  path  The file (absolute)
 *
 * @return     true if it is one.
 */
bool IMGOpen(IMAGE *img,const char *path) {
    int n = strlen(path);
    if (n < 4 || n >= IMG_PATH_SIZE) return false;
    const char *ext = path + n - 4;
    if (strcasecmp(ext,".d64") == 0) img->type = IMG_D64;
    else if (strcasecmp(ext,".d71") == 0) img->type = IMG_D71;
    else if (strcasecmp(ext,".d81") == 0) img->type = IMG_D81;
    else if (strcasecmp(ext,".g64") == 0) img->type = IMG_G64;
    else return false;
    strcpy(img->path,path);
    IMGRelease();
    if (!_OpenFile(img)) return false;
    int32_t size = 0;
    FSSeek(handle,0);
    uint8_t buffer[256];
    int32_t got;
    while ((got = FSRead(handle,buffer,sizeof(buffer))) > 0) size += got;           // (No size call : read it.)
    IMGRelease();
    switch (img->type) {
        case IMG_G64:
            img->tracks = 0;img->dirTrack = 18;                                     // (No sectors : it seems empty here.)
            break;
        case IMG_D64:
            if (size == 174848 || size == 175531) img->tracks = 35;
            else if (size == 196608 || size == 197376) img->tracks = 40;
            else return false;
            img->dirTrack = 18;
            break;
        case IMG_D71:
            if (size != 349696 && size != 351062) return false;
            img->tracks = 70;img->dirTrack = 18;
            break;
        default:
            if (size != 819200 && size != 822400) return false;
            img->tracks = 80;img->dirTrack = 40;
            break;
    }
    return true;
}

/**
 * @brief      Read a sector.
 */
bool IMGRead(IMAGE *img,int track,int sector,uint8_t *data) {
    CACHEENTRY *oldest = &cache[0];
    for (int i = 0;i < CACHE_SIZE;i++) {
        CACHEENTRY *c = &cache[i];
        if (c->image == img && c->track == track && c->sector == sector) {
            memcpy(data,c->data,256);c->age = ++cacheClock;
            return true;
        }
        if (c->image == NULL || c->age < oldest->age) oldest = c;
    }
    int32_t offset = _Offset(img,track,sector);
    if (offset < 0 || !_OpenFile(img)) return false;
    if (FSSeek(handle,offset) < 0 || FSRead(handle,data,256) != 256) return false;
    oldest->image = img;oldest->track = track;oldest->sector = sector;oldest->age = ++cacheClock;
    memcpy(oldest->data,data,256);
    return true;
}

/**
 * @brief      Write a sector.
 */
bool IMGWrite(IMAGE *img,int track,int sector,const uint8_t *data) {
    int32_t offset = _Offset(img,track,sector);
    if (offset < 0 || !_OpenFile(img)) return false;
    if (FSSeek(handle,offset) < 0 || FSWrite(handle,(void *)data,256) != 256) return false;
    for (int i = 0;i < CACHE_SIZE;i++) {
        if (cache[i].image == img && cache[i].track == track && cache[i].sector == sector) memcpy(cache[i].data,data,256);
    }
    return true;
}

// *******************************************************************************************
//
//                                      The header
//
// *******************************************************************************************

static void _HeaderPlace(IMAGE *img,int *track,int *sector,int *name,int *id) {
    *track = img->dirTrack;*sector = 0;
    if (img->type == IMG_D81) { *name = 0x04;*id = 0x16; }
    else { *name = 0x90;*id = 0xA2; }
}

/**
 * @brief      The disk's name (16 bytes, $A0 padded) and its id and DOS type (5 bytes :
 *             "ID 2A").
 */
bool IMGHeader(IMAGE *img,uint8_t *name,uint8_t *id) {
    int t,s,n,i;
    uint8_t data[256];
    _HeaderPlace(img,&t,&s,&n,&i);
    if (!IMGRead(img,t,s,data)) return false;
    memcpy(name,data + n,16);
    memcpy(id,data + i,5);
    return true;
}

// *******************************************************************************************
//
//                                      The block map
//
// *******************************************************************************************

//
//      Where a track's free count and bitmap are : the sector holding each, and the
//      offsets. (D71's second side keeps its counts in 18/0, its bitmaps in 53/0.)
//
static bool _BamPlace(IMAGE *img,int track,int *countT,int *countS,int *countOff,int *mapT,int *mapS,int *mapOff) {
    if (track < 1 || track > img->tracks) return false;
    if (img->type == IMG_D81) {
        *countT = *mapT = 40;*countS = *mapS = (track <= 40) ? 1 : 2;
        *countOff = 0x10 + 6 * ((track - 1) % 40);*mapOff = *countOff + 1;
        return true;
    }
    if (track > 35 && img->type == IMG_D64) return false;                           // (40 track D64s : not mapped.)
    if (track <= 35) {
        *countT = *mapT = 18;*countS = *mapS = 0;
        *countOff = 4 + 4 * (track - 1);*mapOff = *countOff + 1;
    } else {
        *countT = 18;*countS = 0;*countOff = 0xDD + track - 36;
        *mapT = 53;*mapS = 0;*mapOff = 3 * (track - 36);
    }
    return true;
}

static bool _IsDirectoryTrack(IMAGE *img,int track) {
    return track == img->dirTrack || (img->type == IMG_D71 && track == 53);
}

/**
 * @brief      Blocks free (the directory tracks not counted).
 */
int IMGBlocksFree(IMAGE *img) {
    int total = 0;
    uint8_t data[256];
    for (int t = 1;t <= img->tracks;t++) {
        int ct,cs,co,mt,ms,mo;
        if (_IsDirectoryTrack(img,t) || !_BamPlace(img,t,&ct,&cs,&co,&mt,&ms,&mo)) continue;
        if (!IMGRead(img,ct,cs,data)) return 0;
        total += data[co];
    }
    return total;
}

//
//      Mark a sector used (allocate) or free.
//
static bool _SetSector(IMAGE *img,int track,int sector,bool used) {
    int ct,cs,co,mt,ms,mo;
    if (!_BamPlace(img,track,&ct,&cs,&co,&mt,&ms,&mo)) return false;
    uint8_t map[256],counts[256];
    if (!IMGRead(img,mt,ms,map)) return false;
    uint8_t bit = 1 << (sector & 7);
    bool isFree = (map[mo + (sector >> 3)] & bit) != 0;
    if (isFree != used) return true;                                                // Already so.
    if (used) map[mo + (sector >> 3)] &= ~bit; else map[mo + (sector >> 3)] |= bit;
    if (!IMGWrite(img,mt,ms,map)) return false;
    if (!IMGRead(img,ct,cs,counts)) return false;
    counts[co] += used ? -1 : 1;
    return IMGWrite(img,ct,cs,counts);
}

bool IMGFreeSector(IMAGE *img,int track,int sector) {
    return _SetSector(img,track,sector,false);
}

//
//      A free sector on a track, or -1.
//
static int _FreeOnTrack(IMAGE *img,int track) {
    int ct,cs,co,mt,ms,mo;
    uint8_t data[256];
    if (!_BamPlace(img,track,&ct,&cs,&co,&mt,&ms,&mo) || !IMGRead(img,mt,ms,data)) return -1;
    for (int s = 0;s < IMGSectors(img,track);s++) {
        if (data[mo + (s >> 3)] & (1 << (s & 7))) return s;
    }
    return -1;
}

/**
 * @brief      Allocate a sector for a file : the nearest track to the directory with one
 *             free, as the DOS does (or, for the directory, on its own track).
 *
 * @return     false if the disk is full.
 */
bool IMGAllocate(IMAGE *img,bool directory,int *track,int *sector) {
    if (directory) {
        int s = _FreeOnTrack(img,img->dirTrack);
        if (s < 0) return false;
        *track = img->dirTrack;*sector = s;
        return _SetSector(img,*track,*sector,true);
    }
    for (int distance = 1;distance < img->tracks;distance++) {
        for (int side = -1;side <= 1;side += 2) {
            int t = img->dirTrack + side * distance;
            if (t < 1 || t > img->tracks || _IsDirectoryTrack(img,t)) continue;
            int s = _FreeOnTrack(img,t);
            if (s >= 0) {
                *track = t;*sector = s;
                return _SetSector(img,t,s,true);
            }
        }
    }
    return false;
}

// *******************************************************************************************
//
//                                      The directory
//
// *******************************************************************************************

/**
 * @brief      Start reading the directory.
 */
bool IMGDirectoryStart(IMAGE *img,IMGDIRPOS *pos) {
    uint8_t data[256];
    if (!IMGRead(img,img->dirTrack,0,data)) return false;
    pos->track = data[0];pos->sector = data[1];
    if (img->type != IMG_D81) { pos->track = img->dirTrack;pos->sector = 1; }       // (Always, whatever the header says.)
    pos->index = -1;pos->count = 0;
    return pos->track != 0;
}

/**
 * @brief      The next directory slot, used or not.
 *
 * @param      entry  Its 32 bytes (0-1 are the link, in the first of a sector)
 *
 * @return     false at the end.
 */
bool IMGDirectoryNext(IMAGE *img,IMGDIRPOS *pos,uint8_t *entry) {
    uint8_t data[256];
    if (pos->track == 0) return false;
    if (++pos->index == 8) {                                                        // On to the next sector
        if (!IMGRead(img,pos->track,pos->sector,data)) return false;
        if (data[0] == 0 || ++pos->count > 100) { pos->track = 0;return false; }    // (A loop : stop.)
        pos->track = data[0];pos->sector = data[1];pos->index = 0;
    }
    if (!IMGRead(img,pos->track,pos->sector,data)) return false;
    memcpy(entry,data + pos->index * 32,32);
    return true;
}

/**
 * @brief      Change a directory slot (the one IMGDirectoryNext() gave last).
 */
bool IMGDirectoryUpdate(IMAGE *img,IMGDIRPOS *pos,const uint8_t *entry) {
    uint8_t data[256];
    if (pos->track == 0 || !IMGRead(img,pos->track,pos->sector,data)) return false;
    memcpy(data + pos->index * 32 + 2,entry + 2,30);                                // (Not the link.)
    return IMGWrite(img,pos->track,pos->sector,data);
}

/**
 * @brief      A free directory slot, adding a sector to the directory if they are all
 *             used. pos is left on it.
 */
bool IMGDirectoryFree(IMAGE *img,IMGDIRPOS *pos) {
    uint8_t entry[32],data[256];
    int lastT = 0,lastS = 0;
    if (!IMGDirectoryStart(img,pos)) return false;
    while (IMGDirectoryNext(img,pos,entry)) {
        if (entry[2] == 0) return true;
        lastT = pos->track;lastS = pos->sector;
    }
    int t,s;
    if (lastT == 0 || !IMGAllocate(img,true,&t,&s)) return false;
    if (!IMGRead(img,lastT,lastS,data)) return false;                               // Link the last to it,
    data[0] = t;data[1] = s;
    if (!IMGWrite(img,lastT,lastS,data)) return false;
    memset(data,0,256);data[1] = 0xFF;                                              // which is empty.
    if (!IMGWrite(img,t,s,data)) return false;
    pos->track = t;pos->sector = s;pos->index = 0;
    return true;
}

/**
 * @brief      Free a file's sectors.
 */
void IMGFreeChain(IMAGE *img,int track,int sector) {
    uint8_t data[256];
    for (int n = 0;track != 0 && n < 4000;n++) {
        if (!IMGRead(img,track,sector,data)) return;
        IMGFreeSector(img,track,sector);
        track = data[0];sector = data[1];
    }
}

// *******************************************************************************************
//
//                                      A new disk
//
// *******************************************************************************************

/**
 * @brief      Make the disk empty.
 *
 * @param[in]  name    What to call it (PETSCII)
 * @param[in]  length  Its length
 * @param[in]  id      Two characters, or NULL to keep the one it has and leave the old files' sectors as they are
 */
bool IMGFormat(IMAGE *img,const uint8_t *name,int length,const uint8_t *id) {
    uint8_t data[256],oldName[16],use[5];
    const bool is81 = img->type == IMG_D81;
    const int home = img->dirTrack,first = is81 ? 3 : 1;                            // Where the directory starts
    if (!IMGHeader(img,oldName,use)) return false;
    if (id != NULL) { use[0] = id[0];use[1] = id[1]; }
    memset(data,0,256);
    if (id != NULL) {
        for (int t = 1;t <= img->tracks;t++) for (int s = 0;s < IMGSectors(img,t);s++) if (!IMGWrite(img,t,s,data)) return false;
    }
    data[0] = home;data[1] = first;data[2] = is81 ? 'D' : 'A';                      // The header, with the block map if it is there
    const int at = is81 ? 4 : 0x90;
    memset(data + at,0xA0,is81 ? 25 : 27);
    memcpy(data + at,name,(length > 16) ? 16 : length);
    data[at + 18] = use[0];data[at + 19] = use[1];
    data[at + 21] = is81 ? '3' : '2';data[at + 22] = is81 ? 'D' : 'A';
    if (img->type == IMG_D71) data[3] = 0x80;
    if (!IMGWrite(img,home,0,data)) return false;
    if (is81) for (int s = 1;s <= 2;s++) {
        memset(data,0,256);
        data[0] = (s == 1) ? 40 : 0;data[1] = (s == 1) ? 2 : 0xFF;
        data[2] = 'D';data[3] = 0xBB;data[4] = use[0];data[5] = use[1];data[6] = 0xC0;
        if (!IMGWrite(img,40,s,data)) return false;
    }
    if (img->type == IMG_D71) { memset(data,0,256);if (!IMGWrite(img,53,0,data)) return false; }
    memset(data,0,256);data[1] = 0xFF;
    if (!IMGWrite(img,home,first,data)) return false;
    for (int t = 1;t <= img->tracks;t++) {                                          // Everything is free,
        int ct,cs,co,mt,ms,mo;
        if (!_BamPlace(img,t,&ct,&cs,&co,&mt,&ms,&mo) || (img->type == IMG_D71 && t == 53)) continue;
        for (int s = 0;s < IMGSectors(img,t);s++) if (!_SetSector(img,t,s,false)) return false;
    }
    for (int s = 0;s <= first;s++) if (!_SetSector(img,home,s,true)) return false;  // but those.
    return true;
}
