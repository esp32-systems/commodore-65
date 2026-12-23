// *******************************************************************************************
//
//      Name :      memory_flat.c
//      Purpose :   The 65C02 core over a flat 64K : the core's speed alone.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#define C02Reset    FlatReset                                                       // (One core each memory model.)
#define C02Execute  FlatExecute

#include "x16_memory.h"
extern uint8_t flatMemory[0x10000];

#define C02_READ(a)         (flatMemory[a])
#define C02_WRITE(a,d)      { flatMemory[a] = (d); }
#include "c02_execute.h"

uint8_t flatMemory[0x10000];
