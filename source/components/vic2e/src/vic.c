// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic.c
//      Purpose :   The VIC-IIe : registers, raster, interrupts, and fetching each line.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What it does is from c65-emulator's vic3.c (adapted from xemu's, by LGB, GPL v2 or later), whose
//      fixes for games are kept : the raster's flag stays until $D019 is written, $D01A acts at once, and
//      a sprite shows all its rows whatever is then done to its Y or enable bit. The fetching, and the
//      vertical border, are done as the chip's own counters do.
//

#include <string.h>
#include "common_module.h"
#include "vic_module.h"

#define FIRST_X(cycle)  (((cycle) - 19) * 8 + 32)                                   // Where a change is first seen

VIC vic;

static VICLINE spare[2];                                                            // This line's and the next's sprites
static int which;
static int base,counter,row;                                                        // VCBASE, VC and RC
static bool display,denSeen,border;
static int badAt = -1;                                                              // The cycle it became a bad line, or -1
static bool fetched = false;
static uint8_t codes[40],codeColours[40];
static bool moved = false;
static int skipped = 0;                                                             // Characters before the picture began
//
//      Each sprite's counters, as the chip's : where its data is (MC and MCBASE, 0 to 63), and the flip flop that
//      shows a row twice when it is expanded.
//
static struct { bool on,flip;uint8_t base,count; } sprites[8];
static bool ended = false;                                                          // VICEndLine is done for this line
static bool based = false;                                                          // MCBASE is done for this line

static bool penLow = false,penSeen = false;                                         // The light pen's pin. It is seen once a frame
static uint8_t penX = 0,penY = 0;

#define ROW_CYCLE       (16)                                                        // A bad line by now starts a row
#define FIRST_FETCH     (17)                                                        // The first character, and the last
#define LAST_FETCH      (57)
#define RASTER_CYCLE    (3)                                                         // The line's number changes
#define PEN_LATE        (1)                                                         // The light pen is seen a cycle after its pin changes,
#define PEN_X           (1)                                                         // and this much further across (2 in the older 6569)
#define NTSC_HOLD       (62)                                                        // In a 6567's 65 cycles, X stays for one, here
#define CRUNCH_CYCLE    (17)                                                        // MCBASE is set just after this one
#define SPRITE_BUS      (59)                                                        // Sprite 0's pointer is fetched
#define BUS_LATE        (1)                                                         // Its cycles are one earlier than the CPU's
#define DEN             (vic.reg[0x11] & 0x10)

static void KEEPINRAM(_Check)(void) {
    const bool on = (vic.flags & vic.reg[0x1A] & 15) != 0;
    if (on != vic.interrupt) { vic.interrupt = on;VICSetInterrupt(on); }
}

void VICReset(void) {
    penLow = penSeen = false;penX = penY = 0;
    memset(vic.reg,0,sizeof(vic.reg));
    vic.compare = 0;vic.flags = 0;vic.interrupt = false;
    vic.spriteSprite = vic.spriteBackground = 0;vic.wantCollisions = 0;
    base = counter = row = 0;display = denSeen = false;border = true;
    memset(sprites,0,sizeof(sprites));memset(spare,0,sizeof(spare));
    vic.now = &spare[0];which = 0;
    VICSetInterrupt(false);
}

uint8_t KEEPINRAM(VICRead)(int reg) {
    reg &= 0x3F;
    switch (reg) {
        case 0x11:  return (vic.reg[0x11] & 0x7F) | ((vic.raster & 0x100) >> 1);
        case 0x12:  return vic.raster;
        case 0x13:  return penX;
        case 0x14:  return penY;
        case 0x16:  return vic.reg[0x16] | 0xC0;
        case 0x18:  return vic.reg[0x18] | 1;
        case 0x19:  return vic.flags | 0x70 | (vic.interrupt ? 0x80 : 0);
        case 0x1A:  return vic.reg[0x1A] | 0xF0;
        case 0x1E:  { const uint8_t d = vic.spriteSprite;vic.spriteSprite = 0;vic.wantCollisions = 100;return d; }
        case 0x1F:  { const uint8_t d = vic.spriteBackground;vic.spriteBackground = 0;vic.wantCollisions = 100;return d; }
        case 0x2F:  return vic.reg[0x2F] | 0xF8;
        case 0x30:  return vic.reg[0x30] | 0xFC;
    }
    if (reg > 0x30) return 0xFF;
    return (reg >= 0x20) ? vic.reg[reg] | 0xF0 : vic.reg[reg];
}

