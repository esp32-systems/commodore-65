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
#include "vic3_module_local.h"

#define FIRST_LINE      (51)                                                        // The display's first line (25 rows)
#define FIRST_BADLINE   (0x30)                                                      // Rows can start from here to here
#define LAST_BADLINE    (0xF7)                                                      // (as the C64's bad lines).
#define BLINK_FRAMES    (25)
#define DISPLAY_WIDTH   (SCREEN_WIDTH - LEFT_BORDER - RIGHT_BORDER)

static VIC3ACCESS access;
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

static uint32_t *line;                                                              // The line being drawn (a buffer from
                                                                                    // VIC3OutputBuffer())
static uint8_t foreground[SCREEN_WIDTH] __attribute__((aligned(4)));               // Its foreground pixels (not background)
static uint32_t *pixel;
static uint8_t *fgPixel;                                                            // Moves with pixel
static int collisionFrames;                                                         // Frames left of looking for them, when
                                                                                    // not drawing (_CollideLine)
static uint8_t spriteSprite,spriteBackground;                                       // Collisions ($D01E, $D01F)
static uint32_t *wideLine;                                                          // The same, H1280 (twice as long)
static bool lineValid[SCREEN_HEIGHT * 2];                                           // The display has it, or will when what is
                                                                                    // queued is done (V400's odd lines after
                                                                                    // the others).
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
void VIC3CheckRasterInterrupt(void) {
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
static uint8_t fgExpand1[256][8] __attribute__((aligned(4)));                       // A byte's bits, a byte each (its
static uint8_t fgExpand2[256][16];                                                  // foreground flags), W = 1 and 2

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

//
//      The sides of a line. The C64's modes are moved right by XSCROLL ($D016 bits 0-2), with
//      background to the left ; what goes past the right is covered by the border. Not in 80
//      columns, where the ROM leaves it at 1, nor the bitplanes.
//
static inline void _LeftSide(bool scrolls) {
    _Fill(REG_COLOUR(0x20),LEFT_BORDER);
    if (scrolls) _Fill(REG_COLOUR(0x21),(registers[0x16] & 7) * 2);
}

static inline void _RightSide(void) {
    pixel = line + LEFT_BORDER + DISPLAY_WIDTH;fgPixel = foreground + LEFT_BORDER + DISPLAY_WIDTH;
    _Fill(REG_COLOUR(0x20),RIGHT_BORDER);
}

#define TEXT_RENDERER(name,COLS,W,MATRIX) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*cp = COLOUR_RAM + videoCounter,*cg = charGen + rowCounter; \
    uint32_t bg = REG_COLOUR(0x21); \
    _LeftSide((COLS) == 40); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t data = cg[(*vp++) << 3],colour = *cp++; \
        _Attributes(&colour,&data); \
        uint32_t fg = palette[colour]; \
        PLOT8(W,data,fg,bg); \
    } \
    _RightSide(); \
}

#define ECM_RENDERER(name,COLS,W,MATRIX) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*cp = COLOUR_RAM + videoCounter,*cg = charGen + rowCounter; \
    uint32_t bg[4] = { REG_COLOUR(0x21),REG_COLOUR(0x22),REG_COLOUR(0x23),REG_COLOUR(0x24) }; \
    _LeftSide((COLS) == 40); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t ch = *vp++,data = cg[(ch & 63) << 3]; \
        uint32_t fg = palette[*cp++ & 15]; \
        PLOT8(W,data,fg,bg[ch >> 6]); \
    } \
    _RightSide(); \
}

#define MCM_RENDERER(name,COLS,W,MATRIX) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*cp = COLOUR_RAM + videoCounter,*cg = charGen + rowCounter; \
    uint32_t colours[4] = { REG_COLOUR(0x21),REG_COLOUR(0x22),REG_COLOUR(0x23),0 }; \
    _LeftSide((COLS) == 40); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t data = cg[(*vp++) << 3],colour = *cp++; \
        colours[3] = palette[colour & 7]; \
        if (colour & 8) { PLOT4(W,data,colours); } else { PLOT8(W,data,colours[3],colours[0]); } \
    } \
    _RightSide(); \
}

#define BITMAP_RENDERER(name,COLS,W,MATRIX,BITMAP) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*bp = BITMAP + (videoCounter << 3) + rowCounter; \
    _LeftSide((COLS) == 40); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t c = *vp++; \
        PLOT8(W,*bp,palette[c >> 4],palette[c & 15]); \
        bp += 8; \
    } \
    _RightSide(); \
}

