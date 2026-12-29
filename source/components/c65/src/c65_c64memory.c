// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_c64memory.c
//      Purpose :   C64 mode's memory, and the 6510.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The C65's first 64K of RAM is the C64's, and the C64's ROMs are in the C65's. For each 1K there is a
//      pointer to read, one to write and one to fetch code, from which the address is counted. 0 means "look
//      closely" : the chips, and $0000 and $0001, the 6510's port. What the port reads is kept in the RAM, so
//      reading it isn't special. The maps for the port's last few values are kept.
//
//      Code in the chips' registers (Impossible Mission, DesTestMax) is found by its code pointer being to 8K
//      of $02 (JAM). When the 6510 gets one of those, _FetchChip reads what is there instead.
//
//      The core is the C128's, with this machine's memory compiled into it (m65_execute.h). It is as
//      c128_memory.c, without its banks and cartridges.
//

#include <stdlib.h>
#include <string.h>
#include "c65_module_local.h"
#include "c65_c64.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

typedef struct {
    int port;                                                                       // What it is for, or -1
    uintptr_t read[64],write[64],code[64];
} MAP;

#define MAPS            (8)

M65STATE cpu6510;

static MAP *maps,*map;                                                              // map is the one in use
static int nextMap;
static const C64CHIPS *chips;
static uint8_t *chipCode;                                                           // 8K, all $02
#define CHIPCODE(a)     ((uintptr_t)chipCode + ((a) & 0x1FFF) - (a))
static uint8_t portData,portDirection,portOut;                                      // $0001, $0000