static void _Compare(int now) {
    if (now == vic.compare) return;
    vic.compare = now;
    if (now == vic.raster) vic.flags |= 1;                                          // It is that line already.
}

static void _Scrolled(int cycle);

/**
 * @brief      Early in a line each sprite's row is done with : those at the end of their data stop.
 */
static void KEEPINRAM(_NextRows)(void) {
    if (based) return;
    based = true;
    for (int s = 0;s < 8;s++) {
        if (!sprites[s].flip) continue;
        sprites[s].base = sprites[s].count;
        if (sprites[s].base == 63) sprites[s].on = false;
    }
}

/**
 * @brief      $D017 is written. A sprite that is no longer expanded goes on to its next row ; if that is done in the
 *             very cycle the chip is adding, the counter goes wrong, which demos use to stretch sprites.
 */
static void KEEPINRAM(_Expand)(uint8_t d,int cycle) {
    if (cycle > CRUNCH_CYCLE) _NextRows();
    for (int s = 0;s < 8;s++) {
        if ((d & (1 << s)) || sprites[s].flip) continue;
        if (cycle == CRUNCH_CYCLE) {
            const uint8_t both = sprites[s].base & sprites[s].count,either = sprites[s].base | sprites[s].count;
            sprites[s].count = (both & 0x2A) | (either & 0x15);
        }
        sprites[s].flip = true;
    }
}

void KEEPINRAM(VICWrite)(int reg,uint8_t d,int cycle) {
    reg &= 0x3F;
    if (reg == 0x19) { vic.flags &= ~d & 15;_Check();return; }
    if (reg > 0x30 || reg == 0x1E || reg == 0x1F) return;
    if (cycle >= LAST_FETCH) VICFetch();                                            // (A bad line held the CPU up in the middle of this
                                                                                    // instruction, so it has been : Turrican 2)
    if (cycle > vic.ends) VICEndLine();                                             // (Sprites can hold the CPU up until past it)
    if (reg == 0x17) _Expand(d,cycle);
    const int past = cycle - vic.cycles;                                            // An instruction can go on into the next line
    const bool begun = reg == 0x11 && past > RASTER_CYCLE && past < FIRST_FETCH && VICIsBad(vic.raster + 1);
    vic.reg[reg] = d;
    if (begun && !VICIsBad(vic.raster + 1)) display = true;                         // (As in _Scrolled)
    switch (reg) {
        case 0x11:  _Compare((vic.compare & 0xFF) | ((d & 0x80) << 1));_Check();
                    if (vic.raster == 0x30 && DEN) denSeen = true;
                    _Scrolled(cycle);
                    break;
        case 0x12:  _Compare((vic.compare & 0x100) | d);_Check();break;
        case 0x1A:  if (d & 6) vic.wantCollisions = 1000000;
                    _Check();break;
    }
    VICLINE *l = vic.now;
    if ((reg == 0x11 || reg == 0x16 || (reg >= 0x20 && reg <= 0x2E)) && l->changes < VIC_CHANGES) {
        l->change[l->changes].x = FIRST_X(cycle);
        l->change[l->changes].reg = reg;l->change[l->changes++].value = d;
    }
}

/**
 * @brief      The light pen's pin. The first time it goes low in a frame, where the picture has got to is kept. If it
 *             is still low when a frame starts, that is somewhere which means nothing.
 */
