// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic3.c
//      Purpose :   C65 VIC-III video chip emulation.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's (targets/c65/vic3.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later. As xemu's, it draws a scanline
//      at a time, not a cycle at a time. Sprites are drawn on each line (xemu draws them
//      over the finished frame, always in front), in front of or behind the foreground, and
//      collide with each other and the foreground. A sprite starts on the line of its Y,
//      then shows all its rows whatever its Y and enable bit do (so multiplexers work), as
//      the real chip.
//
//      A line is drawn whole, with the registers as they are at its start, and its raster
//      interrupt is raised before the CPU runs its cycles : register changes show from the
//      next line, so raster splits are clean.
//
//      The screen (640x200 and a border, 704x232) is scaled by 1.5 across and 3 down to
//      1056x696, in the middle of the display. A line is copied to the display only if it
//      has changed since the last frame.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include <string.h>
#include "vic3_module.h"
#include "display_module.h"

#define LEFT_BORDER     (32)                                                        // Screen, in 640 pixel units
#define RIGHT_BORDER    (32)
#define FIRST_LINE      (51)                                                        // The display's first line (25 rows)
#define FIRST_BADLINE   (0x30)                                                      // Rows can start from here to here
#define LAST_BADLINE    (0xF7)                                                      // (as the C64's bad lines).
#define TOP_BORDER      (16)
#define BOTTOM_BORDER   (16)
#define SCREEN_WIDTH    (640 + LEFT_BORDER + RIGHT_BORDER)
#define SCREEN_HEIGHT   (200 + TOP_BORDER + BOTTOM_BORDER)

#define OUT_WIDTH       (SCREEN_WIDTH * 3 / 2)                                      // On the display
#define OUT_HEIGHT      (SCREEN_HEIGHT * 3)
#define OUT_X           ((DSP_WIDTH - OUT_WIDTH) / 2)
#define OUT_Y           ((DSP_HEIGHT - OUT_HEIGHT) / 2)

#define BLINK_FRAMES    (25)

static VICACCESS access;
static uint8_t *memory;                                                             // RAM, then ROM (the DAT registers, the character ROM)
static uint8_t *ram;                                                                // The 128K the VIC sees : the RAM, or the expansion RAM's
static uint8_t registers[0x80];
static bool newMode;                                                                // VIC-III registers unlocked
static int scanline,compareRaster,interruptStatus;
static int blinkPhase,blinkCounter;
static uint8_t attributes;                                                          // $F0 attributes on, $00 off
static int videoCounter,videoCounterStep,rowCounter;
static int bankNumber;
static bool frameSkip;
static bool speedSkip;                                                              // Not drawn, to run flat out

static uint32_t rgbPalette[4096];                                                   // All the colours, $RRGGBB
static uint32_t vicPalette[256];                                                    // The palette registers
static uint32_t romPalette[256];                                                    // The C64 colours (and above 15, the registers)
static uint32_t *palette;                                                           // Which is in use
static uint32_t paletteChanges;                                                     // Counts writes to it (the line keys)
static uint8_t paletteNibbles[0x300];

static uint8_t *videoMatrix40,*videoMatrix80,*charGen,*bank16K,*bank32K,*bitmap320,*bitmap640;
static int bitplane320[8],bitplane640[8];                                           // Bitplane addresses : the even lines,
static int bitplane320Odd[8],bitplane640Odd[8];                                     // and the odd ones (V400)
static int *planes320,*planes640;                                                   // Those used for this line

static uint32_t line[SCREEN_WIDTH];                                                 // The line being drawn
static uint8_t foreground[SCREEN_WIDTH];                                            // Its foreground pixels (not background)
static uint32_t *pixel;
static uint8_t *fgPixel;                                                            // Moves with pixel
static uint8_t spriteSprite,spriteBackground;                                       // Collisions ($D01E, $D01F)
static uint32_t wideLine[SCREEN_WIDTH * 2];                                         // The line being drawn, H1280
static uint32_t lineHash[SCREEN_HEIGHT * 2];                                        // What is on the display (V400's odd
static bool lineValid[SCREEN_HEIGHT * 2];                                           // lines after the others)
static uint32_t lineKey[SCREEN_HEIGHT * 2];                                         // What each was drawn from (_LineKey),
static bool lineKeyed[SCREEN_HEIGHT * 2];                                           // if it was.
static uint8_t rowsWide[SCREEN_HEIGHT];                                             // Drawn H1280 (WIDE_NOW), and which of
#define WIDE_NOW    (1)                                                             // its slots (even, odd) still need the
#define WIDE_EVEN   (2)                                                             // sides cleared, after.
#define WIDE_ODD    (4)

static void (*renderer)(void);

#define COLOUR_RAM      (ram + 0x1F800)
#define IS_H640         (registers[0x31] & 0x80)
#define IS_BPM          (registers[0x31] & 0x10)
#define IS_V400         (IS_BPM && (registers[0x31] & 0x09) == 0x09)                // V400 and INT, bitplanes only
#define IS_H1280        (IS_BPM && IS_H640 && (registers[0x31] & 0x04))
#define IS_MONO         (registers[0x31] & 0x02)
#define REG_COLOUR(n)   palette[registers[n]]
#define RGB(r,g,b)      rgbPalette[((r) << 8) | ((g) << 4) | (b)]

// *******************************************************************************************
//
//                                      Interrupts
//
// *******************************************************************************************

static bool interruptLine;                                                          // The IRQ line, asserted

static void _VICCheckInterrupt(void) {
    if (interruptStatus & registers[0x1A]) interruptStatus |= 0x80; else interruptStatus &= 0x7F;
    bool now = (interruptStatus & 0x80) != 0;
    if (now != interruptLine) {
        interruptLine = now;
        access.setInterrupt(now);
    }
}

