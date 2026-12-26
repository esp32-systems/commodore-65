// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_patches.c
//      Purpose :   Fixes to bugs in the C65's ROM, applied to it in memory.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each patch is the bytes it changes, as they are in the 911210 ROM, and what they
//      become. A patch is only made if all its bytes are as expected, so another ROM (-rom,
//      or c65.rom on the SD card) is left alone, as is one already fixed. Addresses are
//      offsets in the 128K ROM, from the address the CPU sees them at : BASIC 10 at
//      $2000-$7FFF (ROM $12000-$17FFF), the DOS at $8000-$BFFF (ROM $00000-$03FFF) and,
//      while the DOS runs, ROM $0C000-$0CFFF at $C000.
//
//      The fixes are our own, written from the ROM's code : bugs others have found are
//      described in documents/components/rompatch.md, with where they were found.
//
//      C65_ROM_PATCHES 0 (c65_module.h) turns them off : the ROM as Commodore left it.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "c65_module_local.h"
#include "c65_c64.h"

typedef struct {
    const char *name;
    uint32_t offset;                                                                // In the ROM
    int size;
    const uint8_t *original,*patched;
} PATCH;

// *******************************************************************************************
//
//      IF ... THEN ... : ELSE BEGIN ... BEND, with the IF true.
//
//      When ELSE is reached (so the IF was true, and its THEN part has been done), the
//      ELSE handler ($3682) skips what ELSE would have done. Followed by BEGIN, it skips
//      to the BEND with the scanner at $3618 (which leaves it on BEND's second byte), but
//      then goes on (to $3595) to skip the rest of that line too : statements after BEND,
//      which aren't part of the ELSE, are never done. (BASIC 7, on the C128, has the same
//      bug.)
//
//      The fix : after the scanner, step past BEND (CHRGET) and return to the statement
//      loop, as BEND itself would. That is two instructions more than the handler has room
//      for : they go in the six unused bytes at the end of BASIC, $7FFA, and the handler's
//      JSR $3618 becomes a JMP there.
//
// *******************************************************************************************

static const uint8_t elseJumpOld[] = { 0x20,0x18,0x36 };                            // $368E : JSR $3618
static const uint8_t elseJumpNew[] = { 0x4C,0xFA,0x7F };                            //         JMP $7FFA
static const uint8_t elseCodeOld[] = { 0xFF,0xFF,0xFF,0xFF,0xFF,0xFF };             // $7FFA : (unused)
static const uint8_t elseCodeNew[] = { 0x20,0x18,0x36,                              //         JSR $3618 : to BEND
                                       0x4C,0xCC,0x22 };                            //         JMP $22CC : CHRGET, return

// *******************************************************************************************
//
//      RUN "NAME" in a program gives ?BREAK ERROR (typed, it works).
//
//      RUN loads the program with DLOAD's code ($3DF0 : JSR $7163), and goes to $6830,
//      the error handler, if the carry is set when it returns ($3DF3 : LBCS $6830). In a
//      program, DLOAD's code ends at $3545, which resets the stack and returns to whatever
//      called it : for DLOAD, the statement loop, which runs the new program ; for RUN,
//      the LBCS, with the carry set (by $355E's arithmetic) and A 0, which $6830 reports
//      as BREAK. Errors (file not found and the rest) never return : they go to $6830, or
//      $2E95, themselves. So the LBCS is only taken when the load worked.
//
//      The fix : the LBCS is three CLCs, so RUN goes on to $3DF6, and runs the program, as
//      it does when typed.
//
// *******************************************************************************************

static const uint8_t runOld[] = { 0xB3,0x3B,0x2A };                                 // $3DF3 : LBCS $6830
static const uint8_t runNew[] = { 0x18,0x18,0x18 };                                 //         CLC : CLC : CLC