static void *_Allocate(size_t size,bool internal) {
    #ifdef RUNTIME
    return malloc(size);
    #else
    void *p = heap_caps_malloc(size,MALLOC_CAP_8BIT | (internal ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM));
    return (p != NULL || !internal) ? p : heap_caps_malloc(size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

bool C64MemoryInitialise(const C64CHIPS *c) {
    chips = c;
    maps = _Allocate(sizeof(MAP) * MAPS,true);chipCode = _Allocate(0x2000,false);
    if (maps == NULL || chipCode == NULL) return false;
    memset(chipCode,0x02,0x2000);
    return true;
}

// *******************************************************************************************
//
//                                      The port, and the map
//
// *******************************************************************************************

uint8_t C64Port(void) { return portData | ~portDirection; }

static void _Make(MAP *m,uint8_t port) {
    const uintptr_t ram = (uintptr_t)c65Memory;
    for (int n = 0;n < 64;n++) {
        const uint16_t a = n << 10;
        uintptr_t read = ram,write = ram;
        if (a >= 0xA000 && a < 0xC000 && (port & 3) == 3) read = (uintptr_t)C64_BASIC - 0xA000;
        if (a >= 0xE000 && (port & 2)) read = (uintptr_t)C64_KERNAL - 0xE000;
        uintptr_t code = read;
        if (a >= 0xD000 && a < 0xE000 && (port & 3)) {
            if (port & 4) { read = write = 0;code = CHIPCODE(a); }     // The chips
            else read = code = (uintptr_t)C64_CHARACTERS - 0xD000;
        }
        if (n == 0) write = 0;                                                      // (The port)
        m->read[n] = read;m->write[n] = write;m->code[n] = code;
    }
}

/**
 * @brief      Use the map for what the port puts out, making it if it isn't one of those kept, and have $0000 and
 *             $0001 read as they should.
 */
static void KEEPINRAM(_PortChanged)(void) {
    const uint8_t d = portDirection,in = 0x17;                                      // No cassette, so its button is up.
    c65Memory[0] = d;
    c65Memory[1] = (portData & d) | ((in | (portOut & 0xC8)) & ~d);                 // (Bits 3, 6 and 7 keep what was put out.)
    const int port = C64Port() & 7;
    for (int i = 0;i < MAPS;i++) if (maps[i].port == port) { map = &maps[i];return; }
    map = &maps[nextMap];nextMap = (nextMap + 1) % MAPS;
    map->port = port;
    _Make(map,port);
}

static void KEEPINRAM(_WritePort)(uint16_t a,uint8_t d) {
    if (a == 0) portDirection = d; else portData = d;
    portOut = (portOut & ~portDirection) | (portData & portDirection);
    _PortChanged();
    chips->changed();
}

/**
 * @brief      C64 mode begins : the port is as the 4510 left it.
 */
void C64MemoryStart(void) {
    for (int i = 0;i < MAPS;i++) maps[i].port = -1;
    nextMap = 0;portOut = 0;
    portDirection = c65Memory[0];portData = c65Memory[1];
    _WritePort(0,portDirection);
}

// *******************************************************************************************
//
//                                          The 6510
//
// *******************************************************************************************

#define ALWAYS static inline __attribute__((always_inline))

ALWAYS uint8_t _Read(uint16_t a,int left) {
    const uintptr_t p = map->read[a >> 10];
    return __builtin_expect(p != 0,1) ? *(uint8_t *)(p + a) : chips->read(a,left);
}

static __attribute__((noinline)) void KEEPINRAM(_WriteSlow)(uint16_t a,uint8_t d,int left) {
    if (a < 2) _WritePort(a,d); else if (a >= 0xD000) chips->write(a,d,left); else c65Memory[a] = d;
}
ALWAYS void _Write(uint16_t a,uint8_t d,int left) {
    const uintptr_t p = map->write[a >> 10];
    if (__builtin_expect(p != 0,1)) *(uint8_t *)(p + a) = d;
    else if (a >= 2 && a < 0x400) c65Memory[a] = d; else _WriteSlow(a,d,left);
}
//
//      INC and so on write what they read, and then the result. Only the chips can tell.
//
static __attribute__((noinline)) void KEEPINRAM(_WriteTwice)(uint16_t a,uint8_t old,uint8_t d,int left) {
    if (a >= 0xD000 && a < 0xE000) _WriteSlow(a,old,left + 1);
    _WriteSlow(a,d,left);
}
ALWAYS void _WriteBoth(uint16_t a,uint8_t old,uint8_t d,int left) {
    const uintptr_t p = map->write[a >> 10];
    if (__builtin_expect(p != 0,1)) *(uint8_t *)(p + a) = d;
    else if (a >= 2 && a < 0x400) c65Memory[a] = d; else _WriteTwice(a,old,d,left);
}

uint8_t C64Peek(uint16_t a) {
    const uintptr_t p = map->read[a >> 10];
    return (p != 0) ? *(uint8_t *)(p + a) : c65Memory[a];
}
void C64Store(uint16_t a,uint8_t d) { _Write(a,d,0); }                              // As an instruction would
void C64Poke(uint16_t a,uint8_t d) { if (a < 2) _WritePort(a,d); else c65Memory[a] = d; }

//
//      STA with an index reads the address first, before any carry has gone into its top half. For the chips that is a read
//      as good as any : Pool Billard clears $DC0D's flags by it.
//
static __attribute__((noinline)) void KEEPINRAM(_WriteIndexedSlow)(uint16_t a,uint16_t from,uint8_t d,int left) {
    const uint16_t first = (from & 0xFF00) | (a & 0xFF);
    if (first >= 0xD000 && first < 0xE000 && map->read[first >> 10] == 0) chips->read(first,left + 1);
    _WriteSlow(a,d,left);
}
ALWAYS void _WriteIndexed(uint16_t a,uint16_t from,uint8_t d,int left) {
    const uintptr_t p = map->write[a >> 10];
    if (__builtin_expect(p != 0,1)) *(uint8_t *)(p + a) = d;
    else if (a >= 2 && a < 0x400) c65Memory[a] = d; else _WriteIndexedSlow(a,from,d,left);
}

/**
 * @brief      One of the VIC's first C64_CHIP_CODE registers has been written. An instruction at $CFFE or $CFFF ends in
 *             them, so they are kept where M65_FETCH looks : they read as they were written. (Lorenz's tests do this.)
 */
void KEEPINRAM(C64SetChipCode)(int reg,uint8_t d) { chipCode[0x1000 + reg] = d; }

/**
 * @brief      Read an instruction from the chips. The rest of it is put where M65_FETCH looks, until the next.
 *
 * @return     It, or $02 if this isn't the chips.
 */
static __attribute__((noinline)) uint8_t _FetchChip(uint16_t a,int cycles) {
    static uint16_t last;
    if (map->code[a >> 10] != CHIPCODE((uintptr_t)a)) return 0x02;
    chipCode[(last + 1) & 0x1FFF] = chipCode[(last + 2) & 0x1FFF] = 0x02;last = a;
    const uint8_t op = _Read(a,cycles - 1);
    const uint8_t next = _Read(a + 1,cycles - 2);                                   // (Always read, if used or not)
    if ((op & 0x0F) != 0x08 && (op & 0x0F) != 0x0A && ((op & 0x9F) != 0 || op == 0x20)) chipCode[(a + 1) & 0x1FFF] = next;
    if (op == 0x20 || (op & 0x0C) == 0x0C || (op & 0x1D) == 0x19) chipCode[(a + 2) & 0x1FFF] = _Read(a + 2,cycles - (op == 0x20 ? 6 : 3));
    return op;
}

#define M65_FETCH_CHIP(a,cycles)    _FetchChip(a,cycles)
#define M65_CPU                     cpu6510
#define M65_NAME(n)                 C64CPU##n
#define M65_READ(a,left)            _Read(a,left)
#define M65_WRITE(a,d,left)         { cpu6510.pc = pc;_Write(a,d,left); }          // (The VIC can fetch the next opcode)
#define M65_WRITE_RMW(a,o,d,left)   { cpu6510.pc = pc;_WriteBoth(a,o,d,left); }
#define M65_WRITE_INDEXED(a,b,d,left) { cpu6510.pc = pc;_WriteIndexed(a,b,d,left); }
#define M65_FETCH(a)                (*(uint8_t *)(map->code[(a) >> 10] + (a)))
#include "m65_execute.h"