/**
 * @brief      Check the raster compare, after a line.
 */
void VICCheckRasterInterrupt(void) {
    if (scanline == compareRaster) interruptStatus |= 1;                            // Latched until $D019 is written :
                                                                                    // an interrupt not taken at once
                                                                                    // (SEI) is taken after.
    _VICCheckInterrupt();
}

// *******************************************************************************************
//
//                                      The renderers
//
// *******************************************************************************************

static inline void _Fill(uint32_t colour,int count) {
    memset(fgPixel,0,count);fgPixel += count;
    while (count--) *pixel++ = colour;
}

static void _RenderBorder(void) {
    _Fill(REG_COLOUR(0x20),SCREEN_WIDTH);
}

static void _RenderInvalid(void) {
    _Fill(rgbPalette[0],SCREEN_WIDTH);
}

//
//      Apply the hardware attributes (blink, underline, reverse, highlight) to a character's
//      colour and its pixels.
//
static inline void _Attributes(uint8_t *colour,uint8_t *pixels) {
    uint8_t c = *colour;
    if ((c & attributes) == 0) { *colour = c & 15;return; }
    if ((c & 0xF0) == 0x10) {                                                       // Only blink
        if (blinkPhase) *pixels = 0;
        c &= 15;
    } else if (!(c & 0x10) || blinkPhase) {
        if ((c & 0x80) && rowCounter == 7) *pixels = 0xFF;                          // Underline
        if (c & 0x20) *pixels ^= 0xFF;                                              // Reverse
        c = (c & 0x40) ? (0x10 | (c & 15)) : (c & 15);                              // Highlight
    } else {
        c &= 15;
    }
    *colour = c;
}

//
//      8 pixels of a byte, each W wide. Without branches (the board's CPU has no conditional
//      move) : each pixel is the background, or with the difference masked in ; the foreground
//      flags are copied from a table of each byte's.
//
static uint8_t fgExpand1[256][8],fgExpand2[256][16];                                // A byte's foreground flags, W = 1 and 2

#define PLOT8(W,data,fg,bg) { \
        uint32_t _d = (data),_b = (bg),_x = (fg) ^ _b; \
        for (int _k = 7;_k >= 0;_k--) { \
            uint32_t _c = _b ^ (_x & -((_d >> _k) & 1)); \
            for (int _w = 0;_w < (W);_w++) *pixel++ = _c; \
        } \
        memcpy(fgPixel,(W) == 1 ? fgExpand1[_d] : fgExpand2[_d],8 * (W));fgPixel += 8 * (W); \
    }

//
//      4 pixels of a byte, 2 bits each, each 2*W wide. 00 and 01 are background.
//
#define PLOT4(W,data,colours) \
    for (int _s = 6;_s >= 0;_s -= 2) { \
        int _v = ((data) >> _s) & 3;uint32_t _c = (colours)[_v]; \
        for (int _w = 0;_w < 2*(W);_w++) { *pixel++ = _c;*fgPixel++ = _v >> 1; } \
    }

#define TEXT_RENDERER(name,COLS,W,MATRIX) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*cp = COLOUR_RAM + videoCounter,*cg = charGen + rowCounter; \
    uint32_t bg = REG_COLOUR(0x21); \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t data = cg[(*vp++) << 3],colour = *cp++; \
        _Attributes(&colour,&data); \
        uint32_t fg = palette[colour]; \
        PLOT8(W,data,fg,bg); \
    } \
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER); \
}

#define ECM_RENDERER(name,COLS,W,MATRIX) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*cp = COLOUR_RAM + videoCounter,*cg = charGen + rowCounter; \
    uint32_t bg[4] = { REG_COLOUR(0x21),REG_COLOUR(0x22),REG_COLOUR(0x23),REG_COLOUR(0x24) }; \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t ch = *vp++,data = cg[(ch & 63) << 3]; \
        uint32_t fg = palette[*cp++ & 15]; \
        PLOT8(W,data,fg,bg[ch >> 6]); \
    } \
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER); \
}

#define MCM_RENDERER(name,COLS,W,MATRIX) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*cp = COLOUR_RAM + videoCounter,*cg = charGen + rowCounter; \
    uint32_t colours[4] = { REG_COLOUR(0x21),REG_COLOUR(0x22),REG_COLOUR(0x23),0 }; \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t data = cg[(*vp++) << 3],colour = *cp++; \
        colours[3] = palette[colour & 7]; \
        if (colour & 8) { PLOT4(W,data,colours); } else { PLOT8(W,data,colours[3],colours[0]); } \
    } \
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER); \
}

#define BITMAP_RENDERER(name,COLS,W,MATRIX,BITMAP) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*bp = BITMAP + (videoCounter << 3) + rowCounter; \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t c = *vp++; \
        PLOT8(W,*bp,palette[c >> 4],palette[c & 15]); \
        bp += 8; \
    } \
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER); \
}

#define MCMBITMAP_RENDERER(name,COLS,W,MATRIX,BITMAP) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*bp = BITMAP + (videoCounter << 3) + rowCounter,*cp = COLOUR_RAM + videoCounter; \
    uint32_t colours[4]; \
    colours[0] = REG_COLOUR(0x21); \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t c = *vp++; \
        colours[1] = palette[c >> 4];colours[2] = palette[c & 15];colours[3] = palette[*cp++ & 15]; \
        PLOT4(W,*bp,colours); \
        bp += 8; \
    } \
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER); \
}

