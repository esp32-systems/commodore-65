// *******************************************************************************************
//
//      Name :      x16_memory.h
//      Purpose :   The X16 memory map, for the 65C02 tests.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#pragma once
#include <stdint.h>
#if __has_include("common_module.h")                                                // On the board : the core in internal
#include "common_module.h"                                                          // RAM (KEEPINRAM).
#endif

#define X16_RAM_BANKS   (64)                                                        // 512K
#define X16_ROM_BANKS   (32)

extern uint8_t x16Low[0xA000];
extern uint8_t (*x16BankedRAM)[0x2000];                                             // (Allocated : on the board, PSRAM,
extern uint8_t (*x16ROM)[0x4000];                                                   // as anything over 16K.)
void X16MemoryInitialise(void);
void X16SetBanks(void);
void X16Reset(void);
int X16Execute(int cycles);
void FlatReset(void);
int FlatExecute(int cycles);
uint16_t DormannRun(const uint8_t *image,bool x16);