// *******************************************************************************************
//
//      APPEND loses all but the first sectors of a file (Dennis Jarvis's note, 3/12/91).
//
//      APPEND opens the file to read (which reads its first sector into the channel's
//      buffer), then at $B4FB follows the file's chain of sectors to its last ($8BC9,
//      reading only each sector's link, bit 6 of $10). It then takes the byte count from
//      the channel's buffer ($941D) and writes from there : but the buffer still has the
//      first sector, whose header the channel also still has. So the appended data goes
//      in the first sector (or the one after it), and the sectors after are lost, though
//      still allocated. The block count, for the directory, starts at 1 as well.
//
//      The fix : $B4FF's SMB5 $10 : JSR $8BC9 becomes JMP $C376, the unused bytes before
//      $C400 (ROM $2C000, which is at $C000 while the DOS runs : it calls the routines
//      there). That follows the chain as before, with bit 7 of $10 set as well so that
//      it counts the sectors ($01C4) as the validate command does. Then the last sector
//      (its track and sector are in the header of the buffer the chain was followed
//      with) is made the channel buffer's header, and read in, all of it. The channel's
//      block count ($69,$75) is set to the sectors counted, and it goes on as before.
//
//      A file of one sector skips the chain (at $B4FB) and so the fix : its block count
//      starts at 1, not 0, and the directory has one block too many. So $B4FB's LDA $02 :
//      BEQ jumps to $C3EA, which sets the count to 0 for one sector, else goes to $C376 :
//
//      $C3EA   LDA $02 : BEQ .one  ; the first sector's link : 0 if there is only one
//              JMP $C376
//      .one    LDX $04 : LDA #0 : STA $69,X : STA $75,X
//              JMP $B509
//
//      $C376   SMB5 $10            ; as it was : allow blocks already allocated
//              SMB7 $10            ; count the sectors
//              LDA #0 : STA $01C4 : STA $01C5
//              JSR $8BC9           ; follow the chain to the last sector
//              RMB5 $10 : RMB7 $10
//              LDA $0116 : ASL A : TAX
//              LDA $1FAF,X : STA $02  ; the last sector's track
//              LDA $1FB0,X : STA $03  ; and sector
//              JSR $89D3           ; the channel's buffer
//              STA $0116
//              JSR $9E0C           ; its header := the last sector
//              JSR $9921           ; read it in
//              LDX $04             ; the channel
//              LDA $01C4 : STA $69,X  ; its block count := the sectors
//              LDA $01C5 : STA $75,X
//              JSR $941D           ; as it was : the byte count, from the sector
//              JMP $B509           ; and on, as it was
//
// *******************************************************************************************

static const uint8_t appendJumpOld[] = { 0xD7,0x10,0x20 };                          // $B4FF : SMB5 $10 : JSR ..
static const uint8_t appendJumpNew[] = { 0x4C,0x76,0xC3 };                          //         JMP $C376
static const uint8_t appendOneOld[] = { 0xA5,0x02,0xF0 };                          // $B4FB : LDA $02 : BEQ ..
static const uint8_t appendOneNew[] = { 0x4C,0xEA,0xC3 };                          //         JMP $C3EA
static const uint8_t appendOneCode[] = {
    0xA5,0x02, 0xF0,0x03, 0x4C,0x76,0xC3,                                           // $C3EA
    0xA6,0x04, 0xA9,0x00, 0x95,0x69, 0x95,0x75, 0x4C,0x09,0xB5
};
static const uint8_t appendCodeNew[] = {
    0xD7,0x10, 0xF7,0x10, 0xA9,0x00, 0x8D,0xC4,0x01, 0x8D,0xC5,0x01,
    0x20,0xC9,0x8B, 0x57,0x10, 0x77,0x10,
    0xAD,0x16,0x01, 0x0A, 0xAA, 0xBD,0xAF,0x1F, 0x85,0x02, 0xBD,0xB0,0x1F, 0x85,0x03,
    0x20,0xD3,0x89, 0x8D,0x16,0x01, 0x20,0x0C,0x9E, 0x20,0x21,0x99,
    0xA6,0x04, 0xAD,0xC4,0x01, 0x95,0x69, 0xAD,0xC5,0x01, 0x95,0x75,
    0x20,0x1D,0x94, 0x4C,0x09,0xB5
};
static const uint8_t unused[sizeof(appendCodeNew)] = {                              // (Unused bytes, $FF)
    [0 ... sizeof(appendCodeNew)-1] = 0xFF
};