#define BITPLANE_RENDERER(name,COLS,W,ADDRESSES,ENABLE) \
static void name(void) { \
    uint8_t *bp = ram + (videoCounter << 3) + rowCounter; \
    uint8_t enable = ENABLE,complement = registers[0x3B]; \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t fetch[8]; \
        for (int p = 0;p < 8;p++) fetch[p] = bp[ADDRESSES[p]]; \
        for (int bit = 0x80;bit != 0;bit >>= 1) { \
            int index = 0; \
            for (int p = 0;p < 8;p++) if (fetch[p] & bit) index |= (1 << p); \
            index = (index & enable) ^ complement; \
            uint32_t c = palette[index]; \
            for (int w = 0;w < W;w++) { *pixel++ = c;*fgPixel++ = (index >> 2) & 1; } \
        } \
        bp += 8; \
    } \
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER); \
}

TEXT_RENDERER(_RenderText40,40,2,videoMatrix40)
TEXT_RENDERER(_RenderText80,80,1,videoMatrix80)
ECM_RENDERER(_RenderECMText40,40,2,videoMatrix40)
ECM_RENDERER(_RenderECMText80,80,1,videoMatrix80)
MCM_RENDERER(_RenderMCMText40,40,2,videoMatrix40)
MCM_RENDERER(_RenderMCMText80,80,1,videoMatrix80)
BITMAP_RENDERER(_RenderBitmap320,40,2,videoMatrix40,bitmap320)
BITMAP_RENDERER(_RenderBitmap640,80,1,videoMatrix80,bitmap640)
MCMBITMAP_RENDERER(_RenderMCMBitmap320,40,2,videoMatrix40,bitmap320)
MCMBITMAP_RENDERER(_RenderMCMBitmap640,80,1,videoMatrix80,bitmap640)
BITPLANE_RENDERER(_RenderBitplane320,40,2,planes320,registers[0x32])
BITPLANE_RENDERER(_RenderBitplane640,80,1,planes640,registers[0x32] & 15)            // (Only 4 planes, as xemu.)

/**
 * @brief      The 640 pixel bitplanes, as 1280 : each pixel is two, the first its colour
 *             (with bitplane 7 low), the second with bitplane 7 high. The palette is set so
 *             that they show different bitplanes. Drawn into wideLine.
 */
static void _RenderBitplane1280(void) {
    uint8_t *bp = ram + (videoCounter << 3) + rowCounter;
    uint8_t enable = registers[0x32] & 15,complement = registers[0x3B];
    uint32_t *wide = wideLine;
    uint32_t border = REG_COLOUR(0x20);
    for (int i = 0;i < LEFT_BORDER * 2;i++) *wide++ = border;
    memset(foreground,0,SCREEN_WIDTH);
    uint8_t *fg = foreground + LEFT_BORDER;
    for (int i = 0;i < 80;i++) {
        uint8_t fetch[4];
        for (int p = 0;p < 4;p++) fetch[p] = bp[planes640[p]];
        for (int bit = 0x80;bit != 0;bit >>= 1) {
            int index = 0;
            for (int p = 0;p < 4;p++) if (fetch[p] & bit) index |= (1 << p);
            index = (index & enable) ^ complement;
            *wide++ = palette[index & 0x7F];
            *wide++ = palette[index | 0x80];
            *fg++ = (index >> 2) & 1;
        }
        bp += 8;
    }
    for (int i = 0;i < RIGHT_BORDER * 2;i++) *wide++ = border;
}

// *******************************************************************************************
//
//                                          Sprites
//
// *******************************************************************************************

#define SPRITE_X_START  (24)
#define SPRITE_Y_START  (50)

static uint32_t spriteColour[640];                                                  // The front sprite's colour,
static uint8_t spriteFront[640];                                                    // its number,
static uint8_t spriteMask[640];                                                     // and all the sprites, at each pixel

static bool spriteOn[8];                                                            // Being shown (its DMA),
static int spriteRow[8];                                                            // the row (0-20),
static bool spriteSecond[8];                                                        // Y expanded : the row's second line

/**
 * @brief      Start the sprites whose Y is this line. Once started, a sprite shows all its
 *             21 rows (each twice, Y expanded) whatever its Y and enable bit then do : so a
 *             multiplexer can move it while it is still showing.
 */
static void _StartSprites(void) {
    int y = (scanline - 50 + SPRITE_Y_START) & 0xFF;                                // (The chip compares 8 bits.)
    for (int n = 0;n < 8;n++) {
        if (!spriteOn[n] && (registers[0x15] & (1 << n)) && registers[n * 2 + 1] == y) {
            spriteOn[n] = true;spriteRow[n] = 0;spriteSecond[n] = false;
        }
    }
}

/**
 * @brief      After a line : each sprite showing moves on a row (Y expanded, every other
 *             line), and stops after its last.
 */
static void _AdvanceSprites(void) {
    for (int n = 0;n < 8;n++) {
        if (!spriteOn[n]) continue;
        if ((registers[0x17] & (1 << n)) && !spriteSecond[n]) { spriteSecond[n] = true;continue; }
        spriteSecond[n] = false;
        if (++spriteRow[n] == 21) spriteOn[n] = false;
    }
}

static inline void _SpritePixels(int n,int x,int count,uint32_t colour) {
    for (int i = 0;i < count;i++,x++) {
        if (x < 0 || x >= 640) continue;
        if (spriteMask[x] == 0) { spriteFront[x] = n;spriteColour[x] = colour; }    // (Lower numbers are drawn first.)
        spriteMask[x] |= (1 << n);
    }
}

/**
 * @brief      Draw the sprites on a line of the 200 line display : in front of or behind
 *             the foreground (register $1B), and the collisions.
 *
 * @param[in]  y     The line, 0-199
 */
