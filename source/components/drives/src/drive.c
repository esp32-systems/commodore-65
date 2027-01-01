// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drive.c
//      Purpose :   The drives : units 8-11, each in a directory on the storage or in a disk
//                  image (D64, D71, D81), as an SD2IEC does. They replace the C65's own
//                  drive and serial bus, in C65 and C64 modes.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The KERNAL's eight serial bus routines (TALK, LISTEN, TKSA, SECOND, ACPTR, CIOUT, UNTLK, UNLSN) are
//      patched, in the copies of the C65's and the C64's that are used (c65_patches.c). The machine then calls
//      DRVTrap(), which does what the routine would with the bus's devices, here. So everything that uses the
//      KERNAL (LOAD, SAVE, OPEN, BASIC's disk commands) reaches these drives, and the C65's DOS and floppy
//      controller are never used. Programs with their own drive code don't work, as there is no drive to run
//      it : C64 mode can have a real 1541 instead (drive1541).
//
//      A unit is in a directory : its files are PRG, unless named .seq or .usr (shown
//      without the extension, as .prg is), its directories and disk images are shown as
//      DIR, and CD goes into either. In an image, it is a CBM DOS disk (image.c).
//
//      Channels 0 (LOAD) and 1 (SAVE) and 2-14 are files ; 15 is the command channel :
//      written, a command (CD MD RD S R I V UI) ; read, the status ("00, OK,00,00").
//
//      Names are PETSCII. On the storage, unshifted letters are lower case and shifted
//      ones upper case (as SD2IEC), and matching ignores case.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include "common_module.h"
#include "storage_module.h"
#include "drives_module.h"
#include "relative.h"

#define FIRST_UNIT      (8)
#define CHANNELS        (16)
#define NAME_SIZE       (64)                                                        // A file name or command, as sent
#define PATH_SIZE       (IMG_PATH_SIZE)
#define MAX_LISTED      (512)                                                       // Entries in a directory listing

#define ST_TIMEOUT      (0x02)                                                      // Status bits ($90)
#define ST_EOI          (0x40)
#define ST_NODEVICE     (0x80)

#define TYPE_DEL        (0)                                                         // File types, as in a directory
#define TYPE_SEQ        (1)
#define TYPE_PRG        (2)
#define TYPE_USR        (3)
#define TYPE_REL        (4)
#define TYPE_DIR        (6)

enum { CH_CLOSED,CH_BUFFER,CH_HOSTREAD,CH_HOSTWRITE,CH_IMGREAD,CH_IMGWRITE,CH_DIRECT,CH_RELATIVE };

typedef struct {
    int mode;                                                                       // CH_xxx
    uint8_t *data;int len,pos;                                                      // What is being read : all of it (a
    bool last;                                                                      // listing), or a block (and if it is
    bool ended;                                                                     // the file's last) ; all read.
    int32_t handle;uint32_t remaining;                                              // A file on the storage
    int track,sector;                                                               // Image : the next sector to read, or
    int firstTrack,firstSector,blocks;                                              // the one being written ; and its
    IMGDIRPOS entryPos;uint8_t entry[32];                                           // directory entry, when writing.
    uint8_t block[256];
    RELFILE *relative;                                                              // Both read and written
} CHANNEL;

typedef struct {
    char dir[PATH_SIZE];                                                            // The directory, "/" or "/a/b"
    bool inImage;IMAGE image;                                                       // In a disk image, in that directory
    bool empty;                                                                     // There is no disk in it.
    CHANNEL channels[CHANNELS];
    uint8_t name[NAME_SIZE];int nameLength;int naming;                              // OPEN's name, for channel (or -1)
    uint8_t command[NAME_SIZE];int commandLength;                                   // Written to channel 15
    char status[48];int statusPos;
} UNIT;

typedef struct {                                                                    // A directory entry, either kind
    uint8_t name[NAME_SIZE];int nameLength;                                         // PETSCII
    int type;bool closed,locked;
    int blocks;
    char host[FS_MAXFILENAMESIZE+1];                                                // On the storage : its name there,
    bool isImage;                                                                   // and if it is a disk image.
    uint32_t size;
    IMGDIRPOS pos;uint8_t entry[32];                                                // In an image : where, and the entry
} FILEINFO;

#ifdef RUNTIME
#define EXT_RAM_BSS_ATTR
#endif
static EXT_RAM_BSS_ATTR UNIT units[DRV_UNITS];                                      // 24K : in PSRAM, as it is seldom used
static int listener = -1,talker = -1;                                               // Units on the bus, or -1
static int listenChannel,listenCode,talkChannel;

// *******************************************************************************************
//
//                                      Names and status
//
// *******************************************************************************************

static uint8_t _Fold(uint8_t c) {                                                   // PETSCII, letters one case
    if (c >= 0xC1 && c <= 0xDA) return c - 0x80;
    if (c >= 0x61 && c <= 0x7A) return c - 0x20;
    return c;
}

//
//      PETSCII to a name on the storage, and back.
//
static void _ToHost(const uint8_t *name,int length,char *out,int size) {
    int n = 0;
    for (int i = 0;i < length && n < size - 1;i++) {
        uint8_t c = name[i];
        if (c >= 0x41 && c <= 0x5A) c += 0x20;                                      // Unshifted : lower case
        else if (c >= 0xC1 && c <= 0xDA) c -= 0x80;                                 // Shifted : upper case
        else if (c >= 0x61 && c <= 0x7A) c -= 0x20;
        if (c < 0x20 || c > 0x7E || strchr("\\/:*?\"<>|",c) != NULL) c = '_';
        out[n++] = c;
    }
    out[n] = '\0';
}

static int _ToPetscii(const char *name,uint8_t *out,int size) {
    int n = 0;
    for (;*name != '\0' && n < size;name++) {
        uint8_t c = *name;
        if (c >= 'a' && c <= 'z') c -= 0x20;
        else if (c >= 'A' && c <= 'Z') c += 0x80;
        else if (c < 0x20 || c > 0x7E) c = '?';
        out[n++] = c;
    }
    return n;
}

//
//      Does a name match a pattern (* the rest, ? any one) ? A name longer than 16 is
//      matched by its first 16, as that is all a listing shows. A disk fills a name up with $A0, so a
//      pattern can too (Solitaire 128 does).
//
static bool _Match(const uint8_t *pattern,int pLength,const uint8_t *name,int nLength) {
    if (nLength > 16 && pLength == 16) nLength = 16;
    int i;
    for (i = 0;i < pLength;i++) {
        if (pattern[i] == '*') return true;
        if (i >= nLength && i < 16 && pattern[i] == 0xA0) continue;
        if (i >= nLength) return false;
        if (pattern[i] != '?' && _Fold(pattern[i]) != _Fold(name[i])) return false;
    }
    return i >= nLength;
}

