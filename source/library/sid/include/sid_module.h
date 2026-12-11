// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sid_module.h
//      Purpose :   MOS 6581 SID sound chip emulation, interface.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Written for this project (not from xemu, whose SID is not GPL) : three voices
//      (triangle, sawtooth, pulse, noise, ring modulation and sync), their envelopes, the
//      filter and the volume. It is worked out a sample at a time, not a cycle at a time.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

#define SID_CLOCK       (985248)                                                    // PAL, cycles a second

typedef struct _SIDVoice {
    uint32_t phase;                                                                 // Oscillator, 24 bits << 8
    uint32_t noise;                                                                 // Noise shift register (23 bits)
    volatile uint8_t gateOns,gateOffs;                                              // Gate changes, counted by SIDWrite()
    uint8_t seenOns,seenOffs;                                                       // and as SIDRender() has seen them
    uint8_t envState;                                                               // Attack, decay/sustain, release
    uint8_t envLevel;                                                               // 0-255
    uint32_t envCounter;                                                            // Cycles (x256) to the next step
    uint8_t expCounter;                                                             // Decay/release slowing
    bool msbRise;                                                                   // MSB went 0 to 1 this sample (sync)
} SIDVOICE;

typedef struct _SIDState {
    volatile uint8_t registers[32];                                                 // As written
    SIDVOICE voice[3];
    float low,band;                                                                 // Filter state
    uint32_t phaseStep;                                                             // Clock to sample rate
    uint32_t cyclesPerSample;                                                       // x256
    int sampleRate;
} SIDSTATE;

void SIDInitialise(SIDSTATE *sid,int sampleRate);
void SIDReset(SIDSTATE *sid);
void SIDWrite(SIDSTATE *sid,int reg,uint8_t data);
uint8_t SIDRead(SIDSTATE *sid,int reg);
void SIDRender(SIDSTATE *sid,int16_t *buffer,int count,int step);                   // Samples, every step'th
