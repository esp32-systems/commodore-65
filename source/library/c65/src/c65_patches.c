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
//      described in documents/rompatch.md, with where they were found.
//
//      C65_ROM_PATCHES 0 (c65_module.h) turns them off : the ROM as Commodore left it.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "c65_module_local.h"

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
static const uint8_t appendCodeNew[] = {
    0xD7,0x10, 0xF7,0x10, 0xA9,0x00, 0x8D,0xC4,0x01, 0x8D,0xC5,0x01,
    0x20,0xC9,0x8B, 0x57,0x10, 0x77,0x10,
    0xAD,0x16,0x01, 0x0A, 0xAA, 0xBD,0xAF,0x1F, 0x85,0x02, 0xBD,0xB0,0x1F, 0x85,0x03,
    0x20,0xD3,0x89, 0x8D,0x16,0x01, 0x20,0x0C,0x9E, 0x20,0x21,0x99,
    0xA6,0x04, 0xAD,0xC4,0x01, 0x95,0x69, 0xAD,0xC5,0x01, 0x95,0x75,
    0x20,0x1D,0x94, 0x4C,0x09,0xB5
};
static const uint8_t unused[sizeof(appendCodeNew)] = {                              // $C376 : (unused, $FF)
    [0 ... sizeof(appendCodeNew)-1] = 0xFF
};

#define BASIC(a)    (0x12000 + (a) - 0x2000)                                        // BASIC, at $2000-$7FFF
#define DOS(a)      ((a) - 0x8000)                                                  // DOS, at $8000-$BFFF
#define INTERFACE(a) (0x0C000 + (a) - 0xC000)                                       // ROM $2C000, at $C000

static const PATCH patches[] = {
    { "ELSE BEGIN (code)",BASIC(0x7FFA),6,elseCodeOld,elseCodeNew },
    { "ELSE BEGIN",BASIC(0x368E),3,elseJumpOld,elseJumpNew },
    { "RUN \"NAME\"",BASIC(0x3DF3),3,runOld,runNew },
    { "APPEND (code)",INTERFACE(0xC376),sizeof(appendCodeNew),unused,appendCodeNew },
    { "APPEND",DOS(0xB4FF),3,appendJumpOld,appendJumpNew },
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