// *******************************************************************************************
//
//      CONCAT (the DOS's C:NEW=OLD1,OLD2) always gives 34,MISSING FILENAME.
//
//      The copy command ($A522) looks for the colon with $A3DC, which counts the commas
//      before it in X, then for the "=" (twice) with $A3E3, which goes on counting commas
//      in X. At $A579 it calls $A372, which gives the error if X, meant to be the commas
//      before the colon, isn't 0 : with two files after the "=" there is always one.
//
//      The fix : X, as $A3DC left it, is kept on the stack while the "=" is looked for,
//      and put back before $A372. The command's PHY : JSR $A3E3 ($A545) and PLY : JSR
//      $A372 ($A579) become jumps to the unused bytes after APPEND's fix :
//
//      $C3B6   PHX : PHY : JSR $A3E3 : JMP $A549
//      $C3BE   PLY : PLX : JSR $A372 : JMP $A57D
//
//      Then CONCAT (C0:ONE=0:ONE,0:TWO, as BASIC sends it) made a second file ONE, with
//      ONE and TWO in it, rather than adding TWO to ONE. The copy command appends when the
//      new file is the first old one ($A66F), seeing that by where their directory entries
//      were found ($0117 and $0121, for each name). But the directory search gives an
//      entry to only the first name that matches it, so the new file is never found, and
//      the test always fails. The fix : the test ($A681) compares the names instead, as
//      they are in the command ($0200, from $0151 for the new file, up to the "=", and
//      $0152 for the first old one, up to the ","). The append uses the old file's entry.
//
//      $C3C6   LDX $0151 : LDY $0152
//      .loop   LDA $0200,X : CMP #'=' : BEQ .end   ; the end of the new file's name
//              CMP $0200,Y : BNE .not
//              INX : INY : BRA .loop
//      .end    LDA $0200,Y : CMP #',' : BNE .not   ; the old file's ends there too ?
//              JMP $A691                           ; the same : append
//      .not    JMP $A6DE                           ; not : copy, as before
//
// *******************************************************************************************

static const uint8_t concatOld1[] = { 0x5A,0x20,0xE3 };                             // $A545 : PHY : JSR $A3E3
static const uint8_t concatNew1[] = { 0x4C,0xB6,0xC3 };                             //         JMP $C3B6
static const uint8_t concatOld2[] = { 0x7A,0x20,0x72 };                             // $A579 : PLY : JSR $A372
static const uint8_t concatNew2[] = { 0x4C,0xBE,0xC3 };                             //         JMP $C3BE
static const uint8_t concatOld3[] = { 0xAD,0x21,0x01 };                             // $A681 : LDA $0121
static const uint8_t concatNew3[] = { 0x4C,0xC6,0xC3 };                             //         JMP $C3C6
static const uint8_t concatCodeNew[] = {
    0xDA, 0x5A, 0x20,0xE3,0xA3, 0x4C,0x49,0xA5,                                     // $C3B6
    0x7A, 0xFA, 0x20,0x72,0xA3, 0x4C,0x7D,0xA5,                                     // $C3BE
    0xAE,0x51,0x01, 0xAC,0x52,0x01,                                                 // $C3C6
    0xBD,0x00,0x02, 0xC9,0x3D, 0xF0,0x09, 0xD9,0x00,0x02, 0xD0,0x0E, 0xE8, 0xC8, 0x80,0xF0,
    0xB9,0x00,0x02, 0xC9,0x2C, 0xD0,0x03, 0x4C,0x91,0xA6, 0x4C,0xDE,0xA6
};