#define MCMBITMAP_RENDERER(name,COLS,W,MATRIX,BITMAP) \
static void name(void) { \
    uint8_t *vp = MATRIX + videoCounter,*bp = BITMAP + (videoCounter << 3) + rowCounter,*cp = COLOUR_RAM + videoCounter; \
    uint32_t colours[4]; \
    colours[0] = REG_COLOUR(0x21); \
    _LeftSide((COLS) == 40); \
    for (int i = 0;i < COLS;i++) { \
        uint8_t c = *vp++; \
        colours[1] = palette[c >> 4];colours[2] = palette[c & 15];colours[3] = palette[*cp++ & 15]; \
        PLOT4(W,*bp,colours); \
        bp += 8; \
    } \
    _RightSide(); \
}

//
//      The bitplanes, 8 pixels at a time : fgExpand1 has a byte's 8 bits as 8 bytes, which are
//      two words, so each plane's are shifted to its place and ORed in, and the two words are
//      then the 8 pixels' colour numbers. Disabled planes are not read. The foreground is
//      plane 2.
//
typedef struct {
    int count;                                                                      // Planes enabled :
    int address[8],shift[8];                                                        // where each is, and its bit,
    uint32_t complement;                                                            // Register $3B, for 4 pixels
    int fgAddress;                                                                  // Plane 2 (if enabled),
    uint8_t fgEnable,fgComplement;                                                  // $FF or 0
} PLANES;

static void _GetPlanes(PLANES *s,int *addresses,uint8_t enable) {
    s->count = 0;
    for (int p = 0;p < 8;p++) {
        if (enable & (1 << p)) { s->address[s->count] = addresses[p];s->shift[s->count++] = p; }
    }
    s->complement = registers[0x3B] * 0x01010101u;
    s->fgEnable = (enable & 4) ? 0xFF : 0;
    s->fgAddress = s->fgEnable ? addresses[2] : 0;
    s->fgComplement = (registers[0x3B] & 4) ? 0xFF : 0;
}

static inline uint8_t _FetchPlanes(const PLANES *s,const uint8_t *bp,uint32_t *first,uint32_t *second) {
    uint32_t a = 0,b = 0;
    for (int p = 0;p < s->count;p++) {
        const uint32_t *bits = (const uint32_t *)fgExpand1[bp[s->address[p]]];
        a |= bits[0] << s->shift[p];b |= bits[1] << s->shift[p];
    }
    *first = a ^ s->complement;*second = b ^ s->complement;
    return (bp[s->fgAddress] & s->fgEnable) ^ s->fgComplement;                      // The foreground's 8 bits
}

#define PLOT_INDEX4(W,index) \
    for (int _k = 0;_k < 32;_k += 8) { \
        uint32_t _c = colours[((index) >> _k) & 0xFF]; \
        for (int _w = 0;_w < (W);_w++) *out++ = _c; \
    }