static void _RenderSprites(int y,bool wide) {
    bool showing = false;
    for (int n = 0;n < 8;n++) showing |= spriteOn[n];
    if (!showing) return;
    uint8_t *pointers,*bank;
    if (IS_BPM) {                                                                   // (As xemu : a guess.)
        pointers = ram + 0x07F8;bank = ram;
    } else {
        pointers = IS_H640 ? videoMatrix80 + 0x7F8 : videoMatrix40 + 0x3F8;
        bank = bank16K;
    }
    bool any = false;
    int left = 640,right = 0;
    for (int n = 0;n < 8;n++) {                                                     // Sprite 0 first : it is in front.
        int mask = 1 << n;
        if (!spriteOn[n]) continue;
        bool expandX = (registers[0x1D] & mask) != 0;
        int row = spriteRow[n];
        if (!any) { memset(spriteMask,0,sizeof(spriteMask));any = true; }
        uint8_t *data = bank + (pointers[n] << 6) + row * 3;
        int x = ((registers[n * 2] | ((registers[0x10] & mask) ? 0x100 : 0)) - SPRITE_X_START) * 2;
        if (x < left) left = x;
        uint32_t colours[4] = { 0,REG_COLOUR(0x25),REG_COLOUR(0x27 + n),REG_COLOUR(0x26) };
        if (registers[0x1C] & mask) {                                               // Multicolour : 2 bit pixels
            int w = expandX ? 8 : 4;
            for (int b = 0;b < 3;b++) {
                for (int s = 6;s >= 0;s -= 2) {
                    int c = (data[b] >> s) & 3;
                    if (c != 0) _SpritePixels(n,x,w,colours[c]);
                    x += w;
                }
            }
        } else {
            int w = expandX ? 4 : 2;
            for (int b = 0;b < 3;b++) {
                for (int m = 0x80;m != 0;m >>= 1) {
                    if (data[b] & m) _SpritePixels(n,x,w,colours[2]);
                    x += w;
                }
            }
        }
        if (x > right) right = x;
    }
    if (!any) return;
    if (left < 0) left = 0;
    if (right > 640) right = 640;
    uint8_t ss = 0,sb = 0;
    uint32_t *p = line + LEFT_BORDER;
    uint8_t *fg = foreground + LEFT_BORDER;
    for (int x = left;x < right;x++) {                                              // Put them on the line.
        uint8_t m = spriteMask[x];
        if (m == 0) continue;
        if (m & (m - 1)) ss |= m;                                                   // More than one : collide.
        if (fg[x]) sb |= m;                                                         // On the foreground : collide.
        if (!fg[x] || !(registers[0x1B] & (1 << spriteFront[x]))) {
            if (wide) {
                wideLine[(LEFT_BORDER + x) * 2] = wideLine[(LEFT_BORDER + x) * 2 + 1] = spriteColour[x];
            } else {
                p[x] = spriteColour[x];
            }
        }
    }
    if (ss != 0) {                                                                  // The first collision interrupts.
        if (spriteSprite == 0) interruptStatus |= 4;
        spriteSprite |= ss;
    }
    if (sb != 0) {
        if (spriteBackground == 0) interruptStatus |= 2;
        spriteBackground |= sb;
    }
    if ((ss | sb) != 0) _VICCheckInterrupt();
}

// *******************************************************************************************
//
//                                  Output to the display
//
// *******************************************************************************************

/**
 * @brief      Copy a line to the display, if it has changed : normally 2 pixels to 3
 *             across, in the middle; a wide (H1280) line 1 to 1 across the whole display,
 *             without the side borders.
 *
 * @param      source  The line : SCREEN_WIDTH pixels, or twice that if wide
 * @param[in]  wide    An H1280 line
 * @param[in]  slot    Its place in lineHash[]
 * @param[in]  row     The first display row (of OUT_HEIGHT)
 * @param[in]  rows    How many rows high
 */
uint64_t vicTimeOutput;                                                             // Microseconds in _OutputLine (the log),
uint64_t vicTimeSprites;                                                            // and drawing sprites.
static int timingScale;                                                             // Timed this frame : how many frames it
                                                                                    // stands for (0 : not timed).
void VICSetTiming(bool timed,int frames) {
    timingScale = timed ? frames : 0;
}

static void _OutputLineTimed(uint32_t *source,bool wide,int slot,int row,int rows);
static void _OutputLine(uint32_t *source,bool wide,int slot,int row,int rows) {
    if (timingScale == 0) { _OutputLineTimed(source,wide,slot,row,rows);return; }
    uint64_t t0 = COMClockMicroseconds();
    _OutputLineTimed(source,wide,slot,row,rows);
    vicTimeOutput += (COMClockMicroseconds() - t0) * timingScale;
}