static bool _HasWildcard(const uint8_t *name,int length) {
    for (int i = 0;i < length;i++) if (name[i] == '*' || name[i] == '?') return true;
    return false;
}

static void _Status(UNIT *u,int code,const char *text,int track,int sector) {
    snprintf(u->status,sizeof(u->status),"%02d,%s,%02d,%02d\r",code,text,track,sector);
    u->statusPos = 0;
}

static void _OK(UNIT *u) {
    _Status(u,0," OK",0,0);
}

//
//      A directory and a name, as a path (cut short, so not found, if too long).
//
static void _Join(char *out,const char *dir,const char *name) {
    size_t d = strlen(dir),n = strlen(name);
    bool root = strcmp(dir,"/") == 0;
    if (d + n + 2 > PATH_SIZE) { strcpy(out,"/?");return; }
    memcpy(out,dir,d);
    if (!root) out[d++] = '/';
    memcpy(out + d,name,n + 1);
}

static bool _IsImageName(const char *name) {
    int n = strlen(name);
    if (n < 4) return false;
    return strcasecmp(name + n - 4,".d64") == 0 || strcasecmp(name + n - 4,".d71") == 0 ||
           strcasecmp(name + n - 4,".d81") == 0 || strcasecmp(name + n - 4,".g64") == 0;
}

// *******************************************************************************************
//
//                                  Finding files
//
// *******************************************************************************************

/**
 * @brief      Set the status for something done to a relative file.
 *
 * @param      u      The unit
 * @param[in]  error  REL_xxx, or 0
 */
static void _RelativeStatus(UNIT *u,int error) {
    static const struct { int code;const char *text; } all[] = {
        { 0," OK" },{ REL_CANTREAD," READ ERROR" },{ REL_CANTWRITE," WRITE PROTECT ON" },{ REL_NOTPRESENT," RECORD NOT PRESENT" },
        { REL_OVERFLOW," OVERFLOW IN RECORD" },{ REL_TOOLARGE," FILE TOO LARGE" },{ REL_FULL," DISK FULL" }
    };
    for (size_t i = 0;i < sizeof(all) / sizeof(all[0]);i++) if (all[i].code == error) _Status(u,error,all[i].text,0,0);
}

//
//      A file on the storage, as a directory entry : .prg .seq .usr shown without it.
//
static void _HostInfo(const FSOBJECTINFO *info,FILEINFO *f) {
    char name[FS_MAXFILENAMESIZE+1];
    strcpy(name,info->name);
    f->type = TYPE_PRG;f->closed = true;f->locked = false;
    f->isImage = !info->isDirectory && _IsImageName(info->name);
    int n = strlen(name);
    if (info->isDirectory || f->isImage) {
        f->type = TYPE_DIR;
    } else if (n > 4 && name[n-4] == '.') {
        const char *ext = name + n - 3;
        if (strcasecmp(ext,"prg") == 0) name[n-4] = '\0';
        else if (strcasecmp(ext,"seq") == 0) { name[n-4] = '\0';f->type = TYPE_SEQ; }
        else if (strcasecmp(ext,"usr") == 0) { name[n-4] = '\0';f->type = TYPE_USR; }
        else if (strcasecmp(ext,"rel") == 0) { name[n-4] = '\0';f->type = TYPE_REL; }
    }
    f->nameLength = _ToPetscii(name,f->name,NAME_SIZE);
    strcpy(f->host,info->name);
    f->size = info->size;
    uint32_t blocks = info->isDirectory ? 0 : (info->size + 253) / 254;
    f->blocks = blocks > 65535 ? 65535 : blocks;
}

static void _ImageInfo(const uint8_t *entry,FILEINFO *f) {
    int n = 0;
    while (n < 16 && entry[5+n] != 0xA0) n++;
    memcpy(f->name,entry + 5,n);f->nameLength = n;
    f->type = entry[2] & 7;f->closed = (entry[2] & 0x80) != 0;f->locked = (entry[2] & 0x40) != 0;
    f->blocks = entry[30] | (entry[31] << 8);
    f->isImage = false;f->host[0] = '\0';
    memcpy(f->entry,entry,32);
}

/**
 * @brief      Find the first entry matching a pattern.
 *
 * @param      u         The unit
 * @param      pattern   The name (PETSCII, wildcards)
 * @param[in]  pLength   Its length
 * @param[in]  files     Only files (not directories or disk images)
 * @param      f         The entry found
 *
 * @return     true if found.
 */
static bool _Find(UNIT *u,const uint8_t *pattern,int pLength,bool files,FILEINFO *f) {
    if (u->inImage) {
        uint8_t entry[32];
        if (!IMGDirectoryStart(&u->image,&f->pos)) return false;
        while (IMGDirectoryNext(&u->image,&f->pos,entry)) {
            if ((entry[2] & 7) == TYPE_DEL && !(entry[2] & 0x80)) continue;         // (Scratched, or never used.)
            _ImageInfo(entry,f);
            if (files && f->type == TYPE_DIR) continue;
            if (_Match(pattern,pLength,f->name,f->nameLength)) return true;
        }
        return false;
    }
    int32_t h = FSOpenDirectory(u->dir);
    if (h < 0) return false;
    FSOBJECTINFO info;
    int32_t e;
    bool found = false;
    while (!found && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.') continue;
        _HostInfo(&info,f);
        if (files && f->type == TYPE_DIR) continue;
        found = _Match(pattern,pLength,f->name,f->nameLength);
    }
    FSCloseDirectory(h);
    return found;
}

// *******************************************************************************************
//
//                                  The directory listing
//
// *******************************************************************************************

typedef struct {
    uint8_t *data;int length,size;
} OUTPUT;

static void _Put(OUTPUT *o,uint8_t b) {
    if (o->data == NULL) return;
    if (o->length == o->size) {
        uint8_t *bigger = realloc(o->data,o->size * 2);
        if (bigger == NULL) { free(o->data);o->data = NULL;return; }
        o->data = bigger;o->size *= 2;
    }
    o->data[o->length++] = b;
}

static void _PutText(OUTPUT *o,const char *s) {
    while (*s != '\0') _Put(o,*s++);
}

static void _LineStart(OUTPUT *o,int number) {
    _Put(o,1);_Put(o,1);                                                            // (Any link : LOAD relinks it.)
    _Put(o,number & 0xFF);_Put(o,number >> 8);
}