static void _PenSeen(int x,int y) { penSeen = true;penX = x;penY = y;vic.flags |= 8;_Check(); }

void VICLightPen(bool low,int cycle) {
    if (low == penLow) return;
    penLow = low;
    if (!low || penSeen) return;
    int line = vic.raster,at = cycle + PEN_LATE - RASTER_CYCLE;                     // From where the line's number changes
    if (at >= vic.cycles) { at -= vic.cycles;line = (line + 1 < vic.lines) ? line + 1 : 0; }
    if (line == vic.lines - 1 && at > 0) { penSeen = true;return; }                 // (Not on the last line.)
    const int across = (vic.cycles == 65) ? 0x198 + (at - (at >= NTSC_HOLD)) * 8 : (0x190 + at * 8) % 504;
    _PenSeen(((across & 0x1FF) >> 1) + PEN_X,line);
}

/**
 * @brief      A line starts : its number, and the raster's interrupt.
 */
void KEEPINRAM(VICStartLine)(int line) {
    vic.raster = line;badAt = -1;fetched = false;based = ended = false;
    if (moved) {
        moved = false;
        memcpy(spare[0].matrix,codes,40);memcpy(spare[1].matrix,codes,40);
        memcpy(spare[0].colour,codeColours,40);memcpy(spare[1].colour,codeColours,40);
    }
    if (line == 0) {
        base = 0;if (vic.wantCollisions > 0) vic.wantCollisions--;
        penSeen = false;
        if (penLow) _PenSeen((vic.cycles == 65) ? 0xD5 : 0xD1,0);
    }
    if (line == 0x30) denSeen = false;
    if (line == 0x30 && DEN) denSeen = true;
    if (VICIsBad(line)) badAt = 0;
    if (line == vic.compare) { vic.flags |= 1;_Check(); }
    VICLINE *l = &spare[which];                                                     // (Its sprites are there already.)
    vic.now = l;
    l->line = line;l->changes = 0;
    memcpy(l->reg,vic.reg,sizeof(l->reg));
    const bool rows25 = (vic.reg[0x11] & 8) != 0;
    if (line == (rows25 ? 51 : 55) && DEN) border = false;
    if (line == (rows25 ? 251 : 247)) border = true;
}

static inline __attribute__((always_inline)) uint8_t _Byte(int a) {
    if (vic.characters != NULL && (a & 0x3000) == 0x1000) return vic.characters[a & 0xFFF];
    if (__builtin_expect(vic.cartridge != NULL,0) && (a & 0x3000) == 0x3000) return vic.cartridge[a & 0xFFF];
    return vic.memory[a];
}

/**
 * @return     true if a line (this one, or the next) will be a bad one, as things are.
 */
bool KEEPINRAM(VICIsBad)(int line) {
    if (line < 0x30 || line > 0xF7 || (vic.reg[0x30] & 1) || (line & 7) != (vic.reg[0x11] & 7)) return false;
    return denSeen || (line == 0x30 && DEN);
}

/**
 * @return     Which sprites will be fetched at the end of this line, or the next, as things are.
 */
uint8_t KEEPINRAM(VICSpritesNext)(bool isNext) {
    uint8_t n = 0;
    for (int s = 0;s < 8;s++) {
        const uint8_t bit = 1 << s,y = vic.reg[s * 2 + 1];
        const bool enabled = vic.reg[0x15] & bit;
        const uint8_t base = (!based && sprites[s].flip) ? sprites[s].count : sprites[s].base;
        const bool goesOn = sprites[s].on && base != 63,starts = enabled && y == (vic.raster & 0xFF);
        bool isOn = goesOn || starts;
        if (isNext) {                                                               // This line's may be its last.
            const bool flip = (goesOn ? sprites[s].flip : true) != ((vic.reg[0x17] & bit) != 0);
            const bool last = (((goesOn ? base : 0) + 3) & 63) == 63 && flip;
            isOn = (isOn && !last) || (enabled && y == ((vic.raster + 1) & 0xFF));
        }
        if (isOn) n |= bit;
    }
    return n;
}

