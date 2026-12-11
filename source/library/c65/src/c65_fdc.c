// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_fdc.c
//      Purpose :   The C65's F011 floppy disk controller, with D81 disk images.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's (xemu/f011_core.c, and d81access.c for the image layout), by
//      LGB (Gabor Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As xemu's, it is what C65 DOS needs, not the chip : a command is done at once (a
//      whole 512 byte sector into or out of the controller's buffer), so it is never seen
//      busy. The controller's interrupt is not done.
//
//      A disk is a D81 image file (80 tracks, 2 sides, 10 512 byte sectors a side) : a
//      sector is read or written by opening the file, so it is on the card at once.
//
//      Registers ($D080-$D08F) :
//      0   control : drive (0-2), side (3), swap (4), motor (5), LED (6), IRQ (7)
//      1   command : $40 read, $80 write, $10/$18 step out/in, $20 spin up, $00/$01 cancel
//      2   status A : busy (7), DRQ (6), EQ (5), RNF (4), CRC (3), lost (2), protect (1), track 0 (0)
//      3   status B : RDREQ (7), WTREQ (6), run (5), ngate (4), disk in (3), index (2), IRQ (1), changed (0)
//      4,5,6 track, sector, side       7 data (the buffer)       8 clock     9 step
//

#include <string.h>
#include "c65_module_local.h"
#include "storage_module.h"

#define DRIVES          (8)                                                         // (Images in 0 and 1)
#define SECTOR_SIZE     (512)
#define D81_SIZE        (819200)

typedef struct {
    char image[FS_MAXFILENAMESIZE+1];                                               // "" : no disk
    bool writable;
    uint8_t statusA,statusB;
    uint8_t headTrack;
} FDCDRIVE;

static FDCDRIVE drives[DRIVES];
static uint8_t track,sector,side,control,command,clock_,step;
static int drive;
static uint8_t buffer[SECTOR_SIZE];                                                 // The controller's buffer
static int cpuPointer,fdcPointer;                                                   // Where each is in it
static int swap;                                                                    // $100 : the CPU sees the halves swapped

#define STATUS_A    (drives[drive].statusA)
#define STATUS_B    (drives[drive].statusB)

// *******************************************************************************************
//
//                                      Disk images
//
// *******************************************************************************************

/**
 * @brief      Put a disk in a drive, or take it out.
 *
 * @param[in]  which  The drive, 0 or 1
 * @param[in]  image  A D81 file, or NULL to take the disk out
 *
 * @return     true if it is in (or out), false if it can't be used.
 */
bool C65InsertDisk(int which,const char *image) {
    if (which < 0 || which > 1) return false;
    FDCDRIVE *d = &drives[which];
    d->image[0] = '\0';
    d->statusB |= 0x01;                                                             // Changed
    d->statusA &= ~0x01;d->statusB &= ~0x08;                                        // No disk : no track 0, not in.
    d->statusA |= 0x02;                                                             // (And protected.)
    if (image == NULL) return true;
    int32_t h = FSOpen((char *)image);
    if (h < 0) { LOG("Can't open disk %s",image);return false; }
    FSSeek(h,D81_SIZE - 1);                                                         // Check it is all there.
    uint8_t last;
    bool ok = FSRead(h,&last,1) == 1;
    FSClose(h);
    if (!ok) { LOG("%s is not a D81 image",image);return false; }
    strncpy(d->image,image,FS_MAXFILENAMESIZE);d->image[FS_MAXFILENAMESIZE] = '\0';
    d->writable = true;
    d->statusA |= 0x01;d->statusB |= 0x08;                                          // Track 0, disk in,
    d->statusA &= ~0x02;                                                            // writable.
    LOG("Drive %d : %s",which,image);
    return true;
}

/**
 * @return     The disk image in a drive (0 or 1), or NULL if there is none.
 */
const char *C65GetDisk(int drive) {
    if (drive < 0 || drive > 1 || drives[drive].image[0] == '\0') return NULL;
    return drives[drive].image;
}

//
//      Where a sector is in the image (as xemu : 10 sectors a side, side 1 after side 0).
//
static int32_t _Offset(void) {
    if (sector == 0) return -1;
    int32_t offset = track * 10240 + (sector - 1) * 512 + side * 5120;
    return (offset + SECTOR_SIZE <= D81_SIZE) ? offset : -1;
}