// *******************************************************************************************
//
//      Temporary strings (found by Bit Shifter). LASTPT ($19, $1A) points to the last
//      temporary string descriptor pushed (on the stack at $1B-$23; TEMPPT, $18, is the
//      next free one). Freeing a temporary checks it against LASTPT : if it is the last one,
//      it is popped and its string handed straight back to free string memory, rather than
//      marked as garbage. But the three places that empty the stack (start up, errors and
//      the stack's reset, $20B4 $2ED1 $354F) set TEMPPT and not LASTPT's low byte, which
//      keeps a value from before (from loading a program, say). Then a temporary can match
//      it wrongly, and its string be handed back while it is still in use : if garbage
//      collection runs before the statement ends, it doesn't move that string, the
//      descriptor is left pointing at nothing, and strings are corrupted from then on.
//
//      The fix : each LDX #$1B : STX $18 becomes JSR $AC28 : NOP, to code in the unused
//      bytes after the graphics code (BASIC's $8000-$BFFF, which is mapped with it) that
//      sets LASTPT as a pop leaves it when the stack empties ($18, which no temporary can
//      match), then does what was replaced, so X and the flags are as they were.
//
// *******************************************************************************************

static const uint8_t lastptOld[] = { 0xA2,0x1B,0x86,0x18 };                         // LDX #$1B : STX $18
static const uint8_t lastptNew[] = { 0x20,0x28,0xAC,0xEA };                         // JSR $AC28 : NOP
static const uint8_t lastptCode[] = {                                               // $AC28 :
    0xA2,0x18, 0x86,0x19,                                                           //   LDX #$18 : STX $19
    0xA2,0x1B, 0x86,0x18,                                                           //   LDX #$1B : STX $18
    0x60                                                                            //   RTS
};

// *******************************************************************************************
//
//      The version on the start up screen, so a ROM with these fixes can be told from
//      Commodore's : V0.9B.911210 becomes V0.9C.261211 (the date of the fixes, as yymmdd).
//
// *******************************************************************************************

static const uint8_t versionOld[] = { 'V','0','.','9','B','.','9','1','1','2','1','0' };
static const uint8_t versionNew[] = { 'V','0','.','9','C','.','2','6','1','2','1','1' };

#define BASIC(a)    (0x12000 + (a) - 0x2000)                                        // BASIC, at $2000-$BFFF
#define DOS(a)      ((a) - 0x8000)                                                  // DOS, at $8000-$BFFF
#define INTERFACE(a) (0x0C000 + (a) - 0xC000)                                       // ROM $2C000, at $C000

static const PATCH patches[] = {
    { "ELSE BEGIN (code)",BASIC(0x7FFA),6,elseCodeOld,elseCodeNew },
    { "ELSE BEGIN",BASIC(0x368E),3,elseJumpOld,elseJumpNew },
    { "RUN \"NAME\"",BASIC(0x3DF3),3,runOld,runNew },
    { "APPEND (code)",INTERFACE(0xC376),sizeof(appendCodeNew),unused,appendCodeNew },
    { "APPEND",DOS(0xB4FF),3,appendJumpOld,appendJumpNew },
    { "APPEND (one sector, code)",INTERFACE(0xC3EA),sizeof(appendOneCode),unused,appendOneCode },
    { "APPEND (one sector)",DOS(0xB4FB),3,appendOneOld,appendOneNew },
    { "CONCAT (code)",INTERFACE(0xC3B6),sizeof(concatCodeNew),unused,concatCodeNew },
    { "CONCAT",DOS(0xA545),3,concatOld1,concatNew1 },
    { "CONCAT ",DOS(0xA579),3,concatOld2,concatNew2 },
    { "CONCAT  ",DOS(0xA681),3,concatOld3,concatNew3 },
    { "Temporary strings (code)",BASIC(0xAC28),sizeof(lastptCode),unused,lastptCode },
    { "Temporary strings",BASIC(0x20B4),4,lastptOld,lastptNew },
    { "Temporary strings ",BASIC(0x2ED1),4,lastptOld,lastptNew },
    { "Temporary strings  ",BASIC(0x354F),4,lastptOld,lastptNew },
    { "Version",0x12282,sizeof(versionNew),versionOld,versionNew },          // "BASIC 10.0   V0.9B.911210"
};

#define PATCH_COUNT (sizeof(patches) / sizeof(patches[0]))

/**
 * @brief      Fix the ROM's known bugs, if it is the ROM the fixes are for.
 *
 * @param      rom   The 128K ROM, in memory, to change.
 */
