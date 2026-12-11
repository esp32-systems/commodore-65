// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      emutools_basicdefs.h
//      Purpose :   Stands in for xemu's own, so its 65CE02 core (cpu65.c) can be built on
//                  its own, for the test harness.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

typedef uint8_t Uint8;typedef int8_t Sint8;
typedef uint16_t Uint16;typedef int16_t Sint16;
typedef uint32_t Uint32;typedef int32_t Sint32;
typedef uint64_t Uint64;

#define XEMU_INLINE         inline
#define XEMU_LIKELY(x)      (x)
#define XEMU_UNLIKELY(x)    (x)
#define XEMU_UNREACHABLE()  { fprintf(stderr,"xemu : unreachable\n");exit(1); }
#define DEBUGPRINT(...)
#define DEBUG(...)
#define NL                  "\n"