static bool _SectorIO(bool write,uint8_t *data) {
    FDCDRIVE *d = &drives[drive];
    int32_t offset = _Offset();
    if (d->image[0] == '\0' || offset < 0) return false;
    if (write && !d->writable) return false;
    int32_t h = FSOpen(d->image);
    if (h < 0) return false;
    bool ok = FSSeek(h,offset) >= 0 &&
              (write ? FSWrite(h,data,SECTOR_SIZE) : FSRead(h,data,SECTOR_SIZE)) == SECTOR_SIZE;
    FSClose(h);
    return ok;
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _ReadSector(void) {
    uint8_t data[SECTOR_SIZE];
    if (_SectorIO(false,data)) {
        for (int i = 0;i < SECTOR_SIZE;i++) { buffer[fdcPointer] = data[i];fdcPointer = (fdcPointer + 1) & 511; }
        STATUS_A |= 0x40;                                                           // DRQ
        STATUS_B |= 0x80 | 0x20;                                                    // RDREQ, run
        STATUS_A &= ~0x20;                                                          // not EQ
    } else {
        STATUS_A |= 0x10;                                                           // Record not found
        STATUS_B &= 0x0F;
    }
}

static void _WriteSector(void) {
    uint8_t data[SECTOR_SIZE];
    for (int i = 0;i < SECTOR_SIZE;i++) { data[i] = buffer[fdcPointer];fdcPointer = (fdcPointer + 1) & 511; }
    if (_SectorIO(true,data)) {
        STATUS_A |= 0x40;
        STATUS_B |= 0x40 | 0x20;                                                    // WTREQ, run
        STATUS_A &= ~0x20;
    } else {
        STATUS_A |= 0x10;
        STATUS_B &= 0x0F;
    }
}

static void _Execute(void) {
    STATUS_A &= 0x7F;                                                               // Not busy,
    STATUS_B |= 0x02;                                                               // done.
    switch (command & 0xF8) {
        case 0x40:                                                                  // Read a sector
            STATUS_B |= 0x80;STATUS_A |= 0x40;STATUS_A &= ~0x20;
            _ReadSector();
            break;
        case 0x80:                                                                  // Write a sector
            if (!(STATUS_A & 0x02)) {
                STATUS_A |= 0x40;STATUS_A &= ~0x20;
                _WriteSector();
            }
            break;
        case 0x10:                                                                  // Step out (or wait)
            if (!(command & 4)) {
                if (drives[drive].headTrack) drives[drive].headTrack--;
                if (drives[drive].headTrack == 0) STATUS_A |= 0x01;
            }
            break;
        case 0x18:                                                                  // Step in
            if (drives[drive].headTrack < 128) drives[drive].headTrack++;
            STATUS_A &= ~0x01;
            break;
        case 0x20:                                                                  // Spin up
            control |= 0x20;STATUS_A |= 0x10;
            break;
        case 0x00:                                                                  // Cancel, and with bit 0 the buffer
            if (command & 1) {
                cpuPointer = fdcPointer = 0;
                STATUS_A &= ~0x40;STATUS_B &= 0x7F;
            }
            break;
    }
}

// *******************************************************************************************
//
//                                      Registers
//
// *******************************************************************************************

/**
 * @brief      Set up : no disks.
 */
void C65FDCInitialise(void) {
    for (int i = 0;i < DRIVES;i++) {
        drives[i].image[0] = '\0';
        drives[i].statusA = 0x02;drives[i].statusB = 0x00;                          // Protected, no disk
    }
}

/**
 * @brief      Reset : no command, the buffer empty. Disks stay in.
 */
void C65FDCReset(void) {
    track = sector = side = control = command = 0;
    clock_ = step = 0xFF;
    cpuPointer = fdcPointer = 0;swap = 0;
    drive = 0;
    for (int i = 0;i < DRIVES;i++) {
        drives[i].headTrack = 0;
        drives[i].statusA &= 0x03;                                                  // Keep track 0, protect,
        drives[i].statusB &= 0x08;                                                  // and disk in.
    }
}

/**
 * @brief      Read a register.
 */
uint8_t C65FDCRead(int reg) {
    uint8_t result;
    switch (reg & 15) {
        case 0:     return control;
        case 1:     return command;
        case 2:     return STATUS_A;
        case 3:
            result = STATUS_B;
            STATUS_B &= ~0x40;                                                      // WTREQ seen
            return result;
        case 4:     return track;
        case 5:     return sector;
        case 6:     return side;
        case 7:                                                                     // The buffer
            STATUS_A &= ~0x40;STATUS_B &= 0x7F;
            if (STATUS_A & 0x20) STATUS_A |= 0x04;                                  // Lost
            result = buffer[cpuPointer ^ swap];
            cpuPointer = (cpuPointer + 1) & 511;
            if (cpuPointer == fdcPointer) STATUS_A |= 0x20; else STATUS_A &= ~0x20;  // EQ
            return result;
        case 8:     return clock_;
        case 9:     return step;
        case 10:    return 0;                                                       // Protection code
        default:    return 0xFF;
    }
}

/**
 * @brief      Write a register.
 */
void C65FDCWrite(int reg,uint8_t data) {
    switch (reg & 15) {
        case 0:
            control = data;
            if (drive != (data & 7)) {
                drive = data & 7;
                STATUS_B &= ~0x01;                                                  // Disk change seen
            }
            swap = (data & 0x10) ? 0x100 : 0;                                       // Swap the buffer's halves
            STATUS_B |= 0x02;                                                       // Done at once.
            return;
        case 1:
            command = data;
            STATUS_A |= 0x80;
            STATUS_B &= ~0x02;                                                      // Not done,
            STATUS_A &= ~(0x04 | 0x08 | 0x10);                                      // no errors,
            STATUS_B &= ~(0x80 | 0x40);                                             // no requests.
            _Execute();
            return;
        case 4:     track = data;break;
        case 5:     sector = data;break;
        case 6:     side = data;break;
        case 7:
            STATUS_A &= ~0x40;
            if (STATUS_A & 0x20) STATUS_A |= 0x04;
            buffer[cpuPointer ^ swap] = data;
            cpuPointer = (cpuPointer + 1) & 511;
            if (cpuPointer == fdcPointer) STATUS_A |= 0x20; else STATUS_A &= ~0x20;
            break;
        case 8:     clock_ = data;break;
        case 9:     step = data;break;
    }
}
