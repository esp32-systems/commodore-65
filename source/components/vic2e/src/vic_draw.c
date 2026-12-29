// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic_draw.c
//      Purpose :   The VIC-IIe : a line's pixels, and its collisions.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Two steps. First every pixel gets a code : 0 to 15 are colours, and above that a colour register.
//      Then the codes become colours, a register's as it was at that pixel : so a register can change
//      anywhere in the line, and only the second step has to know.
//

#include <string.h>
#include "common_module.h"
#include "vic_module.h"

#define BACK            (16)                                                        // Codes : $D021 to $D024,
#define BORDER          (20)                                                        // $D020,
#define SHARED          (21)                                                        // $D025, $D026,
#define SPRITE          (23)                                                        // $D027 to $D02E
#define PAD             (64)                                                        // Room at each side, so nothing is clipped

const uint32_t vicColours[16] = {
    0x000000,0xFFFFFF,0x813338,0x75CEC8,0x8E3C97,0x56AC4D,0x2E2C9B,0xEDF171,
    0x8E5029,0x553800,0xC46C71,0x4A4A4A,0x7B7B7B,0xA9FF9F,0x706DEB,0xB2B2B2 };

typedef struct { uint8_t codes[VIC_WIDTH + PAD * 2],front[VIC_WIDTH + PAD * 2];
                 uint8_t last; } WORK;                                              // The last character of the line before

static inline __attribute__((always_inline)) void _Hires(uint8_t *c,uint8_t *f,uint32_t bits,uint8_t on,uint8_t off) {
    for (int i = 0;i < 8;i++,bits <<= 1) { const uint8_t b = (bits >> 7) & 1;f[i] = b;c[i] = b ? on : off; }
}
static inline __attribute__((always_inline)) void _Multi(uint8_t *c,uint8_t *f,uint32_t bits,const uint8_t *four) {
    for (int i = 0;i < 8;i += 2,bits <<= 2) { const int n = (bits >> 6) & 3;f[i] = f[i + 1] = n >> 1;c[i] = c[i + 1] = four[n]; }
}

/**
 * @brief      The characters or bitmap.
 */
static void KEEPINRAM(_Graphics)(const VICLINE *l,WORK *w) {
    uint8_t r11 = l->reg[0x11],r16 = l->reg[0x16];
    int next = 0;
    memset(w->codes + PAD,BACK,VIC_WIDTH);memset(w->front + PAD,0,VIC_WIDTH);
    int scroll,scrolled = r16 & 7;                                                  // This character's, and the next's
    for (int i = 0;i < l->changes && l->change[i].x < 32;i++) if (l->change[i].reg == 0x16) scrolled = l->change[i].value & 7;
    if (scrolled != 0) {                                                             // Before the first, when scrolled : nothing, in the
        const uint8_t mode = ((r11 & 0x60) >> 4) | ((r16 & 0x10) >> 4);             // colours of the last there was
        const uint8_t gap = (mode == 2) ? w->last & 15 : (mode == 4) ? BACK + (w->last >> 6) : (mode > 4) ? 0 : BACK;
        memset(w->codes + PAD + 32,gap,scrolled);
    }
    if (!l->border) w->last = l->display ? l->matrix[39] : 0;
    for (int i = 0;i < 40;i++) {
        const int x = 32 + i * 8;
        scroll = scrolled;
        while (next < l->changes && l->change[next].x <= x) {
            if (l->change[next].reg == 0x11) r11 = l->change[next].value;
            if (l->change[next].reg == 0x16) r16 = l->change[next].value;
            next++;
        }
        scrolled = r16 & 7;                                                         // (It is seen a character after the mode is.)
        uint8_t *c = w->codes + PAD + x + scroll,*f = w->front + PAD + x + scroll;
        const uint8_t g = l->graphics[i];
        const uint8_t m = l->display ? l->matrix[i] : 0,colour = l->display ? l->colour[i] : 0;
        switch (((r11 & 0x60) >> 4) | ((r16 & 0x10) >> 4)) {
            case 0:     _Hires(c,f,g,colour,BACK);break;
            case 1:     if (colour & 8) { const uint8_t four[4] = { BACK,BACK + 1,BACK + 2,colour & 7 };_Multi(c,f,g,four); }
                        else _Hires(c,f,g,colour,BACK);
                        break;
            case 2:     _Hires(c,f,g,m >> 4,m & 15);break;
            case 3:     { const uint8_t four[4] = { BACK,m >> 4,m & 15,colour };_Multi(c,f,g,four); }
                        break;
            case 4:     _Hires(c,f,g,colour,BACK + (m >> 6));break;
            default: {                                                              // Not real modes : black
                static const uint8_t black[4] = { 0,0,0,0 };
                if (r16 & 0x10) _Multi(c,f,g,black); else _Hires(c,f,g,0,0);
                break;
            }
        }
    }
}

/**
 * @brief      Call something for each pixel of a sprite that isn't see through.
 */