static void _OutputLineTimed(uint32_t *source,bool wide,int slot,int row,int rows) {
    int count = wide ? SCREEN_WIDTH * 2 : SCREEN_WIDTH;
    if (IS_MONO) {                                                                  // No colour : grey.
        for (int i = 0;i < count;i++) {
            uint32_t c = source[i];
            uint32_t g = (((c >> 16) & 0xFF) * 77 + ((c >> 8) & 0xFF) * 150 + (c & 0xFF) * 29) >> 8;
            source[i] = g * 0x010101;
        }
    }
    uint32_t h1 = 2166136261u ^ (wide ? 1 : 0) ^ (rows << 1),h2 = 0x811C9DC5u ^ 0x5A5A; // FNV-1a, and how it is drawn :
    for (int i = 0;i < count;i += 2) {                                              // two halves (even and odd pixels),
        h1 = (h1 ^ source[i]) * 16777619u;                                          // so the multiplies overlap.
        h2 = (h2 ^ source[i+1]) * 16777619u;
    }
    uint32_t hash = h1 ^ (h2 * 0x9E3779B1u);
    if (lineValid[slot] && lineHash[slot] == hash) return;
    lineValid[slot] = true;lineHash[slot] = hash;
    uint8_t *out = DSPRowBuffer();                                                  // Built here (internal RAM), then copied
    uint8_t *start = out;                                                           // to its rows (on the board, by core 1).
    int y = row / 3;
    bool wholeWidth = wide;
    if (wide) {
        uint8_t *p = start;
        uint32_t *s = source + (SCREEN_WIDTH * 2 - DSP_WIDTH) / 2;                  // (The middle 1280.)
        for (int i = 0;i < DSP_WIDTH;i++) {
            uint32_t a = *s++;
            p[0] = a;p[1] = a >> 8;p[2] = a >> 16;
            p += 3;
        }
        rowsWide[y] = WIDE_NOW;
    } else {
        if (rowsWide[y] & WIDE_NOW) {                                               // Was wide : both slots' rows need
            rowsWide[y] = WIDE_EVEN | WIDE_ODD;                                     // the sides cleared, and redrawing.
            lineValid[y] = lineValid[SCREEN_HEIGHT + y] = false;
        }
        int sides = slot < SCREEN_HEIGHT ? WIDE_EVEN : WIDE_ODD;
        if (rowsWide[y] & sides) {                                                  // This one : black sides, and the
            rowsWide[y] &= ~sides;                                                  // whole width output.
            memset(out,0,OUT_X * DSP_BYTES_PER_PIXEL);
            memset(out + (OUT_X + OUT_WIDTH) * DSP_BYTES_PER_PIXEL,0,(DSP_WIDTH - OUT_X - OUT_WIDTH) * DSP_BYTES_PER_PIXEL);
            wholeWidth = true;
        }
        uint8_t *p = start + OUT_X * DSP_BYTES_PER_PIXEL;
        for (int i = 0;i < SCREEN_WIDTH;i += 2) {                                   // 2 pixels to 3
            uint32_t a = source[i],b = source[i+1];
            p[0] = a;p[1] = a >> 8;p[2] = a >> 16;
            p[3] = a;p[4] = a >> 8;p[5] = a >> 16;
            p[6] = b;p[7] = b >> 8;p[8] = b >> 16;
            p += 9;
        }
    }
    int width = wholeWidth ? DSP_STRIDE : OUT_WIDTH * DSP_BYTES_PER_PIXEL;
    int from = wholeWidth ? 0 : OUT_X * DSP_BYTES_PER_PIXEL;
    DSPRowOutput(out,from,width,OUT_Y + row,rows);
}

//
//      A line's key : a hash of all it is drawn from, so a line drawn from the same as last
//      frame is not drawn, or checked, again (_OutputLine hashes the pixels drawn ; this
//      reads only the bytes behind them). The mode, its registers and the memory it uses, the
//      palette, and for each column the bytes it shows. false if it has none : the bitplanes,
//      and H1280 (drawn every time, and checked after).
//
#define KEY_MIX(h,v)    (h) = ((h) ^ (uint32_t)(v)) * 16777619u

static bool _LineKey(bool border,int rows,uint32_t *key) {
    if (IS_H1280) return false;
    uint32_t h1 = 2166136261u,h2 = 0x9747B28Cu;                                     // Two halves (FNV-1a), which overlap.
    KEY_MIX(h1,(uintptr_t)palette);KEY_MIX(h2,paletteChanges);
    KEY_MIX(h1,registers[0x20] | (registers[0x31] << 8) | (rows << 16) | (border << 24));
    if (!border) {
        if (renderer == _RenderBitplane320 || renderer == _RenderBitplane640) return false;
        KEY_MIX(h2,(uintptr_t)renderer);
        KEY_MIX(h1,registers[0x11] | (registers[0x16] << 8) | (registers[0x18] << 16));
        KEY_MIX(h2,registers[0x21] | (registers[0x22] << 8) | (registers[0x23] << 16) | (registers[0x24] << 24));
        KEY_MIX(h1,videoCounter | (rowCounter << 16) | ((attributes ? 0x100 | attributes | blinkPhase : 0) << 19));
        bool h640 = IS_H640;
        int columns = h640 ? 80 : 40;
        uint8_t *vp = (h640 ? videoMatrix80 : videoMatrix40) + videoCounter;
        uint8_t *cp = COLOUR_RAM + videoCounter;
        KEY_MIX(h2,(uintptr_t)vp);
        if (renderer == _RenderBitmap320 || renderer == _RenderBitmap640 ||
                        renderer == _RenderMCMBitmap320 || renderer == _RenderMCMBitmap640) {
            uint8_t *bp = (h640 ? bitmap640 : bitmap320) + (videoCounter << 3) + rowCounter;
            KEY_MIX(h1,(uintptr_t)bp);
            for (int i = 0;i < columns;i += 2) {
                KEY_MIX(h1,vp[i] | (bp[i * 8] << 8) | (cp[i] << 16));
                KEY_MIX(h2,vp[i+1] | (bp[i * 8 + 8] << 8) | (cp[i+1] << 16));
            }
        } else if (renderer != _RenderBorder && renderer != _RenderInvalid) {      // The text modes
            uint8_t *cg = charGen + rowCounter;
            int mask = (renderer == _RenderECMText40 || renderer == _RenderECMText80) ? 63 : 255;
            KEY_MIX(h1,(uintptr_t)cg);
            for (int i = 0;i < columns;i += 2) {
                KEY_MIX(h1,vp[i] | (cp[i] << 8) | (cg[(vp[i] & mask) << 3] << 16));
                KEY_MIX(h2,vp[i+1] | (cp[i+1] << 8) | (cg[(vp[i+1] & mask) << 3] << 16));
            }
        }
    }
    *key = h1 ^ (h2 * 0x9E3779B1u);
    return true;
}