static void _ListEntry(OUTPUT *o,FILEINFO *f) {
    static const char *types[8] = { "DEL","SEQ","PRG","USR","REL","CBM","DIR","???" };
    int start = o->length;
    _LineStart(o,f->blocks);
    for (int b = f->blocks;b < 1000;b *= 10) { _Put(o,' ');if (b == 0) b = 1; }     // Line the names up.
    int n = f->nameLength > 16 ? 16 : f->nameLength;
    _Put(o,'"');
    for (int i = 0;i < n;i++) _Put(o,f->name[i]);
    _Put(o,'"');
    for (int i = n;i < 16;i++) _Put(o,' ');
    _Put(o,f->closed ? ' ' : '*');
    _PutText(o,types[f->type & 7]);
    _Put(o,f->locked ? '<' : ' ');
    while (o->data != NULL && o->length - start < 31) _Put(o,' ');                  // A line is 32 bytes, as the DOS
    _Put(o,0);                                                                      // sends them : BASIC 10's DIR
}                                                                                   // relies on it.

typedef struct {                                                                    // A listing line, to be sorted
    uint8_t name[16],nameLength,type;
    uint16_t blocks;
} LISTED;

static int _CompareListed(const void *a,const void *b) {
    const LISTED *la = a,*lb = b;
    if ((la->type == TYPE_DIR) != (lb->type == TYPE_DIR)) return la->type == TYPE_DIR ? -1 : 1;
    for (int i = 0;i < 16;i++) {
        int ca = i < la->nameLength ? _Fold(la->name[i]) : 0,cb = i < lb->nameLength ? _Fold(lb->name[i]) : 0;
        if (ca != cb) return ca - cb;
    }
    return 0;
}

/**
 * @brief      Make the directory listing, as a BASIC program loaded at $0401.
 *
 * @param      u         The unit
 * @param      pattern   Only names matching it (NULL : all)
 * @param[in]  pLength   Its length
 * @param      o         Filled in
 */
static void _Listing(UNIT *u,const uint8_t *pattern,int pLength,OUTPUT *o) {
    o->size = 1024;o->length = 0;o->data = malloc(o->size);
    _Put(o,0x01);_Put(o,0x04);
    uint8_t name[16],id[5];
    int free_;
    if (u->inImage) {
        if (!IMGHeader(&u->image,name,id)) { memset(name,0xA0,16);memcpy(id,"?? ??",5); }
        free_ = IMGBlocksFree(&u->image);
    } else {
        const char *leaf = strrchr(u->dir,'/');
        leaf = (leaf == NULL || leaf[1] == '\0') ? "sd card" : leaf + 1;            // (Lower case : unshifted.)
        memset(name,0xA0,16);_ToPetscii(leaf,name,16);
        memcpy(id,"SD 2A",5);
        free_ = 65535;
    }
    _LineStart(o,0);
    _Put(o,0x12);_Put(o,'"');                                                       // Reversed, the name and id.
    for (int i = 0;i < 16;i++) _Put(o,name[i] == 0xA0 ? ' ' : name[i]);
    _Put(o,'"');_Put(o,' ');
    for (int i = 0;i < 5;i++) _Put(o,id[i] == 0xA0 ? ' ' : id[i]);
    _Put(o,0);

    FILEINFO f;
    if (u->inImage) {
        uint8_t entry[32];
        if (IMGDirectoryStart(&u->image,&f.pos)) {
            while (IMGDirectoryNext(&u->image,&f.pos,entry)) {
                if (entry[2] == 0) continue;
                _ImageInfo(entry,&f);
                if (pattern == NULL || _Match(pattern,pLength,f.name,f.nameLength)) _ListEntry(o,&f);
            }
        }
    } else {
        LISTED *all = malloc(sizeof(LISTED) * MAX_LISTED);
        int count = 0;
        int32_t h = FSOpenDirectory(u->dir);
        if (h >= 0 && all != NULL) {
            FSOBJECTINFO info;
            int32_t e;
            while (count < MAX_LISTED && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
                if (e != 0 || info.name[0] == '.') continue;
                _HostInfo(&info,&f);
                if (pattern != NULL && !_Match(pattern,pLength,f.name,f.nameLength)) continue;
                LISTED *l = &all[count++];
                l->nameLength = f.nameLength > 16 ? 16 : f.nameLength;
                memcpy(l->name,f.name,l->nameLength);
                l->type = f.type;l->blocks = f.blocks;
            }
        }
        if (h >= 0) FSCloseDirectory(h);
        if (all != NULL) {
            qsort(all,count,sizeof(LISTED),_CompareListed);
            for (int i = 0;i < count;i++) {
                memcpy(f.name,all[i].name,all[i].nameLength);f.nameLength = all[i].nameLength;
                f.type = all[i].type;f.blocks = all[i].blocks;f.closed = true;f.locked = false;
                _ListEntry(o,&f);
            }
            free(all);
        }
    }
    _LineStart(o,free_);
    _PutText(o,"BLOCKS FREE");
    for (int i = 0;i < 14;i++) _Put(o,' ');
    _Put(o,0);
    _Put(o,0);_Put(o,0);
}

// *******************************************************************************************
//
//                                          Channels
//
// *******************************************************************************************

//
//      The next block of a file being read.
//
static void _NextBlock(UNIT *u,CHANNEL *c) {
    c->pos = 0;c->len = 0;c->last = true;
    if (c->mode == CH_HOSTREAD) {
        uint32_t want = c->remaining > 256 ? 256 : c->remaining;
        int32_t got = (want > 0) ? FSRead(c->handle,c->block,want) : 0;
        if (got < 0) got = 0;
        c->len = got;c->remaining -= got;
        c->last = (c->remaining == 0 || got == 0);
        c->data = c->block;
    } else if (c->mode == CH_IMGREAD) {
        uint8_t sector[256];
        if (c->track == 0 || !IMGRead(&u->image,c->track,c->sector,sector)) return;
        memcpy(c->block,sector + 2,254);
        c->data = c->block;
        if (sector[0] == 0) {
            c->len = sector[1] >= 2 ? sector[1] - 1 : 0;
            c->track = 0;
        } else {
            c->len = 254;c->last = false;
            c->track = sector[0];c->sector = sector[1];
        }
    }
}

/**
 * @brief      Read a byte from a channel.
 *
 * @param      eoi   Set if it is the last
 *
 * @return     The byte, or -1 if there is none (not open, or all read).
 */
static int _ReadChannel(UNIT *u,CHANNEL *c,bool *eoi) {
    *eoi = false;
    if (c->mode == CH_DIRECT) {                                                     // A buffer goes round.
        const int b = c->block[c->pos];
        *eoi = c->pos == 255;c->pos = (c->pos + 1) & 255;
        return b;
    }
    if (c->mode == CH_RELATIVE) {
        const int b = RELRead(c->relative,eoi);
        if (b < 0) _RelativeStatus(u,REL_NOTPRESENT);
        return b;
    }
    if (c->mode != CH_BUFFER && c->mode != CH_HOSTREAD && c->mode != CH_IMGREAD) return -1;
    if (c->ended) return -1;
    while (c->pos >= c->len) {                                                      // (An empty block : the next.)
        if (c->last || c->mode == CH_BUFFER) { c->ended = true;return -1; }
        _NextBlock(u,c);
    }
    int b = c->data[c->pos++];
    if (c->pos >= c->len && (c->last || c->mode == CH_BUFFER)) { *eoi = true;c->ended = true; }
    return b;
}

