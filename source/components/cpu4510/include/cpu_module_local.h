// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module_local.h
//      Purpose :   4510 emulation internals.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

extern const uint8_t cpuCyclesFast[256];                                            // 65CE02 cycles (3.5MHz)
extern const uint8_t cpuCyclesSlow[256];                                            // 6502 cycles, for 1MHz (C64 timing)
extern const uint32_t cpu6510Undocumented[8];                                       // A bit for each opcode the 6510 has, but
#define CPU6510_UNDOCUMENTED(op)    ((cpu6510Undocumented[(op) >> 5] >> ((op) & 31)) & 1) // isn't in its manual.

//
//      Addressing modes, for the disassembler (cpuModes[]).
//
#define CPU_AM_IMP      (0)                                                         // Implied
#define CPU_AM_ACC      (1)                                                         // Accumulator
#define CPU_AM_IMM      (2)                                                         // #$nn
#define CPU_AM_IMMW     (3)                                                         // #$nnnn
#define CPU_AM_ZP       (4)                                                         // $nn
#define CPU_AM_ZPX      (5)                                                         // $nn,X
#define CPU_AM_ZPY      (6)                                                         // $nn,Y
#define CPU_AM_ABS      (7)                                                         // $nnnn
#define CPU_AM_ABSX     (8)                                                         // $nnnn,X
#define CPU_AM_ABSY     (9)                                                         // $nnnn,Y
#define CPU_AM_IND      (10)                                                        // ($nnnn)
#define CPU_AM_INDX     (11)                                                        // ($nnnn,X)
#define CPU_AM_ZPXI     (12)                                                        // ($nn,X)
#define CPU_AM_ZPIY     (13)                                                        // ($nn),Y
#define CPU_AM_ZPIZ     (14)                                                        // ($nn),Z
#define CPU_AM_SPIY     (15)                                                        // ($nn,SP),Y
#define CPU_AM_REL      (16)                                                        // 8 bit relative
#define CPU_AM_RELW     (17)                                                        // 16 bit relative
#define CPU_AM_ZPREL    (18)                                                        // $nn,relative (BBR, BBS)