//
//      true if a line is drawn from the same as it was, and is still on the display : it need
//      not be drawn. Else, remembers what it is drawn from.
//
static bool _SameLine(bool border,int slot,int rows) {
    uint32_t key;
    if (!_LineKey(border,rows,&key)) { lineKeyed[slot] = false;return false; }
    if (lineValid[slot] && lineKeyed[slot] && lineKey[slot] == key) return true;
    lineKeyed[slot] = true;lineKey[slot] = key;
    return false;
}

static bool _SpritesShowing(void) {
    for (int n = 0;n < 8;n++) if (spriteOn[n]) return true;
    return false;
}

//
//      Draw a line of the display : the renderer, then the sprites. Not if it is drawn from
//      the same as it was (and has no sprites : they are drawn, and collide, every time).
//
static void _DrawLine(int y,int slot,int row,int rows) {
    if (_SpritesShowing()) {
        lineKeyed[slot] = false;
    } else if (_SameLine(false,slot,rows)) {
        return;
    }
    pixel = line;fgPixel = foreground;
    bool wide = IS_H1280;
    if (wide) _RenderBitplane1280(); else renderer();
    uint64_t t0 = timingScale ? COMClockMicroseconds() : 0;
    _RenderSprites(y,wide);
    if (timingScale) vicTimeSprites += (COMClockMicroseconds() - t0) * timingScale;
    _OutputLine(wide ? wideLine : line,wide,slot,row,rows);
}

/**
 * @brief      Move on to the next line, raise its raster interrupt, and draw it (or skip
 *             it), before the CPU runs its cycles : so it is drawn with the registers as they
 *             are at its start, and the CPU sees it in $D012 while it runs.
 *
 * @return     true at the start of a frame.
 */
static bool firstLine = true;                                                       // (After a reset : line 0.)

bool VICRenderScanline(void) {
    bool endFrame = false;
    if (!firstLine && ++scanline == VIC_LINES_PER_FRAME) {                          // End of the frame
        scanline = 0;videoCounter = 0;rowCounter = 0;
        if (blinkCounter) {
            blinkCounter--;
        } else {
            blinkCounter = BLINK_FRAMES;blinkPhase = !blinkPhase;
        }
        endFrame = true;
    }
    firstLine = false;
    VICCheckRasterInterrupt();                                                      // Its interrupt, before its cycles.
    _StartSprites();
    bool counting = scanline >= FIRST_BADLINE && scanline <= LAST_BADLINE;          // Rows start where the line's low
    if (counting && (scanline & 7) == (registers[0x11] & 7)) rowCounter = 0;        // 3 bits are YSCROLL, as the C64's.
    if (scanline >= 50 - TOP_BORDER && scanline < 250 + BOTTOM_BORDER) {
        int y = scanline - (50 - TOP_BORDER);
        bool display = scanline >= FIRST_LINE && scanline < FIRST_LINE + 200;
        if (!frameSkip && !speedSkip) {
            if (!display && IS_H1280) {                                             // (As wide as the lines.)
                for (int i = 0;i < SCREEN_WIDTH * 2;i++) wideLine[i] = REG_COLOUR(0x20);
                _OutputLine(wideLine,true,y,y * 3,3);
                lineKeyed[y] = false;
            } else if (!display) {
                if (!_SameLine(true,y,3)) {
                    pixel = line;fgPixel = foreground;
                    _RenderBorder();
                    _OutputLine(line,false,y,y * 3,3);
                }
            } else if (IS_V400) {                                                   // 400 lines : the even one, 2 rows
                planes320 = bitplane320;planes640 = bitplane640;                    // high, then the odd one, 1 row.
                _DrawLine(scanline - 50,y,y * 3,2);
                planes320 = bitplane320Odd;planes640 = bitplane640Odd;
                _DrawLine(scanline - 50,SCREEN_HEIGHT + y,y * 3 + 2,1);
            } else {
                planes320 = bitplane320;planes640 = bitplane640;
                _DrawLine(scanline - 50,y,y * 3,3);
                lineValid[SCREEN_HEIGHT + y] = false;                               // (Its odd line is gone.)
            }
        }
    }
    if (scanline >= FIRST_BADLINE && scanline < FIRST_LINE + 200) {                 // (The last row starts by LAST_BADLINE,
        if (rowCounter == 7) {                                                      // but goes on to the display's end.)
            rowCounter = 0;videoCounter += videoCounterStep;
        } else {
            rowCounter++;
        }
    }
    _AdvanceSprites();
    return endFrame;
}

/**
 * @brief      The text screen.
 *
 * @param      chars    Set to its characters (screen codes)
 * @param      columns  Set to 40 or 80
 * @param      rows     Set to 25
 *
 * @return     false if it is not a text mode (bitmap or bitplanes).
 */
bool VICGetTextScreen(uint8_t **chars,int *columns,int *rows) {
    if (IS_BPM || (registers[0x11] & 0x20)) return false;
    *columns = IS_H640 ? 80 : 40;*rows = 25;
    *chars = IS_H640 ? videoMatrix80 : videoMatrix40;
    return true;
}

/**
 * @brief      Don't draw this frame, to save time (flat out). The display is left as it
 *             is, so only lines that change are drawn after.
 */
void VICSkipDrawing(bool skip) {
    speedSkip = skip;
}

/**
 * @brief      Don't draw, or do (the debugger is showing). Turning it off redraws
 *             everything.
 */