static bool _FlushImageBlock(UNIT *u,CHANNEL *c,bool final) {
    uint8_t sector[256];
    int t = 0,s = 0;
    if (!final && !IMGAllocate(&u->image,false,&t,&s)) return false;
    sector[0] = t;sector[1] = final ? c->len + 1 : s;
    memcpy(sector + 2,c->block,254);
    if (!IMGWrite(&u->image,c->track,c->sector,sector)) return false;
    c->blocks++;
    c->track = t;c->sector = s;c->len = 0;
    return true;
}

static void _WriteChannel(UNIT *u,CHANNEL *c,uint8_t b) {
    if (c->mode == CH_DIRECT) { c->block[c->pos] = b;c->pos = (c->pos + 1) & 255;return; }
    if (c->mode == CH_HOSTWRITE) {
        c->block[c->len++] = b;
        if (c->len == 256) { FSWrite(c->handle,c->block,256);c->len = 0; }
    } else if (c->mode == CH_IMGWRITE) {
        if (c->len == 254 && !_FlushImageBlock(u,c,false)) {
            _Status(u,72,"DISK FULL",0,0);
            c->mode = CH_CLOSED;
            return;
        }
        c->block[c->len++] = b;
    } else if (c->mode == CH_RELATIVE) {
        const int error = RELWrite(c->relative,b);
        if (error != 0) _RelativeStatus(u,error);
    }
}

static void _CloseChannel(UNIT *u,CHANNEL *c) {
    switch (c->mode) {
        case CH_BUFFER:
            if (c->data != c->block) free(c->data);
            break;
        case CH_HOSTREAD:
            FSClose(c->handle);
            break;
        case CH_RELATIVE:
            RELClose(c->relative);c->relative = NULL;
            break;
        case CH_HOSTWRITE:
            if (c->len > 0) FSWrite(c->handle,c->block,c->len);
            FSClose(c->handle);
            break;
        case CH_IMGWRITE:
            if (_FlushImageBlock(u,c,true)) {
                c->entry[2] |= 0x80;                                                // Closed,
                c->entry[30] = c->blocks & 0xFF;c->entry[31] = c->blocks >> 8;      // and its size.
                IMGDirectoryUpdate(&u->image,&c->entryPos,c->entry);
            }
            break;
    }
    c->mode = CH_CLOSED;c->data = NULL;
}

static void _CloseAll(UNIT *u) {
    for (int i = 0;i < CHANNELS;i++) _CloseChannel(u,&u->channels[i]);
    IMGRelease();
}

// *******************************************************************************************
//
//                                          OPEN
//
// *******************************************************************************************

/**
 * @brief      Open a relative file, or make it. The status says if it can't be.
 *
 * @param      u        The unit
 * @param      c        The channel
 * @param[in]  name     The name, PETSCII
 * @param[in]  length   Its length
 * @param[in]  record   How long a record is : 0 for one that is there already
 */
static void _OpenRelative(UNIT *u,CHANNEL *c,const uint8_t *name,int length,int record) {
    FILEINFO f;
    int error = 0;
    char path[PATH_SIZE];
    const bool exists = _Find(u,name,length,true,&f);
    if (exists && f.type != TYPE_REL) { _Status(u,64," FILE TYPE MISMATCH",0,0);return; }
    if (!exists && record == 0) { _Status(u,62," FILE NOT FOUND",0,0);return; }
    if (record > REL_LONGEST) { _RelativeStatus(u,REL_OVERFLOW);return; }
    if (!exists && (length == 0 || _HasWildcard(name,length))) { _Status(u,33," SYNTAX ERROR",0,0);return; }
    if (exists && u->inImage) c->relative = RELOpenImage(&u->image,&f.pos,f.entry,record,&error);
    else if (exists) { _Join(path,u->dir,f.host);c->relative = RELOpenFile(path,record,&error); }
    else if (u->inImage) c->relative = RELCreateImage(&u->image,name,length,record,&error);
    else {
        char host[NAME_SIZE+8];
        _ToHost(name,length,host,NAME_SIZE);strcat(host,".rel");
        _Join(path,u->dir,host);
        c->relative = RELCreateFile(path,record,&error);
    }
    if (c->relative != NULL) c->mode = CH_RELATIVE;
    _RelativeStatus(u,error);
}

/**
 * @brief      P : go to a record, and a byte in it : "P" channel low high byte. The bytes aren't text.
 */
static void _Position(UNIT *u,const uint8_t *text,int length) {
    if (length > 3 && text[length - 1] == 0x0D) length--;                           // PRINT#'s
    if (length < 2) { _Status(u,30," SYNTAX ERROR",0,0);return; }
    CHANNEL *c = &u->channels[text[1] & 15];
    if (c->mode != CH_RELATIVE) { _Status(u,70," NO CHANNEL",0,0);return; }
    const int record = (length > 2 ? text[2] : 1) | (length > 3 ? text[3] << 8 : 0);
    _RelativeStatus(u,RELPosition(c->relative,record,length > 4 ? text[4] : 1));
}

/**
 * @brief      Give back all the sectors that a file in an image has.
 */
static void _FreeFile(UNIT *u,const uint8_t *entry) {
    IMGFreeChain(&u->image,entry[3],entry[4]);
    if ((entry[2] & 7) == TYPE_REL) IMGFreeChain(&u->image,entry[0x15],entry[0x16]); // (The side sectors)
}

//
//      Open a file to read.
//
static void _OpenRead(UNIT *u,CHANNEL *c,const uint8_t *name,int length,int type) {
    FILEINFO f;
    if (!_Find(u,name,length,true,&f)) { _Status(u,62," FILE NOT FOUND",0,0);return; }
    if (type >= 0 && f.type != type) { _Status(u,64," FILE TYPE MISMATCH",0,0);return; }
    c->pos = c->len = 0;c->last = false;c->ended = false;
    if (u->inImage) {
        c->mode = CH_IMGREAD;
        c->track = f.entry[3];c->sector = f.entry[4];
    } else {
        char path[PATH_SIZE];
        _Join(path,u->dir,f.host);
        c->handle = FSOpen(path);
        if (c->handle < 0) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        c->mode = CH_HOSTREAD;
        c->remaining = f.size;
    }
    _OK(u);
}