/**
 * @brief      The characters and colours for a row, on a bad line. If it only became one after the line had begun
 *             (FLI, VSP) the row isn't set back to 0, those before that aren't fetched, and the next 3 are rubbish,
 *             as the CPU still has the bus : character $FF, in the colour of the low half of what it reads.
 */
static void KEEPINRAM(_FetchCodes)(void) {
    const int matrix = (vic.reg[0x18] & 0xF0) << 6;
    int first = 0,rubbish = 0;
    if (badAt > ROW_CYCLE - 3) rubbish = badAt - ROW_CYCLE + 3;
    if (badAt >= ROW_CYCLE) first = badAt - ROW_CYCLE; else row = 0;
    if (first > 40) first = 40;
    if (!display) skipped = first;
    display = true;
    for (int i = first;i < 40;i++) {
        const int n = (counter + i - skipped) & 0x3FF;
        const bool isRubbish = i < rubbish;
        codes[i - skipped] = isRubbish ? 0xFF : _Byte(matrix + n);codeColours[i - skipped] = (isRubbish ? vic.bus : vic.colour[n]) & 15;
    }
    memcpy(spare[0].matrix,codes,40);memcpy(spare[1].matrix,codes,40);              // (They are kept for the row.)
    memcpy(spare[0].colour,codeColours,40);memcpy(spare[1].colour,codeColours,40);
    if (skipped != 0) {                                                             // This line has them further across, and
        memmove(vic.now->matrix + skipped,vic.now->matrix,40 - skipped);
        memmove(vic.now->colour + skipped,vic.now->colour,40 - skipped);            // is idle, so black, before them.
        memset(vic.now->matrix,0,skipped);memset(vic.now->colour,0,skipped);
        moved = true;
    }
}

static void KEEPINRAM(_FetchGraphics)(void);

void KEEPINRAM(VICFetch)(void) {
    if (fetched) return;                                                            // (VICBus has wanted it already.)
    counter = base;skipped = 0;fetched = true;
    _NextRows();
    if (badAt >= 0) _FetchCodes();
    _FetchGraphics();
}

/**
 * @brief      What the chip fetches in the line, with the registers as they are now.
 */
static void KEEPINRAM(_FetchGraphics)(void) {
    VICLINE *l = vic.now;
    const int line = vic.raster;
    l->display = display;
    l->border = border;
    if (line < VIC_TOP || line >= VIC_TOP + VIC_HEIGHT) return;
    const int mask = (vic.reg[0x11] & 0x40) ? 0x39FF : 0x3FFF;                      // Extended colour
    const int first = display ? skipped : 40,at = counter - skipped;
    if (first != 0) memset(l->graphics,_Byte(mask),first);
    if (vic.reg[0x11] & 0x20) {
        const int bitmap = ((vic.reg[0x18] & 8) << 10) + row;
        for (int i = first;i < 40;i++) l->graphics[i] = _Byte((bitmap + (((at + i) & 0x3FF) << 3)) & mask);
    } else {
        const int shapes = ((vic.reg[0x18] & 0x0E) << 10) + row;
        const uint8_t only = (vic.reg[0x11] & 0x40) ? 0x3F : 0xFF;
        const uint8_t *from = (vic.characters != NULL && (shapes & 0x3000) == 0x1000) ? vic.characters + (shapes & 0xFFF) : vic.memory + shapes;
        if (vic.cartridge != NULL && (shapes & 0x3000) == 0x3000) from = vic.cartridge + (shapes & 0xFFF);
        for (int i = first;i < 40;i++) l->graphics[i] = from[(l->matrix[i] & only) << 3];
    }
}

/**
 * @brief      The line is over : the counters move on, and the next line's sprites are fetched.
 */