void VICSetFrameSkip(bool skip) {
    if (frameSkip && !skip) memset(lineValid,0,sizeof(lineValid));
    frameSkip = skip;
}

// *******************************************************************************************
//
//                                  Mode and memory selection
//
// *******************************************************************************************

static void _SelectRenderer(void) {
    if (!IS_H640) {
        videoCounter &= 1023;videoCounterStep = 40;
    } else {
        videoCounterStep = 80;
    }
    if (!(registers[0x11] & 0x10)) { renderer = _RenderBorder;return; }             // Display off
    if (IS_BPM) { renderer = IS_H640 ? _RenderBitplane640 : _RenderBitplane320;return; }
    switch (((registers[0x11] & 0x60) | (registers[0x16] & 0x10)) >> 4) {          // ECM BMM MCM
        case 0:     renderer = IS_H640 ? _RenderText80 : _RenderText40;break;
        case 1:     renderer = IS_H640 ? _RenderMCMText80 : _RenderMCMText40;break;
        case 2:     renderer = IS_H640 ? _RenderBitmap640 : _RenderBitmap320;break;
        case 3:     renderer = IS_H640 ? _RenderMCMBitmap640 : _RenderMCMBitmap320;break;
        case 4:     renderer = IS_H640 ? _RenderECMText80 : _RenderECMText40;break;
        default:    renderer = _RenderInvalid;break;
    }
}

static void _SelectCharGen(void) {
    if (!(bankNumber & 1) && (registers[0x18] & 0x0C) == 4) {                       // The character ROM,
        if (registers[0x30] & 64)                                                   // the C65's,
            charGen = memory + 0x29000 + ((registers[0x18] & 0x0E) << 10) - 0x1000;
        else                                                                        // or the C64's.
            charGen = memory + 0x2D000 + ((registers[0x18] & 0x0E) << 10) - 0x1000;
    } else {
        charGen = bank16K + ((registers[0x18] & 0x0E) << 10);
    }
}

static void _SelectMemory(void) {
    videoMatrix40 = bank16K + ((registers[0x18] & 0xF0) << 6);
    videoMatrix80 = bank16K + ((registers[0x18] & 0xE0) << 6);
    _SelectCharGen();
    bitmap320 = bank16K + ((registers[0x18] & 8) << 10);
    bitmap640 = bank32K + ((registers[0x18] & 8) << 11);
}

/**
 * @brief      Select the VIC-II 16K bank, as CIA2 does.
 *
 * @param[in]  bank  0-3, 0 the lowest.
 */
void VICSelectBank(int bank) {
    bank &= 3;
    if (bank == bankNumber) return;
    bankNumber = bank;
    bank16K = ram + (bank << 14);
    bank32K = ram + ((bank << 14) & 0x8000);
    _SelectMemory();
}

/**
 * @brief      Select the 128K the VIC sees in place of the RAM ($00000-$1FFFF, colour RAM
 *             included) : the RAM expansion controller's VIC bits. The ROM, and the DAT
 *             registers, still see the RAM. From the next line drawn.
 *
 * @param      seen  The 128K, or NULL for the RAM
 */
void VICSelectRAM(uint8_t *seen) {
    if (seen == NULL) seen = memory;
    if (seen == ram) return;
    ram = seen;
    int bank = bankNumber;
    bankNumber = -1;
    VICSelectBank(bank);
}

//
//      Address of the bitplane data the "DAT" registers ($40-$47) reach.
//
static int _DATAddress(int plane) {
    int x = registers[0x3C];
    int y = registers[0x3D] + ((x << 1) & 0x100);
    x &= 0x7F;
    bool odd = false;
    if (IS_V400) { odd = (y & 1) != 0;y >>= 1; }                                    // 400 lines : odd lines, odd addresses
    int base = IS_H640 ? (odd ? bitplane640Odd : bitplane640)[plane] : (odd ? bitplane320Odd : bitplane320)[plane];
    return (x << 3) + (y & 7) + base + (y >> 3) * (IS_H640 ? 640 : 320);
}

// *******************************************************************************************
//
//                                      Registers
//
// *******************************************************************************************

/**
 * @brief      Write a register.
 *
 * @param[in]  reg   $00-$7F
 * @param[in]  data  The value
 */
void VICWrite(int reg,uint8_t data) {
    reg &= 0x7F;
    if (reg == 0x2F) {                                                              // Writing $A5,$96 unlocks the VIC-III.
        if (!newMode && data == 0x96 && registers[0x2F] == 0xA5) newMode = true;
        else if (newMode) newMode = false;
    }
    if (!newMode && reg > 0x2F) return;
    switch (reg) {
        case 0x11:
            registers[0x11] = data;
            _SelectRenderer();
            compareRaster = (compareRaster & 0xFF) | ((data & 0x80) << 1);
            break;
        case 0x12:
            compareRaster = (compareRaster & 0xFF00) | data;
            break;
        case 0x16:
            registers[0x16] = data;_SelectRenderer();
            break;
        case 0x18:
            registers[0x18] = data;_SelectMemory();
            break;
        case 0x19:                                                                  // Acknowledge
            interruptStatus = interruptStatus & ~data & 15;
            _VICCheckInterrupt();
            break;
        case 0x1A:
            data &= 15;
            break;
        case 0x30: {
            bool remap = (data & 0xB8) != (registers[0x30] & 0xB8);
            registers[0x30] = data;
            if (remap) access.romMappingChanged();
            _SelectCharGen();
            palette = (data & 4) ? vicPalette : romPalette;
            break;
        }
        case 0x31:
            registers[0x31] = data;
            attributes = (data & 32) ? 0xF0 : 0x00;
            _SelectRenderer();
            access.speedChanged((data & 64) != 0);
            break;
        case 0x33:case 0x34:case 0x35:case 0x36:case 0x37:case 0x38:case 0x39:case 0x3A:
            bitplane320[reg - 0x33] = ((data & 14) << 12) + ((reg & 1) ? 0 : 0x10000);
            bitplane640[reg - 0x33] = ((data & 12) << 12) + ((reg & 1) ? 0 : 0x10000);
            bitplane320Odd[reg - 0x33] = ((data & 0xE0) << 8) + ((reg & 1) ? 0 : 0x10000);
            bitplane640Odd[reg - 0x33] = ((data & 0xC0) << 8) + ((reg & 1) ? 0 : 0x10000);
            break;
        case 0x40:case 0x41:case 0x42:case 0x43:case 0x44:case 0x45:case 0x46:case 0x47: {
            int a = _DATAddress(reg - 0x40);
            if (a < 0x20000) memory[a] = data;                                      // (Not the ROM.)
            break;
        }
        default:
            if (reg >= 0x20 && reg < 0x2F) data &= 15;
            break;
    }
    registers[reg] = data;
    if (reg == 0x1A) _VICCheckInterrupt();                                          // A flag already set interrupts now.
}