//
//      Open a file to write (or, on the storage, to add to).
//
static void _OpenWrite(UNIT *u,CHANNEL *c,const uint8_t *name,int length,int type,bool replace,bool append) {
    FILEINFO f;
    if (length == 0 || _HasWildcard(name,length)) { _Status(u,33," SYNTAX ERROR",0,0);return; }
    bool exists = _Find(u,name,length,false,&f);
    if (append && !exists) { _Status(u,62," FILE NOT FOUND",0,0);return; }
    if (exists && !replace && !append) { _Status(u,63," FILE EXISTS",0,0);return; }
    if (exists && f.type == TYPE_DIR) { _Status(u,64," FILE TYPE MISMATCH",0,0);return; }
    c->len = 0;
    if (!u->inImage) {
        char host[NAME_SIZE+8],path[PATH_SIZE];
        if (exists) {
            strcpy(host,f.host);
        } else {
            _ToHost(name,length,host,NAME_SIZE);
            strcat(host,type == TYPE_SEQ ? ".seq" : type == TYPE_USR ? ".usr" : ".prg");
        }
        _Join(path,u->dir,host);
        if (!append && FSCreate(path) < 0) { _Status(u,26," WRITE PROTECT ON",0,0);return; }
        c->handle = FSOpen(path);
        if (c->handle < 0) { _Status(u,26," WRITE PROTECT ON",0,0);return; }
        if (append) FSSeek(c->handle,f.size);
        c->mode = CH_HOSTWRITE;
        _OK(u);
        return;
    }
    if (append) { _Status(u,31," SYNTAX ERROR",0,0);return; }                       // (Not in images.)
    if (exists) {                                                                   // @ : the old one goes.
        _FreeFile(u,f.entry);
        f.entry[2] = 0;
        IMGDirectoryUpdate(&u->image,&f.pos,f.entry);
    }
    if (!IMGDirectoryFree(&u->image,&c->entryPos) ||
            !IMGAllocate(&u->image,false,&c->track,&c->sector)) {
        _Status(u,72," DISK FULL",0,0);return;
    }
    memset(c->entry,0,32);
    c->entry[2] = type;                                                             // Not closed until it is.
    c->entry[3] = c->firstTrack = c->track;c->entry[4] = c->firstSector = c->sector;
    memset(c->entry + 5,0xA0,16);
    memcpy(c->entry + 5,name,length > 16 ? 16 : length);
    IMGDirectoryUpdate(&u->image,&c->entryPos,c->entry);
    c->blocks = 0;
    c->mode = CH_IMGWRITE;
    _OK(u);
}

static void _Command(UNIT *u,uint8_t *text,int length);

/**
 * @brief      OPEN : the name has all been sent.
 */
static void _Open(UNIT *u,int channel,uint8_t *name,int length) {
    if (channel == 15) { _Command(u,name,length);return; }
    CHANNEL *c = &u->channels[channel];
    _CloseChannel(u,c);
    if (u->empty) { _Status(u,74," DRIVE NOT READY",0,0);return; }
    if (length > 0 && name[0] == '$') {                                             // The directory : $, $0, $:name, $0:name
        int i = 1;
        while (i < length && name[i] >= '0' && name[i] <= '9') i++;
        OUTPUT o;
        if (i < length && name[i] == ':') _Listing(u,name + i + 1,length - i - 1,&o);
        else _Listing(u,NULL,0,&o);
        if (o.data == NULL) { _Status(u,70," NO CHANNEL",0,0);return; }
        c->mode = CH_BUFFER;c->data = o.data;c->len = o.length;c->pos = 0;
        c->ended = false;c->last = true;
        _OK(u);
        return;
    }
    if (length > 0 && name[0] == '#') {                                             // A buffer, for U1 and so on
        c->mode = CH_DIRECT;c->pos = 0;memset(c->block,0,256);
        _OK(u);
        return;
    }
    bool replace = false;
    int i = 0;
    if (i < length && name[i] == '@') { replace = true;i++; }
    int colon = -1;                                                                 // A drive ("0:") or ":" before the name.
    for (int j = i;j < length && name[j] != ',';j++) if (name[j] == ':') { colon = j;break; }
    if (colon >= 0) i = colon + 1;
    int end = i;
    while (end < length && name[end] != ',') end++;
    int type = -1,record = 0;char mode = (channel == 1) ? 'W' : 'R';
    for (int j = end;j < length;j++) {                                              // ,P ,S ,U ,L and ,R ,W ,A
        if (name[j] != ',' || j + 1 >= length) continue;
        switch (_Fold(name[j+1])) {
            case 'P':   type = TYPE_PRG;break;
            case 'S':   type = TYPE_SEQ;break;
            case 'U':   type = TYPE_USR;break;
            case 'L':   type = TYPE_REL;                                            // Then a comma, and a byte
                        if (j + 3 < length && name[j+2] == ',') { record = name[j+3];j += 3; }
                        break;
            case 'R':   mode = 'R';break;
            case 'W':   mode = 'W';break;
            case 'A':   mode = 'A';break;
        }
    }
    if (type == TYPE_REL) { _OpenRelative(u,c,name + i,end - i,record);return; }
    FILEINFO f;                                                                     // One can be opened without the L.
    if (channel > 1 && type < 0 && mode == 'R' && _Find(u,name + i,end - i,true,&f) && f.type == TYPE_REL) {
        _OpenRelative(u,c,name + i,end - i,0);
        return;
    }
    if (channel <= 1 && type < 0) type = TYPE_PRG;
    if (mode == 'R') {
        _OpenRead(u,c,name + i,end - i,(channel == 0) ? -1 : type);
    } else {
        if (type < 0) type = TYPE_SEQ;
        _OpenWrite(u,c,name + i,end - i,type,replace,mode == 'A');
    }
}

// *******************************************************************************************
//
//                                          Commands
//
// *******************************************************************************************

//
//      Set where a unit is : closes its files.
//
static bool _SetLocation(UNIT *u,const char *dir,const char *image) {
    if (image != NULL) {
        IMAGE img;
        if (!IMGOpen(&img,image)) return false;
        _CloseAll(u);
        u->image = img;u->inImage = true;
    } else {
        int32_t h = FSOpenDirectory((char *)dir);
        if (h < 0) return false;
        FSCloseDirectory(h);
        _CloseAll(u);
        u->inImage = false;
    }
    u->empty = false;
    snprintf(u->dir,PATH_SIZE,"%s",dir);
    return true;
}

static void _Parent(char *dir) {
    char *slash = strrchr(dir,'/');
    if (slash == NULL || slash == dir) strcpy(dir,"/"); else *slash = '\0';
}

