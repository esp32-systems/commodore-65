// *******************************************************************************************
//
//      Name :      memory_x16.c
//      Purpose :   The 65C02 core in the Commander X16's memory map, with the checks it
//                  needs : writes to $00 and $01 select the RAM and ROM banks, $9F00-$9FFF
//                  is I/O, $A000-$BFFF banked RAM, $C000-$FFFF banked ROM (not written).
//                  Reads through a table of 256 byte pages (I/O pages null) ; writes test
//                  $00/$01, then a table (ROM pages to a sink, I/O pages null).
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#define C02Reset    X16Reset
#define C02Execute  X16Execute

#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "x16_memory.h"

uint8_t *x16Read[256],*x16Write[256];                                               // Each page, or NULL : I/O
uint8_t *x16Fetch[256];                                                             // Instruction bytes : never I/O (the
static uint8_t ioFetch[256];                                                        // X16 doesn't run code there), so no
                                                                                    // test. Its I/O page is this.
uint8_t x16Low[0xA000];                                                             // $0000-$9FFF
uint8_t (*x16BankedRAM)[0x2000];                                                    // $A000-$BFFF
uint8_t (*x16ROM)[0x4000];                                                          // $C000-$FFFF
static uint8_t sink[256];                                                           // ROM writes go here.
uint8_t x16IOLast;                                                                  // (The I/O, stood in for.)

uint8_t X16IORead(uint16_t a) {
    return x16IOLast ^ (a & 0xFF);
}

void X16IOWrite(uint16_t a,uint8_t d) {
    x16IOLast = d;
}

void X16SetBanks(void) {
    uint8_t *ram = x16BankedRAM[x16Low[0] % X16_RAM_BANKS];
    uint8_t *rom = x16ROM[x16Low[1] % X16_ROM_BANKS];
    for (int p = 0;p < 0x20;p++) x16Read[0xA0 + p] = x16Write[0xA0 + p] = x16Fetch[0xA0 + p] = ram + p * 256;
    for (int p = 0;p < 0x40;p++) { x16Read[0xC0 + p] = x16Fetch[0xC0 + p] = rom + p * 256;x16Write[0xC0 + p] = sink; }
}

void X16MemoryInitialise(void) {
    if (x16BankedRAM == NULL) x16BankedRAM = calloc(X16_RAM_BANKS,0x2000);
    if (x16ROM == NULL) x16ROM = calloc(X16_ROM_BANKS,0x4000);
    for (int p = 0;p < 0xA0;p++) x16Read[p] = x16Write[p] = x16Fetch[p] = x16Low + p * 256;
    x16Read[0x9F] = x16Write[0x9F] = NULL;x16Fetch[0x9F] = ioFetch;
    X16SetBanks();
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a) {
    uint8_t *p = x16Read[a >> 8];
    if (__builtin_expect(p != NULL,1)) return p[a & 0xFF];
    return X16IORead(a);
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d) {
    if (__builtin_expect(a < 2,0)) { x16Low[a] = d;X16SetBanks();return; }
    uint8_t *p = x16Write[a >> 8];
    if (__builtin_expect(p != NULL,1)) p[a & 0xFF] = d; else X16IOWrite(a,d);
}

#define C02_READ(a)         _Read(a)
#define C02_FETCH(a)        (x16Fetch[(a) >> 8][(a) & 0xFF])
#define C02_WRITE(a,d)      _Write(a,d)
#include "c02_execute.h"