#define SPRITE_PIXELS(l,s,DO) {                                                                             \
    uint32_t bits = (l->sprite[s][0] << 16) | (l->sprite[s][1] << 8) | l->sprite[s][2];                     \
    int x = l->reg[(s) * 2] | (((l->reg[0x10] >> (s)) & 1) << 8);                                           \
    x = (x >= 480) ? x - 504 + 8 : x + 8;                                                                   \
    const int wide = (l->reg[0x1D] >> (s)) & 1;                                                             \
    const bool multi = (l->reg[0x1C] >> (s)) & 1;                                                           \
    for (int i = 0;i < 24 && bits != 0 && x < VIC_WIDTH;) {                                                 \
        const int step = multi ? 2 : 1;                                                                     \
        const int n = multi ? (bits >> 22) & 3 : ((bits >> 23) & 1) << 1;                                   \
        const int size = step << wide;                                                                      \
        if (n != 0) for (int k = 0;k < size;k++) { const int at = x + k;if (at >= 0 && at < VIC_WIDTH) { DO; } } \
        x += size;bits = (bits << step) & 0xFFFFFF;i += step;                                               \
    }                                                                                                       \
}

static void KEEPINRAM(_Sprites)(const VICLINE *l,WORK *w) {
    static uint8_t layer[VIC_WIDTH];                                                // The code, and $80 if behind
    memset(layer,0,sizeof(layer));
    for (int s = 7;s >= 0;s--) {
        if (!(l->spritesOn & (1 << s))) continue;
        const uint8_t behind = ((l->reg[0x1B] >> s) & 1) << 7;
        const uint8_t codes[4] = { 0,SHARED | behind,(SPRITE + s) | behind,(SHARED + 1) | behind };
        SPRITE_PIXELS(l,s,layer[at] = codes[n]);
    }
    uint8_t *c = w->codes + PAD,*f = w->front + PAD;
    for (int x = 0;x < VIC_WIDTH;x++) {
        const uint8_t n = layer[x];
        if (n != 0 && !((n & 0x80) && f[x])) c[x] = n & 0x7F;
    }
}

/**
 * @brief      The border at the sides : it is turned on and off at two places, by CSEL as it is then. So
 *             changing it at the right time opens it.
 */
static void KEEPINRAM(_Border)(const VICLINE *l,WORK *w,bool *open) {
    bool on = !*open;
    static const struct { int16_t x;uint8_t csel;bool on; } places[4] = { { 32,8,false },{ 39,0,false },{ 343,0,true },{ 352,8,true } };
    int from = 0,next = 0;
    uint8_t csel = l->reg[0x16] & 8;
    for (int i = 0;i <= 4;i++) {
        const int x = (i == 4) ? VIC_WIDTH : places[i].x;
        while (next < l->changes && l->change[next].x < x) {
            if (l->change[next].reg == 0x16) csel = l->change[next].value & 8;
            next++;
        }
        if (on) memset(w->codes + PAD + from,BORDER,x - from);
        from = x;
        if (i < 4 && csel == places[i].csel) { if (places[i].on) on = true; else if (!l->border) on = false; }
    }
    *open = !on;
}

/**
 * @brief      Draw a line.
 *
 * @param      to    VIC_WIDTH pixels, $RRGGBB
 * @param      open  The side border was off as the line before ended, and then as this one does
 */
void KEEPINRAM(VICDraw)(const VICLINE *l,uint32_t *to,bool *open) {
    static WORK w;
    uint32_t colours[32];
    for (int i = 0;i < 16;i++) colours[i] = vicColours[i];
    #define SET(r,v) { const int _r = (r);const uint32_t _c = vicColours[(v) & 15];                         \
        if (_r == 0x20) colours[BORDER] = _c; else if (_r <= 0x24) colours[BACK + _r - 0x21] = _c;          \
        else if (_r <= 0x26) colours[SHARED + _r - 0x25] = _c; else colours[SPRITE + _r - 0x27] = _c; }
    for (int r = 0x20;r <= 0x2E;r++) SET(r,l->reg[r]);
    _Graphics(l,&w);
    if (l->spritesOn != 0) _Sprites(l,&w);
    _Border(l,&w,open);
    const uint8_t *c = w.codes + PAD;
    int next = 0;
    #define CHANGES(when)                                                                                   \
        while (__builtin_expect(next < l->changes && l->change[next].x when,0)) {                           \
            if (l->change[next].reg >= 0x20) SET(l->change[next].reg,l->change[next].value);                \
            next++;                                                                                         \
        }
    CHANGES(< 0)
    for (int x = 0;x < VIC_WIDTH;x += 4,c += 4,to += 4) {                           // (Changes are at the start of a character,
        const uint32_t p = colours[c[0]];                                           // but seen a pixel later.)
        CHANGES(<= x)
        const uint32_t q = colours[c[1]],r = colours[c[2]],s = colours[c[3]];
        to[0] = p;to[1] = q;to[2] = r;to[3] = s;
    }
}

/**
 * @brief      Which sprites touch each other, or the picture, in a line. (On core 0.)
 */
void VICCollide(const VICLINE *l,uint8_t *sprites,uint8_t *background) {
    static WORK w;
    static uint8_t who[VIC_WIDTH];
    _Graphics(l,&w);
    memset(who,0,sizeof(who));
    uint8_t ss = 0,sb = 0;
    const uint8_t *f = w.front + PAD;
    for (int s = 0;s < 8;s++) {
        if (!(l->spritesOn & (1 << s))) continue;
        const uint8_t bit = 1 << s;
        SPRITE_PIXELS(l,s,if (who[at]) ss |= who[at] | bit;who[at] |= bit;if (f[at] && !l->border) sb |= bit);
    }
    *sprites = ss;*background = sb;
}