//
//      CD : a path of directories (and an image), / between ; // first is the top ;
//      .. or _ (the left arrow) is up.
//
static void _ChangeDirectory(UNIT *u,const uint8_t *path,int length) {
    char dir[PATH_SIZE];
    bool inImage = u->inImage;
    strcpy(dir,u->dir);
    char image[PATH_SIZE];image[0] = '\0';
    if (inImage) strcpy(image,u->image.path);
    int i = 0;
    if (length >= 2 && path[0] == '/' && path[1] == '/') { strcpy(dir,"/");inImage = false;i = 2; }
    else if (length == 1 && path[0] == '/') { strcpy(dir,"/");inImage = false;i = 1; }
    while (i < length) {
        while (i < length && path[i] == '/') i++;
        int start = i;
        while (i < length && path[i] != '/') i++;
        int n = i - start;
        if (n == 0) break;
        if ((n == 2 && path[start] == '.' && path[start+1] == '.') || (n == 1 && path[start] == 0x5F)) {
            if (inImage) inImage = false; else _Parent(dir);
            continue;
        }
        if (inImage) { _Status(u,39," FILE NOT FOUND",0,0);return; }                // (No directories in images.)
        char saved[PATH_SIZE];                                                      // (Look there, without moving.)
        bool savedImage = u->inImage;
        strcpy(saved,u->dir);strcpy(u->dir,dir);u->inImage = false;
        FILEINFO f;
        bool found = _Find(u,path + start,n,false,&f);
        strcpy(u->dir,saved);u->inImage = savedImage;
        if (!found || f.type != TYPE_DIR) { _Status(u,39," FILE NOT FOUND",0,0);return; }
        char next[PATH_SIZE];
        _Join(next,dir,f.host);
        if (f.isImage) { strcpy(image,next);inImage = true; }
        else strcpy(dir,next);
    }
    if (!_SetLocation(u,dir,inImage ? image : NULL)) { _Status(u,74," DRIVE NOT READY",0,0);return; }
    _OK(u);
}

static int _Scratch(UNIT *u,const uint8_t *name,int length) {
    int count = 0;
    FILEINFO f;
    while (count < 1000 && _Find(u,name,length,true,&f)) {
        if (u->inImage) {
            _FreeFile(u,f.entry);
            f.entry[2] = 0;
            IMGDirectoryUpdate(&u->image,&f.pos,f.entry);
        } else {
            char path[PATH_SIZE];
            _Join(path,u->dir,f.host);
            if (FSDelete(path) < 0) break;
        }
        count++;
    }
    return count;
}

/**
 * @brief      A command, sent to channel 15 (or as its OPEN name).
 */
static bool _IsDirectory(char *path) {
    int32_t h = FSOpenDirectory(path);
    if (h >= 0) FSCloseDirectory(h);
    return h >= 0;
}

//
//      Numbers in a command, after its letters : separated by spaces, commas or a colon.
//
static int _Numbers(const uint8_t *text,int length,int *numbers,int most) {
    int count = 0;
    for (int i = 0;i < length && count < most;) {
        if (text[i] < '0' || text[i] > '9') { i++;continue; }
        int n = 0;
        while (i < length && text[i] >= '0' && text[i] <= '9') n = n * 10 + text[i++] - '0';
        numbers[count++] = n;
    }
    return count;
}

//
//      U1 (or UA) reads a sector into a channel's buffer, and U2 (UB) writes it : channel, drive, track, sector.
//
static void _DirectSector(UNIT *u,bool write,const uint8_t *text,int length) {
    int n[4];
    if (_Numbers(text,length,n,4) != 4 || n[0] >= CHANNELS) { _Status(u,30," SYNTAX ERROR",0,0);return; }
    CHANNEL *c = &u->channels[n[0]];
    if (c->mode != CH_DIRECT) { _Status(u,70," NO CHANNEL",0,0);return; }
    if (!u->inImage) { _Status(u,74," DRIVE NOT READY",0,0);return; }
    if (n[3] >= IMGSectors(&u->image,n[2])) { _Status(u,66," ILLEGAL TRACK OR SECTOR",n[2],n[3]);return; }
    const bool ok = write ? IMGWrite(&u->image,n[2],n[3],c->block) : IMGRead(&u->image,n[2],n[3],c->block);
    if (!write) c->pos = 0;
    if (ok) _OK(u); else _Status(u,write ? 26 : 20,write ? " WRITE PROTECT ON" : " READ ERROR",n[2],n[3]);
}

//
//      Past a drive ("0:") in front of a name.
//
static int _SkipDrive(const uint8_t *text,int at,int end) {
    if (at < end && text[at] >= '0' && text[at] <= '9') { if (at + 1 < end && text[at+1] == ':') return at + 2; }
    else if (at < end && text[at] == ':') return at + 1;
    return at;
}

//
//      C : copy a file, or some one after another, to a new one.
//
static void _Copy(UNIT *u,const uint8_t *arg,int length) {
    static CHANNEL from,to;
    int at = 0;
    while (at < length && arg[at] != '=') at++;
    if (at == 0 || at == length) { _Status(u,30," SYNTAX ERROR",0,0);return; }
    const int newLength = at++;
    from.mode = to.mode = CH_CLOSED;
    while (at < length) {
        const int start = _SkipDrive(arg,at,length);
        for (at = start;at < length && arg[at] != ',';) at++;
        FILEINFO f;
        if (!_Find(u,arg + start,at - start,true,&f)) { _CloseChannel(u,&to);_Status(u,62," FILE NOT FOUND",0,0);return; }
        if (f.type == TYPE_REL && to.mode == CH_CLOSED) {                           // It has its records' length too.
            _OpenRelative(u,&from,arg + start,at - start,0);
            if (from.mode == CH_CLOSED) return;
            FILEINFO g;
            if (_Find(u,arg,newLength,false,&g)) { _CloseChannel(u,&from);_Status(u,63," FILE EXISTS",0,0);return; }
            _OpenRelative(u,&to,arg,newLength,RELLength(from.relative));
            const int error = (to.mode == CH_CLOSED) ? 0 : RELCopy(from.relative,to.relative);
            const bool isMade = to.mode != CH_CLOSED;
            _CloseChannel(u,&from);_CloseChannel(u,&to);
            if (isMade && error != 0) _Scratch(u,arg,newLength);                    // (Not half of it.)
            if (isMade) _RelativeStatus(u,error);
            return;
        }
        if (f.type == TYPE_REL) { _CloseChannel(u,&to);_Status(u,64," FILE TYPE MISMATCH",0,0);return; }
        if (to.mode == CH_CLOSED) {
            _OpenWrite(u,&to,arg,newLength,f.type,false,false);
            if (to.mode == CH_CLOSED) return;                                       // (It says why.)
        }
        _OpenRead(u,&from,arg + start,at - start,-1);
        bool eoi;
        for (int b;(b = _ReadChannel(u,&from,&eoi)) >= 0;) _WriteChannel(u,&to,b);
        _CloseChannel(u,&from);
        if (to.mode == CH_CLOSED) return;                                           // (Full)
        at++;
    }
    _CloseChannel(u,&to);
    _OK(u);
}

