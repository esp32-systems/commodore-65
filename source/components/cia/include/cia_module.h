// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cia_module.h
//      Purpose :   The two 6526 CIAs.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      now is the time, in cycles of the 1MHz clock since the machine started. Timers aren't counted :
//      a running one has the time it will next go past 0.
//

#pragma once
#include "common_module.h"

#define CIA_NEVER       (INT64_MAX)

typedef struct {
    bool running;
    int latch,count;                                                                // count, if it is stopped
    int most;                                                                       // Running : what it began at
    int64_t zero;                                                                   // and when it is next past 0
    int64_t outAt;                                                                  // When it was last past 0
    int64_t changedAt;                                                              // When it was last told to stop or load,
    int before;                                                                     // and what it was a cycle after that
    int64_t onceTill;                                                               // It was to stop at 0, and will if that's now
    bool toggle;                                                                    // Its output, if it changes each time
} CIATIMER;

typedef struct {
    uint8_t (*inA)(void);                                                           // What the pins are, read
    uint8_t (*inB)(void);
    void (*changed)(void);                                                          // Port A or B was written
    void (*setInterrupt)(bool on,bool early);                                       // early : the CPU has seen that it is on, so it
                                                                                    // is taken after this instruction
    void (*sent)(uint8_t d);                                                        // The serial register sent one (or NULL)
    uint8_t portA,portB,directionA,directionB,serial;
    uint8_t sending;                                                                // Timer A has to go past 0 this many times more, for
                                                                                    // the serial register to be empty
    int64_t sentAt;                                                                 // When its flag comes
    CIATIMER timer[2];
    int64_t countAt,countedAt;                                                      // B counting A : when it will, and did
    uint8_t control[2],mask,flags;
    int64_t assertedAt;                                                             // When the last one came
    int64_t interruptAt,readAt;                                                     // A timer's is to come ; $DxxD was read
    bool interrupt;
    uint8_t tod[4],alarm[4],latched[4];                                             // 10ths, seconds, minutes, hours (BCD)
    bool todStopped,todLatched;
    int todCount;
} CIA;

extern CIA cia1,cia2;

void CIAReset(CIA *c);
uint8_t CIARead(CIA *c,int reg,int64_t now);
void CIAWrite(CIA *c,int reg,uint8_t d,int64_t now);
int64_t CIANext(void);                                                              // When a timer next goes past 0
void CIARun(int64_t now);
void CIARunAfter(int64_t now,int more);                                             // more : the last instruction looked sooner
void CIAFrame(CIA *c);                                                              // Time of day, 50 a second
void CIAFlag(CIA *c,int bit);                                                       // 3 serial, 4 the FLAG pin
static inline uint8_t CIAOutA(const CIA *c) { return c->portA | ~c->directionA; }
static inline uint8_t CIAOutB(const CIA *c) { return c->portB | ~c->directionB; }