void C65PatchROM(uint8_t *rom) {
    #if C65_ROM_PATCHES
    bool ok = true;                                                                 // All, or none : they may
    for (unsigned i = 0;i < PATCH_COUNT;i++) {                                      // depend on each other.
        if (memcmp(rom + patches[i].offset,patches[i].original,patches[i].size) != 0) ok = false;
    }
    if (!ok) {
        LOG("ROM patches : not this ROM, none made");
        return;
    }
    for (unsigned i = 0;i < PATCH_COUNT;i++) {
        memcpy(rom + patches[i].offset,patches[i].patched,patches[i].size);
    }
    LOG("ROM patches : %u made",(unsigned)PATCH_COUNT);
    #endif
}

// *******************************************************************************************
//
//      The drives (components/drives) : the kernal's eight serial bus routines, in the C65's
//      kernal (at $C000 : ROM $2C000) and the C64's (ROM $2E000), become STA $D6Fn : RTS,
//      n the routine (TALK LISTEN TKSA SECOND ACPTR CIOUT UNTLK UNLSN). Each would first
//      call the C65's DOS, for its own drive, then go to the serial bus. These are not
//      bug fixes, so C65_ROM_PATCHES doesn't turn them off ; without them (another ROM)
//      there are no drives.
//
//      The C64 kernal's own serial routines, at the C64's addresses ($ED09 TALK ...),
//      become JMPs to those : C64 programs' loaders often call them directly. C65PatchC64() does the C64's.
//
// *******************************************************************************************

const uint16_t c65DriveTraps[2][8] = {
    { 0xCD74,0xCD80,0xCD8C,0xCD9B,0xCDAA,0xCDB9,0xCDC8,0xCDD7 },                   // C65 : ROM $0CD74 ...
    { 0xF7CC,0xF7D8,0xF7E4,0xF7F3,0xF802,0xF811,0xF820,0xF82F }                    // C64 : ROM $0F7CC ...
};

static const uint16_t c64Serial[8] = { 0xED09,0xED0C,0xEDC7,0xEDB9,0xEE13,0xEDDD,0xEDEF,0xEDFE };
static const uint8_t c64SerialOriginal[8][3] = {
    { 0x09,0x40,0x2C },{ 0x09,0x20,0x20 },{ 0x85,0x95,0x20 },{ 0x85,0x95,0x20 },
    { 0x78,0xA9,0x00 },{ 0x24,0x94,0x30 },{ 0x78,0x20,0x8E },{ 0xA9,0x3F,0x20 }
};

static const uint8_t driveOriginal[2][8][4] = {
    { { 0x20,0xB0,0xCC,0x22 },{ 0x20,0xB0,0xCC,0x22 },{ 0xFF,0xA2,0x09,0x20 },{ 0xFF,0xA2,0x09,0x20 },
      { 0xFF,0xA2,0x09,0x20 },{ 0xFF,0xA2,0x09,0x20 },{ 0xFF,0xA2,0x09,0x20 },{ 0xFF,0xA2,0x09,0x20 } },
    { { 0x20,0x2C,0xF7,0x22 },{ 0x20,0x2C,0xF7,0x22 },{ 0xFF,0xC0,0x09,0x20 },{ 0xFF,0xC0,0x09,0x20 },
      { 0xFF,0xC0,0x09,0x20 },{ 0xFF,0xC0,0x09,0x20 },{ 0xFF,0xC0,0x09,0x20 },{ 0xFF,0xC0,0x09,0x20 } }
};

//
//      C64 mode or C65 mode, for the 6510 (c65_machine.c). The reset vector's routine ($E4B8)
//      looks for a C64 cartridge, then starts C65 mode ; GO64 and cartridges use the C64's own
//      ($FCE2). A JSR in each goes by way of six bytes in unused space at $FB97, that write
//      to $D6F8 or $D6F9 : STA $D6Fn : JMP where the JSR went.
//
static const struct { uint16_t at;uint8_t original[3]; } modeCalls[2] = {
    { 0xE4B8,{ 0x20,0x02,0xFD } },                                                  // C65 mode
    { 0xFCF2,{ 0x20,0xA6,0xF7 } }                                                   // C64 mode
};