static void _Command(UNIT *u,uint8_t *text,int length) {
    if (length >= 3 && text[0] == 'M' && text[1] == '-') {                          // (Binary : nothing is taken off its end.)
        _OK(u);
        return;
    }
    if (length > 1 && text[0] == 'P') { _Position(u,text,length);return; }          // (Bytes too)
    while (length > 0 && (text[length-1] == 0x0D || text[length-1] == ' ')) length--;
    if (length == 0) return;
    int colon = -1;
    for (int i = 0;i < length;i++) if (text[i] == ':') { colon = i;break; }
    uint8_t *arg = (colon >= 0) ? text + colon + 1 : text + 1;                      // After the colon (or the letter)
    int argLength = (colon >= 0) ? length - colon - 1 : length - 1;
    uint8_t c0 = _Fold(text[0]),c1 = length > 1 ? _Fold(text[1]) : 0;

    const bool isReset = c0 == 'U' && (c1 == 'I' || c1 == 'J' || c1 == ':' || c1 == ';');
    if (u->empty && !isReset) { _Status(u,74," DRIVE NOT READY",0,0);return; }
    if (c0 == 'C' && c1 == 'D') {                                                   // CD:path, CD/path/, CD_
        if (colon < 0) { arg = text + 2;argLength = length - 2; }
        _ChangeDirectory(u,arg,argLength);
    } else if ((c0 == 'M' || c0 == 'R') && c1 == 'D') {                             // MD:name, RD:name
        if (u->inImage || colon < 0) { _Status(u,31," SYNTAX ERROR",0,0);return; }
        char host[NAME_SIZE],path[PATH_SIZE];
        _ToHost(arg,argLength,host,NAME_SIZE);
        _Join(path,u->dir,host);
        bool there = _IsDirectory(path);                                            // (The storage ignores "exists",
        if (c0 == 'M') {                                                            // and a directory not removed.)
            FILEINFO f;
            if (there || _Find(u,arg,argLength,false,&f)) { _Status(u,63," FILE EXISTS",0,0);return; }
            FSCreateDirectory(path);
            if (!_IsDirectory(path)) { _Status(u,26," WRITE PROTECT ON",0,0);return; }
        } else {
            if (!there) { _Status(u,62," FILE NOT FOUND",0,0);return; }
            FSDeleteDirectory(path);
            if (_IsDirectory(path)) { _Status(u,63," FILE EXISTS",0,0);return; }    // (Not empty.)
        }
        _OK(u);
    } else if (c0 == 'S' && colon >= 0) {                                           // S:name,name
        int count = 0,start = 0;
        for (int i = 0;i <= argLength;i++) {
            if (i == argLength || arg[i] == ',') {
                start = _SkipDrive(arg,start,i);
                if (i > start) count += _Scratch(u,arg + start,i - start);
                start = i + 1;
            }
        }
        _Status(u,1," FILES SCRATCHED",count,0);
    } else if (c0 == 'R' && colon >= 0) {                                           // R:new=old
        int eq = -1;
        for (int i = 0;i < argLength;i++) if (arg[i] == '=') { eq = i;break; }
        if (eq <= 0) { _Status(u,30," SYNTAX ERROR",0,0);return; }
        const int old = _SkipDrive(arg,eq + 1,argLength);
        FILEINFO f,g;
        if (_Find(u,arg,eq,false,&g)) { _Status(u,63," FILE EXISTS",0,0);return; }
        if (!_Find(u,arg + old,argLength - old,false,&f)) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        if (u->inImage) {
            memset(f.entry + 5,0xA0,16);
            memcpy(f.entry + 5,arg,eq > 16 ? 16 : eq);
            IMGDirectoryUpdate(&u->image,&f.pos,f.entry);
        } else {
            char host[NAME_SIZE+8],from[PATH_SIZE],to[PATH_SIZE];
            _ToHost(arg,eq,host,NAME_SIZE);
            const char *dot = strrchr(f.host,'.');                                  // Keep a .prg .seq .usr
            if (dot != NULL && strlen(dot) == 4 && f.type != TYPE_DIR &&
                    (strcasecmp(dot,".prg") == 0 || strcasecmp(dot,".seq") == 0 || strcasecmp(dot,".usr") == 0 ||
                    strcasecmp(dot,".rel") == 0)) strcat(host,dot);
            _Join(from,u->dir,f.host);_Join(to,u->dir,host);
            if (FSRename(from,to) < 0) { _Status(u,62," FILE NOT FOUND",0,0);return; }
        }
        _OK(u);
    } else if (c0 == 'C' && colon >= 0) {                                           // C:new=old, or several, joined
        _Copy(u,arg,argLength);
    } else if (c0 == 'N' && colon >= 0) {                                           // N:name,id
        int comma = 0;
        while (comma < argLength && arg[comma] != ',') comma++;
        if (!u->inImage) { _Status(u,74," DRIVE NOT READY",0,0);return; }
        _CloseAll(u);
        if (IMGFormat(&u->image,arg,comma,(comma + 2 < argLength) ? arg + comma + 1 : NULL)) _OK(u);
        else _Status(u,26," WRITE PROTECT ON",0,0);
    } else if (c0 == 'U' && (c1 == '1' || c1 == 'A' || c1 == '2' || c1 == 'B')) {
        _DirectSector(u,c1 == '2' || c1 == 'B',text + 2,length - 2);
    } else if (c0 == 'U' && c1 == '0') {                                            // A fast drive's commands, and it isn't one.
        _Status(u,31," SYNTAX ERROR",0,0);
    } else if (c0 == 'B' && c1 == '-' && length > 2) {
        int n[2];
        const uint8_t c2 = _Fold(text[2]);
        if (c2 == 'P') {                                                            // B-P : channel, position
            if (_Numbers(text + 3,length - 3,n,2) != 2 || n[0] >= CHANNELS) { _Status(u,30," SYNTAX ERROR",0,0);return; }
            u->channels[n[0]].pos = n[1] & 255;
            _OK(u);
        } else if (c2 == 'R' || c2 == 'W') _DirectSector(u,c2 == 'W',text + 3,length - 3);
        else _OK(u);
    } else if (isReset) {                                                           // UI, UJ : reset
        _CloseAll(u);
        _Status(u,73," C65 EMULATOR DRIVE V1.0",0,0);
    } else if (c0 == 'I' || c0 == 'V') {                                            // Initialise, validate : nothing to do.
        _OK(u);
    } else {
        _Status(u,31," SYNTAX ERROR",0,0);
    }
}

// *******************************************************************************************
//
//                                          The bus
//
// *******************************************************************************************

//
//      The log : each OPEN and command, and its status.
//
static void _Log(UNIT *u,const char *what,int channel,const uint8_t *text,int length) {
    char shown[NAME_SIZE+1];
    for (int i = 0;i < length;i++) {
        uint8_t c = _Fold(text[i]);
        shown[i] = (c >= 0x20 && c < 0x7F) ? c : '.';
    }
    shown[length] = '\0';
    LOG("Unit %d : %s %d \"%s\" : %.2s",(int)(u - units) + FIRST_UNIT,what,channel,shown,u->status);
}