#define BITPLANE_RENDERER(name,COLS,W,ADDRESSES,ENABLE) \
static void name(void) { \
    uint8_t *bp = ram + (videoCounter << 3) + rowCounter; \
    PLANES planes;_GetPlanes(&planes,ADDRESSES,ENABLE); \
    _Fill(REG_COLOUR(0x20),LEFT_BORDER); \
    const uint32_t *colours = palette; \
    uint32_t *out = pixel; \
    uint8_t *fg = fgPixel; \
    for (int i = 0;i < COLS;i++) { \
        uint32_t first,second; \
        uint8_t f = _FetchPlanes(&planes,bp,&first,&second); \
        PLOT_INDEX4(W,first);PLOT_INDEX4(W,second); \
        memcpy(fg,(W) == 1 ? fgExpand1[f] : fgExpand2[f],8 * (W));fg += 8 * (W); \
        bp += 8; \
    } \
    pixel = out;fgPixel = fg; \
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
 *             that they show different bitplanes. Drawn into wideLine, but not its side
 *             borders, as they are off the display.
 *
 *             A byte of each of the 4 planes is 8 pixels. If each is $00 or $FF they are all
 *             the same colour, which is common, and quicker.
 */
static void _RenderBitplane1280(void) {
    const uint8_t *bp = ram + (videoCounter << 3) + rowCounter,*plane[4];
    uint32_t enable = 0,complement = 0;                                             // $FF or 0 in each plane's byte
    for (int p = 0;p < 4;p++) {
        plane[p] = bp;
        if (registers[0x32] & (1 << p)) { plane[p] += planes640[p];enable |= 0xFFu << (p * 8); }
        if (registers[0x3B] & (1 << p)) complement |= 0xFFu << (p * 8);
    }
    const uint32_t *low = palette + (registers[0x3B] & 0x70),*high = low + 0x80;    // (Planes 4 to 6 are only complemented.)
    uint32_t *wide = wideLine + LEFT_BORDER * 2;
    memset(foreground,0,LEFT_BORDER);memset(foreground + LEFT_BORDER + 640,0,RIGHT_BORDER);
    uint32_t *fg = (uint32_t *)(foreground + LEFT_BORDER);
    for (int i = 0;i < 640;i += 8) {
        const uint32_t planes = ((plane[0][i] | (plane[1][i] << 8) | (plane[2][i] << 16) | ((uint32_t)plane[3][i] << 24)) & enable) ^ complement;
        const uint32_t ones = planes & 0x01010101;
        if (planes == (ones << 8) - ones) {                                         // Each is $00 or $FF.
            const int n = (ones | (ones >> 7) | (ones >> 14) | (ones >> 21)) & 15;
            const uint32_t first = low[n],second = high[n];
            wide[0] = first;wide[1] = second;wide[2] = first;wide[3] = second;
            wide[4] = first;wide[5] = second;wide[6] = first;wide[7] = second;
            wide[8] = first;wide[9] = second;wide[10] = first;wide[11] = second;
            wide[12] = first;wide[13] = second;wide[14] = first;wide[15] = second;
            wide += 16;
            fg[0] = fg[1] = (planes & 0x10000) ? 0x01010101 : 0;
        } else {
            const uint32_t *bits0 = (const uint32_t *)fgExpand1[planes & 0xFF],*bits1 = (const uint32_t *)fgExpand1[(planes >> 8) & 0xFF];
            const uint32_t *bits2 = (const uint32_t *)fgExpand1[(planes >> 16) & 0xFF],*bits3 = (const uint32_t *)fgExpand1[planes >> 24];
            for (int h = 0;h < 2;h++) {
                uint32_t n = bits0[h] | (bits1[h] << 1) | (bits2[h] << 2) | (bits3[h] << 3);
                for (int k = 0;k < 4;k++) {
                    wide[0] = low[n & 15];wide[1] = high[n & 15];
                    wide += 2;n >>= 8;
                }
                fg[h] = bits2[h];
            }
        }
        fg += 2;
    }
}

// *******************************************************************************************
//
//                                          Sprites
//
// *******************************************************************************************

#define SPRITE_X_START  (24)
#define SPRITE_Y_START  (50)

//
//      What the sprites show on a line, before it is known what is behind them. Sprites' pixels
//      are 2 of the 640 (or more), and start on an even one, so these are 320 across.
//
#define SPRITE_WIDTH    (320)
#define SPRITE_MULTI    (0x200)                                                     // SPRITEDRAWN.place : its X, and these
#define SPRITE_WIDE     (0x400)
#define SPRITE_BEHIND   (0x800)

static uint32_t spriteColour[SPRITE_WIDTH];                                         // The front sprite's colour,
static uint8_t spriteBehind[SPRITE_WIDTH];                                          // whether it is behind the foreground,
static uint8_t spriteMask[SPRITE_WIDTH];                                            // and all the sprites, at each pixel

typedef struct { uint32_t colour;int16_t from,to;uint8_t mask,behind; } SPRITERUN;  // Pixels next to each other, all the same
static SPRITERUN spriteRuns[SPRITE_WIDTH];
static int spriteRunCount;

typedef struct { uint32_t bits,place,colours[3]; } SPRITEDRAWN;                     // What each was worked out from : its 24
static SPRITEDRAWN spriteDrawn[8];                                                  // bits, where and how, and its colours
static uint8_t spriteTouching;                                                      // Those on another sprite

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

static inline void _SpritePixels(int x,int count,uint8_t bit,uint8_t behind,uint32_t colour) {
    do {
        uint8_t m = spriteMask[x];
        if (m == 0) {                                                               // (Lower numbers are drawn first.)
            spriteColour[x] = colour;spriteBehind[x] = behind;
        } else {
            spriteTouching |= m | bit;                                              // Two or more : they collide.
        }
        spriteMask[x++] = m | bit;
    } while (--count != 0);
}

/**
 * @brief      What a sprite shows on this line. All 0 is nothing.
 */
static inline SPRITEDRAWN _SpriteLine(int n,const uint8_t *pointers,const uint8_t *bank) {
    SPRITEDRAWN s = { 0 };
    if (!spriteOn[n]) return s;
    const uint8_t bit = 1 << n,*data = bank + (pointers[n] << 6) + spriteRow[n] * 3;
    const uint32_t bits = ((uint32_t)data[0] << 24) | (data[1] << 16) | (data[2] << 8);
    if (bits == 0) return s;
    s.bits = bits;
    s.place = registers[n * 2] | ((registers[0x10] & bit) ? 0x100 : 0) | ((registers[0x1C] & bit) ? SPRITE_MULTI : 0) |
                    ((registers[0x1D] & bit) ? SPRITE_WIDE : 0) | ((registers[0x1B] & bit) ? SPRITE_BEHIND : 0);
    s.colours[1] = REG_COLOUR(0x27 + n);
    if (s.place & SPRITE_MULTI) { s.colours[0] = REG_COLOUR(0x25);s.colours[2] = REG_COLOUR(0x26); }
    return s;
}

static void _DrawSprite(int n,const SPRITEDRAWN *s) {
    const uint8_t bit = 1 << n,behind = (s->place & SPRITE_BEHIND) ? bit : 0;
    const bool multi = (s->place & SPRITE_MULTI) != 0;
    const int step = multi ? 2 : 1;                                                 // Bits a pixel, and
    const int w = (s->place & SPRITE_WIDE) ? step * 2 : step;                       // how wide it is.
    int x = (int)(s->place & 0x1FF) - SPRITE_X_START;
    uint32_t bits = s->bits;
    while (bits != 0) {                                                             // Pixels of one colour together, to its last
        const uint32_t c = multi ? bits >> 30 : bits >> 31;
        int from = x;
        do { bits <<= step;x += w; } while (bits != 0 && (multi ? bits >> 30 : bits >> 31) == c);
        if (c == 0) continue;
        const int to = x > SPRITE_WIDTH ? SPRITE_WIDTH : x;
        if (from < 0) from = 0;
        if (from < to) _SpritePixels(from,to - from,bit,behind,s->colours[multi ? c - 1 : 1]);
    }
}

/**
 * @brief      Work out what the sprites show on this line : spriteRuns and spriteTouching. They
 *             are often the same as on the line before (always, every other line, Y expanded),
 *             and then it is already done.
 */
static void _BuildSprites(void) {
    uint8_t *pointers,*bank;
    if (IS_BPM) {                                                                   // Bitplanes : the pointers, and the
        pointers = ram + 0x07F8;bank = ram;                                         // sprites, are in bank 0.
    } else {
        pointers = IS_H640 ? videoMatrix80 + 0x7F8 : videoMatrix40 + 0x3F8;
        bank = bank16K;
    }
    uint32_t changed = 0;
    for (int n = 0;n < 8;n++) {
        const SPRITEDRAWN s = _SpriteLine(n,pointers,bank);
        SPRITEDRAWN *d = &spriteDrawn[n];
        const uint32_t c = (s.bits ^ d->bits) | (s.place ^ d->place) | (s.colours[0] ^ d->colours[0]) |
                                            (s.colours[1] ^ d->colours[1]) | (s.colours[2] ^ d->colours[2]);
        if (c != 0) { *d = s;changed |= c; }
    }
    if (changed == 0) return;
    memset(spriteMask,0,sizeof(spriteMask));
    spriteTouching = 0;spriteRunCount = 0;
    int left = SPRITE_WIDTH,right = 0;                                              // Where there are any
    for (int n = 0;n < 8;n++) {
        const SPRITEDRAWN *s = &spriteDrawn[n];
        if (s->bits == 0) continue;
        const int x = (int)(s->place & 0x1FF) - SPRITE_X_START,end = x + ((s->place & SPRITE_WIDE) ? 48 : 24);
        if (x < left) left = x;
        if (end > right) right = end;
        _DrawSprite(n,s);
    }
    if (left < 0) left = 0;
    if (right > SPRITE_WIDTH) right = SPRITE_WIDTH;
    for (int x = left;x < right;) {
        const uint8_t m = spriteMask[x];
        if (m == 0) { x++;continue; }
        const uint32_t colour = spriteColour[x];
        const uint8_t behind = spriteBehind[x];
        const int from = x;
        do x++; while (x < right && spriteMask[x] == m && spriteColour[x] == colour && spriteBehind[x] == behind);
        spriteRuns[spriteRunCount++] = (SPRITERUN){ .colour = colour,.from = from,.to = x,.mask = m,.behind = behind };
    }
}

/**
 * @brief      Draw the sprites on a line of the display : in front of or behind the
 *             foreground (register $1B), and the collisions.
 *
 * @param[in]  wide    The line is H1280
 * @param[in]  second  The second (V400) of a line's two : the sprites are the same as on the
 *                     first, just drawn, so need not be worked out again.
 */
static void _RenderSprites(bool wide,bool second) {
    bool showing = false;
    for (int n = 0;n < 8;n++) showing |= spriteOn[n];
    if (!showing) return;
    if (!second) _BuildSprites();
    uint8_t sb = 0;
    uint32_t *start = wide ? wideLine + LEFT_BORDER * 2 : line + LEFT_BORDER;
    const int step = wide ? 4 : 2;
    for (int i = 0;i < spriteRunCount;i++) {
        const SPRITERUN *r = &spriteRuns[i];
        const uint16_t *fg = (const uint16_t *)(foreground + LEFT_BORDER) + r->from,*fgEnd = fg + (r->to - r->from);
        const uint32_t c = r->colour;
        uint32_t *p = start + r->from * step,*end = start + r->to * step;
        if (r->behind || (r->mask & ~(sb | spriteBackground)) != 0) {               // Is it on any foreground ? (It doesn't
            const uint16_t *f = fg;                                                 // matter, if it's in front, and has
            while (f < fgEnd && *f == 0) f++;                                       // collided already.)
            if (f < fgEnd) {
                sb |= r->mask;
                if (r->behind) {                                                    // Behind it : only where it isn't.
                    const uint8_t *each = (const uint8_t *)fg;
                    for (;p < end;p += step,each += 2) {
                        if (wide) {
                            if (!each[0]) p[0] = p[1] = c;
                            if (!each[1]) p[2] = p[3] = c;
                        } else {
                            if (!each[0]) p[0] = c;
                            if (!each[1]) p[1] = c;
                        }
                    }
                    continue;
                }
            }
        }
        while (end - p >= 8) {
            p[0] = c;p[1] = c;p[2] = c;p[3] = c;p[4] = c;p[5] = c;p[6] = c;p[7] = c;
            p += 8;
        }
        while (p < end) { p[0] = c;p[1] = c;p += 2; }
    }
    if (spriteTouching != 0) {                                                      // Collisions : an interrupt on the first
        if (spriteSprite == 0) interruptStatus |= 4;
        spriteSprite |= spriteTouching;
    }
    if (sb != 0) {
        if (spriteBackground == 0) interruptStatus |= 2;
        spriteBackground |= sb;
    }
    if ((spriteTouching | sb) != 0) _VICCheckInterrupt();
}

// *******************************************************************************************
//
//                                  Output to the display
//
// *******************************************************************************************

                                                                                    // Timed this frame : how many frames it
void VIC3SetTiming(bool timed,int frames) {                                          // stands for (0 : not timed).
}

/**
 * @brief      Get a buffer to draw the next line in. It must then go to _OutputLine().
 */
static void _NewLine(void) {
    line = wideLine = VIC3OutputBuffer();
}

/**
 * @brief      Give the line drawn to the output (vic3_output.c), which copies it to the
 *             display if it has changed. All that is known here about what is on the display
 *             is worked out here : on the board the output is on the other core.
 *
 * @param[in]  wide    An H1280 line (SCREEN_WIDTH * 2 pixels)
 * @param[in]  slot    Its place in lineValid[]
 * @param[in]  row     The first display row (of OUT_HEIGHT)
 * @param[in]  rows    How many rows high
 */
static void _OutputLine(bool wide,int slot,int row,int rows) {
    int y = row / 3;
    bool clearSides = false;
    if (wide) {
        rowsWide[y] = WIDE_NOW;
    } else {
        if (rowsWide[y] & WIDE_NOW) {                                               // Was wide : both slots' rows need
            rowsWide[y] = WIDE_EVEN | WIDE_ODD;                                     // the sides cleared, and redrawing.
            lineValid[y] = lineValid[SCREEN_HEIGHT + y] = false;
        }
        int sides = slot < SCREEN_HEIGHT ? WIDE_EVEN : WIDE_ODD;
        if (rowsWide[y] & sides) {                                                  // This one.
            rowsWide[y] &= ~sides;
            clearSides = true;
        }
    }
    VIC3OUTPUT out = {
        .slot = slot,.row = row,.rows = rows,.wide = wide,.mono = IS_MONO != 0,
        .clearSides = clearSides,.always = !lineValid[slot]
    };
    lineValid[slot] = true;
    VIC3OutputLine(&out);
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
//      Paint a line of the display into a new buffer : the renderer, then the sprites (which
//      collide). Returns true if it is wide (H1280).
//
static bool _PaintLine(int slot) {
    _NewLine();
    pixel = line;fgPixel = foreground;
    bool wide = IS_H1280;
    if (wide) _RenderBitplane1280(); else renderer();
    _RenderSprites(wide,slot >= SCREEN_HEIGHT);
    if (!(registers[0x16] & 8) && !wide) {                                          // 38 columns : the border covers 7
        uint32_t c = REG_COLOUR(0x20),*p = line + LEFT_BORDER;                      // (of 320) pixels of the left, and 9
        for (int i = 0;i < 7 * 2;i++) p[i] = c;                                     // of the right, sprites and all.
        for (int i = DISPLAY_WIDTH - 9 * 2;i < DISPLAY_WIDTH;i++) p[i] = c;
    }
    return wide;
}

//
//      Draw a line of the display : painted, then output. Not if it is drawn from
//      the same as it was (and has no sprites : they are drawn, and collide, every time).
//
static void _DrawLine(int slot,int row,int rows) {
    if (_SpritesShowing()) {
        lineKeyed[slot] = false;
    } else if (_SameLine(false,slot,rows)) {
        return;
    }
    _OutputLine(_PaintLine(slot),slot,row,rows);
}

//
//      A line of the display in a frame that isn't drawn : the sprites still collide, if the
//      program looks at that ($D01E, $D01F or their interrupts, in the last second or so). It
//      is painted, for its foreground, but not output.
//
#define COLLISION_FRAMES (50)

static void _CollideLine(int slot) {
    if ((collisionFrames > 0 || (registers[0x1A] & 6)) && _SpritesShowing()) _PaintLine(slot);
}

/**
 * @brief      Move on to the next line, raise its raster interrupt, and draw it (or skip
 *             it), before the CPU runs its cycles : so it is drawn with the registers as they
 *             are at its start, and the CPU sees it in $D012 while it runs.
 *
 * @return     true at the start of a frame.
 */
static bool firstLine = true;                                                       // (After a reset : line 0.)

bool VIC3RenderScanline(void) {
    bool endFrame = false;
    if (!firstLine && ++scanline == VIC3_LINES) {                          // End of the frame
        scanline = 0;videoCounter = 0;rowCounter = 0;
        if (blinkCounter) {
            blinkCounter--;
        } else {
            blinkCounter = BLINK_FRAMES;blinkPhase = !blinkPhase;
        }
        endFrame = true;
        if (collisionFrames > 0) collisionFrames--;
    }
    firstLine = false;
    VIC3CheckRasterInterrupt();                                                      // Its interrupt, before its cycles.
    _StartSprites();
    bool counting = scanline >= FIRST_BADLINE && scanline <= LAST_BADLINE;          // Rows start where the line's low
    if (counting && (scanline & 7) == (registers[0x11] & 7)) rowCounter = 0;        // 3 bits are YSCROLL, as the C64's.
    if (scanline >= 50 - TOP_BORDER && scanline < 250 + BOTTOM_BORDER) {
        int y = scanline - (50 - TOP_BORDER);
        int cover = (registers[0x11] & 8) ? 0 : 4;                                  // 24 rows : the border covers 4
        bool display = scanline >= FIRST_LINE + cover &&                            // lines at each end.
                                scanline < FIRST_LINE + 200 - cover;
        if (!frameSkip && !speedSkip) {
            if (!display && IS_H1280) {                                             // (As wide as the lines.)
                _NewLine();
                for (int i = 0;i < SCREEN_WIDTH * 2;i++) wideLine[i] = REG_COLOUR(0x20);
                _OutputLine(true,y,y * 3,3);
                lineKeyed[y] = false;
            } else if (!display) {
                lineValid[SCREEN_HEIGHT + y] = false;                               // (An odd line may have been here.)
                if (!_SameLine(true,y,3)) {
                    _NewLine();
                    pixel = line;fgPixel = foreground;
                    _RenderBorder();
                    _OutputLine(false,y,y * 3,3);
                }
            } else if (IS_V400) {                                                   // 400 lines : the even one, 2 rows
                planes320 = bitplane320;planes640 = bitplane640;                    // high, then the odd one, 1 row.
                _DrawLine(y,y * 3,2);
                planes320 = bitplane320Odd;planes640 = bitplane640Odd;
                _DrawLine(SCREEN_HEIGHT + y,y * 3 + 2,1);
            } else {
                planes320 = bitplane320;planes640 = bitplane640;
                _DrawLine(y,y * 3,3);
                lineValid[SCREEN_HEIGHT + y] = false;                               // (Its odd line is gone.)
            }
        } else if (display) {                                                       // Not drawn : only the collisions.
            bool v400 = IS_V400;
            planes320 = bitplane320;planes640 = bitplane640;
            _CollideLine(y);
            if (v400) {
                planes320 = bitplane320Odd;planes640 = bitplane640Odd;
                _CollideLine(SCREEN_HEIGHT + y);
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
bool VIC3GetTextScreen(uint8_t **chars,int *columns,int *rows) {
    if (IS_BPM || (registers[0x11] & 0x20)) return false;
    *columns = IS_H640 ? 80 : 40;*rows = 25;
    *chars = IS_H640 ? videoMatrix80 : videoMatrix40;
    return true;
}

/**
 * @brief      Don't draw this frame, to save time (flat out). The display is left as it
 *             is, so only lines that change are drawn after.
 */
void VIC3SkipDrawing(bool skip) {
    speedSkip = skip;
}

/**
 * @brief      Don't draw, or do (the debugger is showing). Turning it off redraws
 *             everything.
 */
void VIC3Redraw(void) { memset(lineValid,0,sizeof(lineValid)); }

void VIC3SetFrameSkip(bool skip) {
    if (frameSkip && !skip) VIC3Redraw();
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
void VIC3SelectBank(int bank) {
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
void VIC3SelectRAM(uint8_t *seen) {
    if (seen == NULL) seen = memory;
    if (seen == ram) return;
    ram = seen;
    int bank = bankNumber;
    bankNumber = -1;
    VIC3SelectBank(bank);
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
KEEPINRAM(void VIC3Write(int reg,uint8_t data)) {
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
KEEPINRAM(uint8_t VIC3Read(int reg)) {
    reg &= 0x7F;
    if (!newMode && reg > 0x2F) return 0xFF;
    switch (reg) {
        case 0x11:  return (registers[0x11] & 0x7F) | ((scanline >> 1) & 0x80);
        case 0x12:  return scanline & 0xFF;
        case 0x16:  return registers[0x16] | 0xC0;
        case 0x18:  return registers[0x18] | 1;
        case 0x19:  return interruptStatus | 0x70;
        case 0x1A:  return registers[0x1A] | 0xF0;
        case 0x1E:case 0x1F: {                                                      // Collisions : cleared by reading
            uint8_t *which = reg == 0x1E ? &spriteSprite : &spriteBackground;
            uint8_t c = *which;*which = 0;
            collisionFrames = COLLISION_FRAMES;
            return c;
        }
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
void VIC3WritePalette(int index,uint8_t data) {
    paletteNibbles[index] = data & 15;
    int n = index & 0xFF;
    vicPalette[n] = RGB(paletteNibbles[n],paletteNibbles[n | 0x100],paletteNibbles[n | 0x200]);
    paletteChanges++;
    if (n & 0xF0) romPalette[n] = vicPalette[n];                                    // The ROM palette has only 16.
}

bool VIC3IsNewMode(void) {
    return newMode;
}

uint8_t VIC3Register(int reg) {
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
void VIC3Initialise(const VIC3ACCESS *acc,uint8_t *mem) {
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
    VIC3OutputInitialise();
    VIC3Reset();
}

/**
 * @brief      Reset : registers and palette cleared, the C64 colours.
 */
void VIC3Reset(void) {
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
    VIC3SelectBank(0);
    _SelectRenderer();
    memset(lineValid,0,sizeof(lineValid));
}