static void _PatchModes(uint8_t *rom) {
    for (int i = 0;i < 12;i++) {
        uint8_t b = rom[C65_MODE_CODE + i];
        if (b != rom[C65_MODE_CODE] || memcmp(rom + modeCalls[i / 6].at,modeCalls[i / 6].original,3) != 0) {
            LOG("C64 mode : not this ROM, no 6510");
            return;
        }
    }
    for (int i = 0;i < 2;i++) {
        uint16_t to = C65_MODE_CODE + i * 6;
        const uint8_t *was = modeCalls[i].original;
        const uint8_t code[6] = { 0x8D,0xF0 + C65_TRAP_C65MODE + i,0xD6,0x4C,was[1],was[2] };
        memcpy(rom + to,code,6);
        rom[modeCalls[i].at + 1] = to & 0xFF;rom[modeCalls[i].at + 2] = to >> 8;
    }
}

static bool patched = false;
static const uint16_t setUps[2] = { 0xF7A6,0xF7C1 };                                // JSR $FDA3, then the C65's part : a reset's,
                                                                                    // and RUN/STOP and RESTORE's

/**
 * @brief      Send the kernal's serial bus routines to the drives, if it is the ROM the
 *             patches are for.
 *
 * @param      rom   The 128K ROM, in memory, to change.
 *
 * @return     true if made.
 */
bool C65PatchDrives(uint8_t *rom) {
    for (int k = 0;k < 2;k++) {                                                     // (The ROM offset is the address.)
        for (int f = 0;f < 8;f++) {
            if (memcmp(rom + c65DriveTraps[k][f],driveOriginal[k][f],4) != 0 ||
                    memcmp(rom + c64Serial[f],c64SerialOriginal[f],3) != 0) {
                LOG("Drives : not this ROM, no disks");
                return false;
            }
        }
    }
    for (int f = 0;f < 8;f++) {
        uint8_t *p = rom + c65DriveTraps[0][f];
        p[0] = 0x8D;p[1] = 0xF0 + f;p[2] = 0xD6;p[3] = 0x60;                    // STA $D6Fn : RTS
    }
    _PatchModes(rom);
    patched = true;
    C65PatchC64(C64_SERIAL_C65);
    return true;
}

/**
 * @brief      What the C64 KERNAL's serial routines are, and its set up of the CIAs, in the copy of the ROM that is
 *             used.
 *
 *             C64_SERIAL_C65 is for the 4510. The other two are for C64 mode's 6510 : its set up mustn't use the
 *             4510's instructions, and the routines are caught (C64_CATCH), or are the C64's own, for a real 1541.
 */
void C65PatchC64(C64SERIAL how) {
    uint8_t *rom = c65Memory + C65_RAM_SIZE;
    if (!patched) return;
    for (int i = 0;i < 2;i++) rom[setUps[i]] = (how == C64_SERIAL_C65) ? 0x20 : 0x4C; // JMP to the C64's, for the 6510
    for (int f = 0;f < 8;f++) {
        uint8_t *own = rom + c64Serial[f],*used = rom + c65DriveTraps[1][f];
        const uint16_t to = (how == C64_SERIAL_REAL) ? c64Serial[f] : c65DriveTraps[1][f];
        const uint8_t jump[3] = { 0x4C,to & 0xFF,to >> 8 };
        const uint8_t store[4] = { 0x8D,0xF0 + f,0xD6,0x60 };                       // STA $D6Fn : RTS
        memcpy(own,(how == C64_SERIAL_REAL) ? c64SerialOriginal[f] : jump,3);
        if (how == C64_SERIAL_REAL) memcpy(used,jump,3); else memcpy(used,store,4);
        if (how == C64_SERIAL_CAUGHT) used[0] = C64_CATCH;
    }
    uint8_t *loop = rom + C64_LOAD_LOOP;                                            // LOAD's loop, for a 1541 : LDA #$FD : AND $90
    if (loop[1] == 0xFD && loop[2] == 0x25 && loop[3] == 0x90) loop[0] = (how == C64_SERIAL_REAL) ? C64_CATCH : 0xA9;
}