/**
 * @brief      Read a register.
 *
 * @param[in]  reg   $00-$7F
 */
uint8_t VICRead(int reg) {
    reg &= 0x7F;
    if (!newMode && reg > 0x2F) return 0xFF;
    switch (reg) {
        case 0x11:  return (registers[0x11] & 0x7F) | ((scanline >> 1) & 0x80);
        case 0x12:  return scanline & 0xFF;
        case 0x16:  return registers[0x16] | 0xC0;
        case 0x18:  return registers[0x18] | 1;
        case 0x19:  return interruptStatus | 0x70;
        case 0x1A:  return registers[0x1A] | 0xF0;
        case 0x1E:  { uint8_t c = spriteSprite;spriteSprite = 0;return c; }         // Collisions : cleared by reading
        case 0x1F:  { uint8_t c = spriteBackground;spriteBackground = 0;return c; }
        case 0x40:case 0x41:case 0x42:case 0x43:case 0x44:case 0x45:case 0x46:case 0x47:
            return memory[_DATAddress(reg - 0x40)];
        default:
            return registers[reg] | ((reg >= 0x20 && reg < 0x2F) ? 0xF0 : 0);
    }
}

/**
 * @brief      Write a palette register ($D100-$D3FF).
 *
 * @param[in]  index  $000-$0FF red, $100-$1FF green, $200-$2FF blue
 * @param[in]  data   The nibble
 */
void VICWritePalette(int index,uint8_t data) {
    paletteNibbles[index] = data & 15;
    int n = index & 0xFF;
    vicPalette[n] = RGB(paletteNibbles[n],paletteNibbles[n | 0x100],paletteNibbles[n | 0x200]);
    paletteChanges++;
    if (n & 0xF0) romPalette[n] = vicPalette[n];                                    // The ROM palette has only 16.
}

bool VICIsNewMode(void) {
    return newMode;
}

uint8_t VICRegister(int reg) {
    return registers[reg & 0x7F];
}

// *******************************************************************************************
//
//                                      Set up
//
// *******************************************************************************************

/**
 * @brief      Set up the VIC-III.
 *
 * @param[in]  acc   What it needs from the machine
 * @param      mem   The memory : RAM $00000-$1FFFF (colour RAM at $1F800), ROM $20000-$3FFFF
 */
void VICInitialise(const VICACCESS *acc,uint8_t *mem) {
    access = *acc;
    memory = mem;
    for (int i = 0;i < 4096;i++) {
        rgbPalette[i] = (((i >> 8) & 15) * 17 << 16) | (((i >> 4) & 15) * 17 << 8) | ((i & 15) * 17);
    }
    for (int b = 0;b < 256;b++) {                                                   // A byte's foreground flags.
        for (int k = 0;k < 8;k++) {
            uint8_t f = (b >> (7 - k)) & 1;
            fgExpand1[b][k] = f;fgExpand2[b][k * 2] = fgExpand2[b][k * 2 + 1] = f;
        }
    }
    VICReset();
}

/**
 * @brief      Reset : registers and palette cleared, the C64 colours.
 */
void VICReset(void) {
    static const uint16_t c64Colours[16] = {
        0x000,0xFFF,0xF00,0x0FF,0xF0F,0x0F0,0x00F,0xFF0,
        0xF60,0xA40,0xF77,0x555,0x888,0x9F9,0x99F,0xBBB
    };
    newMode = false;
    blinkCounter = 0;blinkPhase = 0;
    attributes = 0;interruptStatus = 0;interruptLine = false;
    spriteSprite = spriteBackground = 0;
    memset(spriteOn,0,sizeof(spriteOn));
    scanline = 0;compareRaster = 0;firstLine = true;
    videoCounter = 0;rowCounter = 0;
    memset(registers,0,sizeof(registers));
    memset(paletteNibbles,0,sizeof(paletteNibbles));
    for (int i = 0;i < 256;i++) romPalette[i] = vicPalette[i] = rgbPalette[0];
    for (int i = 0;i < 16;i++) romPalette[i] = rgbPalette[c64Colours[i]];
    palette = romPalette;
    for (int i = 0;i < 8;i++) {
        bitplane320[i] = bitplane640[i] = bitplane320Odd[i] = bitplane640Odd[i] = (i & 1) ? 0x10000 : 0;
    }
    planes320 = bitplane320;planes640 = bitplane640;
    bankNumber = -1;ram = memory;
    VICSelectBank(0);
    _SelectRenderer();
    memset(lineValid,0,sizeof(lineValid));
}
