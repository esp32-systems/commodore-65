// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic_module.h
//      Purpose :   The VIC-IIe (8566, PAL).
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      vic.c, on core 0, has the registers, raster and interrupts, and copies all that a line shows into
//      a VICLINE : what the chip fetches in it, and the registers, with what was changed in the middle.
//      vic_draw.c makes pixels of those, on core 1, and looks at nothing else.
//

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define VIC_WIDTH       (384)                                                       // What is drawn : 32 of border, 320, 32
#define VIC_HEIGHT      (240)
#define VIC_TOP         (31)                                                        // The first line drawn
#define VIC_CHANGES     (48)

typedef struct {
    int16_t line;
    uint8_t reg[0x31];                                                              // As the line starts
    uint8_t display;                                                                // Not idle
    uint8_t border;                                                                 // Above or below the picture
    uint8_t spritesOn;                                                              // A bit for each on this line
    uint8_t matrix[40],colour[40],graphics[40];
    uint8_t sprite[8][3];
    uint8_t changes;                                                                // (Last, as only those used are copied)
    struct { int16_t x;uint8_t reg,value; } change[VIC_CHANGES];
} VICLINE;

typedef struct {
    uint8_t reg[0x40];
    int raster,compare;
    int cycles,ends;                                                                // In a line, and when VICEndLine is due
    int lines;                                                                      // In a frame
    uint8_t flags;                                                                  // $D019
    bool interrupt;
    const uint8_t *memory;                                                          // The 16K it sees
    const uint8_t *characters;                                                      // What is at $1000 instead, or NULL
    const uint8_t *cartridge;                                                       // What is at $3000 instead, or NULL (an Ultimax's)
    const uint8_t *colour;                                                          // Colour RAM
    uint8_t spriteSprite,spriteBackground;                                          // Collisions
    uint8_t bus;                                                                    // What the CPU is reading as $D011 changes : its next opcode
    int wantCollisions;                                                             // Frames left of looking for them
    VICLINE *now;                                                                   // This line's
} VIC;

extern VIC vic;

void VICReset(void);
uint8_t VICRead(int reg);
void VICWrite(int reg,uint8_t d,int cycle);                                         // cycle is where in the line, 0-62
void VICStartLine(int line);
void VICLightPen(bool low,int cycle);                                               // Its pin, which is also port 1's fire button
void VICFetch(void);                                                                // At cycle 17
void VICEndLine(void);                                                              // At cycle 55 : the next line's sprites
bool VICIsBad(int line);                                                            // Will this line be, or the next ?
uint8_t VICSpritesNext(bool isNext);                                                // Which will be fetched at the end of the line, or the next
uint8_t VICBus(int cycle);                                                          // What it has just fetched
void VICSetInterrupt(bool on);                                                      // The machine has this.

void VICDraw(const VICLINE *l,uint32_t *to,bool *open);                             // VIC_WIDTH pixels, $RRGGBB
void VICCollide(const VICLINE *l,uint8_t *sprites,uint8_t *background);
extern const uint32_t vicColours[16];                                               // $RRGGBB