void KEEPINRAM(VICEndLine)(void) {
    if (ended) return;
    VICFetch();
    ended = true;
    if (vic.wantCollisions > 0 && vic.now->spritesOn != 0) {
        uint8_t s = 0,b = 0;
        VICCollide(vic.now,&s,&b);
        if (s != 0 && vic.spriteSprite == 0) vic.flags |= 4;                        // (Only the first one interrupts.)
        if (b != 0 && vic.spriteBackground == 0) vic.flags |= 2;
        vic.spriteSprite |= s;vic.spriteBackground |= b;
        _Check();
    }
    if (display) counter += 40 - skipped;
    if (row == 7) { base = counter & 0x3FF;if (badAt < 0) display = false; }
    if (display) row = (row + 1) & 7;

    which ^= 1;
    VICLINE *next = &spare[which];
    next->spritesOn = 0;
    const int pointers = ((vic.reg[0x18] & 0xF0) << 6) + 0x3F8;
    for (int s = 0;s < 8;s++) {
        const uint8_t bit = 1 << s;
        if (!sprites[s].on && (vic.reg[0x15] & bit) && vic.reg[s * 2 + 1] == (vic.raster & 0xFF)) {
            sprites[s].on = sprites[s].flip = true;sprites[s].base = 0;
        }
        if (!sprites[s].on) continue;
        if (vic.reg[0x17] & bit) sprites[s].flip = !sprites[s].flip;
        const int from = _Byte(pointers + s) * 64;
        for (int i = 0;i < 3;i++) next->sprite[s][i] = _Byte(from + ((sprites[s].base + i) & 63));
        sprites[s].count = (sprites[s].base + 3) & 63;
        next->spritesOn |= bit;
    }
}

/**
 * @brief      What the chip fetched in this cycle : the CPU reads that where there is nothing. A program saved with a fast
 *             load cartridge in calls it there, and starts properly only if it then crashes : Rock'n Wrestle.
 */
uint8_t VICBus(int cycle) {
    const int idle = (vic.reg[0x11] & 0x40) ? 0x39FF : 0x3FFF,sprite0 = SPRITE_BUS + (vic.cycles == 65);
    cycle -= BUS_LATE;
    if (cycle >= FIRST_FETCH && cycle < FIRST_FETCH + 40) {
        VICFetch();
        const VICLINE *l = vic.now;
        const bool isShown = l->line >= VIC_TOP && l->line < VIC_TOP + VIC_HEIGHT;
        return isShown ? l->graphics[cycle - FIRST_FETCH] : _Byte(idle);
    }
    if (cycle >= FIRST_FETCH - 5 && cycle < FIRST_FETCH) return _Byte(0x3F00 + ((0xFF - vic.raster * 5 - (cycle - FIRST_FETCH + 5)) & 0xFF));
    if (cycle > FIRST_FETCH && cycle < sprite0) return _Byte(idle);
    const VICLINE *l = (cycle < FIRST_FETCH) ? vic.now : &spare[which];             // (The next line's, once this one has ended)
    const int at = (cycle < FIRST_FETCH) ? cycle + vic.cycles - sprite0 : cycle - sprite0,s = at >> 1;
    if (s > 7) return _Byte(idle);                                                  // (60Hz : one more cycle)
    if ((at & 1) == 0) return _Byte(((vic.reg[0x18] & 0xF0) << 6) + 0x3F8 + s);
    return (l->spritesOn & (1 << s)) ? l->sprite[s][1] : _Byte(idle);
}

/**
 * @brief      $D011 has been written : it may be a bad line from now on, or not be one after all.
 */
static void _Scrolled(int cycle) {
    const bool isBad = VICIsBad(vic.raster);
    if (isBad && badAt < 0 && cycle < LAST_FETCH) {
        badAt = cycle;
        if (fetched) { _FetchCodes();_FetchGraphics(); }
    }
    if (!isBad && badAt >= 0 && cycle < FIRST_FETCH) {                              // It was one for a moment : nothing is
        badAt = -1;display = true;                                                  // fetched, but the picture is on again.
    }
}