static int _Unit(uint8_t device) {
    int n = (device & 0x1F) - FIRST_UNIT;
    return (n >= 0 && n < DRV_UNITS) ? n : -1;
}

/**
 * @brief      Do what one of the KERNAL's serial bus routines would.
 *
 * @param[in]  function  0-7 : TALK LISTEN TKSA SECOND ACPTR CIOUT UNTLK UNLSN
 * @param[in]  a         What is in A
 * @param      st        What to set in ST ($90)
 *
 * @return     What to leave in A.
 */
uint8_t DRVTrap(int function,uint8_t a,uint8_t *st) {
    *st = 0;
    switch (function) {
        case 0:                                                                     // TALK
        case 1: {                                                                   // LISTEN
            if (function == 0) talker = _Unit(a); else { listener = _Unit(a);listenChannel = -1; }
            if ((function == 0 ? talker : listener) < 0) *st |= ST_NODEVICE;
            break;
        }
        case 2:                                                                     // TKSA
            talkChannel = a & 0x0F;
            break;
        case 3:                                                                     // SECOND
            if (listener >= 0) {
                UNIT *u = &units[listener];
                listenChannel = a & 0x0F;listenCode = a & 0xF0;
                if (listenCode == 0xF0) { u->naming = listenChannel;u->nameLength = 0; }
                if (listenCode == 0xE0) {
                    if (listenChannel == 15) _CloseAll(u); else _CloseChannel(u,&u->channels[listenChannel]);
                }
            }
            break;
        case 4: {                                                                   // ACPTR
            a = 0x0D;
            if (talker < 0) { *st |= ST_TIMEOUT;break; }
            UNIT *u = &units[talker];
            if (talkChannel == 15) {
                a = u->status[u->statusPos++];
                if (u->status[u->statusPos] == '\0') { *st |= ST_EOI;_OK(u); }       // Read : back to OK.
                break;
            }
            bool eoi;
            int b = _ReadChannel(u,&u->channels[talkChannel],&eoi);
            if (b < 0) *st |= ST_TIMEOUT | ST_EOI;
            else { a = b;if (eoi) *st |= ST_EOI; }
            break;
        }
        case 5: {                                                                   // CIOUT
            if (listener < 0) { *st |= ST_NODEVICE;break; }
            UNIT *u = &units[listener];
            if (u->naming >= 0) {
                if (u->nameLength < NAME_SIZE) u->name[u->nameLength++] = a;
            } else if (listenChannel == 15) {
                if (u->commandLength < NAME_SIZE) u->command[u->commandLength++] = a;
            } else if (listenChannel >= 0 && listenCode == 0x60) {
                _WriteChannel(u,&u->channels[listenChannel],a);
            }
            break;
        }
        case 6:                                                                     // UNTLK
            talker = -1;
            IMGRelease();
            break;
        case 7:                                                                     // UNLSN
            if (listener >= 0) {
                UNIT *u = &units[listener];
                if (u->naming >= 0) {
                    int channel = u->naming;
                    u->naming = -1;
                    _Open(u,channel,u->name,u->nameLength);
                    _Log(u,"open",channel,u->name,u->nameLength);
                } else if (listenChannel == 15 && u->commandLength > 0) {
                    _Command(u,u->command,u->commandLength);
                    _Log(u,"command",15,u->command,u->commandLength);
                    u->commandLength = 0;
                } else if (listenChannel >= 0 && listenCode == 0x60 && u->channels[listenChannel].mode == CH_RELATIVE) {
                    const int error = RELEndWrite(u->channels[listenChannel].relative); // What was sent is a whole record.
                    if (error != 0) _RelativeStatus(u,error);
                }
            }
            listener = -1;
            IMGRelease();
            break;
    }
    return a;
}

// *******************************************************************************************
//
//                              Where each unit is : the outside
//
// *******************************************************************************************

/**
 * @brief      Set where a unit is : a disk image, or a directory, or that it is empty.
 *
 * @param[in]  drive  0-3, units 8-11
 * @param[in]  path   A D64, D71 or D81 file, or a directory ; NULL is the top directory ; DRV_EMPTY is no disk.
 *
 * @return     false if it can't be used (the unit is where it was).
 */
bool DRVInsert(int drive,const char *path) {
    if (drive < 0 || drive >= DRV_UNITS) return false;
    UNIT *u = &units[drive];
    if (path != NULL && strcmp(path,DRV_EMPTY) == 0) {
        _CloseAll(u);
        u->inImage = false;u->empty = true;
        LOG("Unit %d : no disk",drive + FIRST_UNIT);
        return true;
    }
    char full[PATH_SIZE];
    if (path == NULL || path[0] == '\0') path = "/";
    snprintf(full,sizeof(full),"%s%s",path[0] == '/' ? "" : "/",path);
    int n = strlen(full);
    while (n > 1 && full[n-1] == '/') full[--n] = '\0';
    bool ok;
    if (_IsImageName(full)) {
        char dir[PATH_SIZE];
        strcpy(dir,full);_Parent(dir);
        ok = _SetLocation(u,dir,full);
    } else {
        ok = _SetLocation(u,full,NULL);
    }
    if (ok) LOG("Unit %d : %s",drive + FIRST_UNIT,DRVWhere(drive));
    else LOG("Unit %d : can't use %s",drive + FIRST_UNIT,full);
    return ok;
}

bool DRVIsEmpty(int drive) { return units[drive].empty; }
bool DRVIs1541Disk(int drive) { return units[drive].inImage && (units[drive].image.type == IMG_D64 || units[drive].image.type == IMG_G64); }

/**
 * @brief      Where a unit is : a disk image, or a directory (ending in /), or DRV_EMPTY.
 */
const char *DRVWhere(int drive) {
    static char buffer[PATH_SIZE+1];
    if (drive < 0 || drive >= DRV_UNITS) return "";
    UNIT *u = &units[drive];
    if (u->empty) return DRV_EMPTY;
    if (u->inImage) return u->image.path;
    snprintf(buffer,sizeof(buffer),"%s%s",u->dir,strcmp(u->dir,"/") == 0 ? "" : "/");
    return buffer;
}

/**
 * @brief      Reset : files closed (and written), the status "73", the bus free. Where the
 *             units are is kept.
 */
void DRVReset(void) {
    static bool first = true;
    for (int i = 0;i < DRV_UNITS;i++) {
        UNIT *u = &units[i];
        if (first) { strcpy(u->dir,_IsDirectory("/software/commodore-65") ? "/software/commodore-65" : "/");u->inImage = false; }
        _CloseAll(u);
        u->naming = -1;u->commandLength = 0;
        _Status(u,73," C65 EMULATOR DRIVE V1.0",0,0);
    }
    first = false;
    listener = talker = -1;
}
