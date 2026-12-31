// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cia.c
//      Purpose :   The two 6526 CIAs.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A timer goes past 0 every latch + 1 cycles, so one set to a frame's cycles less one stays in step with
//      the screen. It never shows 0, but what it is loaded with, twice. It starts 2 cycles after it is told to
//      (3 if it is loaded as well), and goes on for 2 when it is stopped. B, when it counts A, is 1 behind it.
//      For a cycle after it is stopped or loaded it still shows what it did.
//      These are the 8521s of the C128D with an 8568, not a 6526 : the interrupt is in the same cycle as the
//      timer's flag, unless the flags were read the cycle before. Then it is a cycle later.
//      (source/tests/timing compares all of this with VICE.)
//

#include <string.h>
#include "cia_module.h"

#define START           (0x01)                                                      // Control register bits
#define ONCE            (0x08)
#define LOAD            (0x10)
#define OUTPUT          (0x02)                                                      // On port B : A's is bit 6, B's is bit 7
#define TOGGLES         (0x04)                                                      // It changes each time, not on for a cycle
#define COUNT_CNT       (0x20)                                                      // It counts CNT's pulses : there are none
#define COUNT_A         (0x40)                                                      // (B's) It counts A's
#define START_DELAY     (2)                                                         // Cycles
#define IRQ_DELAY       (2)                                                         // An instruction ending sooner doesn't see it :
                                                                                    // the CPU looks a cycle before the last.
#define SENDS           (0x40)                                                      // (A's) The serial register sends, by timer A
#define SENDING         (16)                                                        // A byte takes this many of A's
#define SENT_DELAY      (4)                                                         // From the last but one, to its flag
#define ALARM           (0x80)                                                      // (B's) Writing sets the alarm

CIA cia1,cia2;

static void KEEPINRAM(_CheckAt)(CIA *c,bool early) {
    const bool on = (c->flags & 0x80) || (c->mask & c->flags & 31) != 0;            // (Only reading it takes one back,
    if (on) c->flags |= 0x80;                                                       // not the mask.)
    if (on != c->interrupt) { c->interrupt = on;c->setInterrupt(on,early); }
}
static void _Check(CIA *c) { _CheckAt(c,false); }

void CIAFlag(CIA *c,int bit) { c->flags |= 1 << bit;_Check(c); }

static int _Count(const CIATIMER *t,int64_t now) {
    if (!t->running) return t->count;
    const int n = (int)(t->zero - now);
    return (n > t->most) ? t->most : (n < 0) ? 0 : n;
}
static int _Reads(const CIATIMER *t,int64_t now) { return (now == t->changedAt + 1) ? t->before : _Count(t,now); }
static void _Start(CIATIMER *t,int64_t now) { t->running = true;t->most = t->count;t->zero = now + t->count + START_DELAY; }

static void KEEPINRAM(_Zero)(CIA *c,int n,int64_t at) {
    CIATIMER *t = &c->timer[n];
    t->outAt = at;t->toggle = !t->toggle;
    c->flags |= 1 << n;c->interruptAt = at + (c->readAt == at - 1);
    if (n == 0 && c->sending != 0 && --c->sending % SENDING == 1) c->sentAt = at + SENT_DELAY;
    if ((c->control[n] & ONCE) || t->onceTill == at) { t->running = false;t->count = t->latch;c->control[n] &= ~START; }
    if (n == 0 && (c->control[1] & (COUNT_A | START)) == (COUNT_A | START)) {
        c->countAt = c->timer[0].zero - c->timer[0].latch;                          // (Its next has been worked out.)
    }
}

/**
 * @brief      B counts one of A's.
 */
static void KEEPINRAM(_CountB)(CIA *c) {
    CIATIMER *b = &c->timer[1];
    const int64_t at = c->countAt;
    c->countAt = CIA_NEVER;
    if (b->count == 0) { b->count = b->latch;_Zero(c,1,at); } else { b->count--;c->countedAt = at; }
}

/**
 * @brief      A timer may have gone past 0 many times since it was last looked at. All but the last only change its
 *             toggle, unless each one matters : it stops at 0, or it is A and B or the serial register counts it.
 */
static inline void _SkipToLast(CIA *c,int n,int64_t now) {
    CIATIMER *t = &c->timer[n];
    const int64_t behind = now - t->zero;
    const int cycles = t->latch + 1;
    if (behind < cycles || (c->control[n] & ONCE) || t->onceTill >= t->zero) return;
    if (n == 0 && (c->sending != 0 || (c->control[1] & (COUNT_A | START)) == (COUNT_A | START))) return;
    const int64_t times = (behind <= UINT32_MAX) ? (uint32_t)behind / (uint32_t)cycles : behind / cycles; // (64 bits is slow.)
    t->zero += times * cycles;
    if (times & 1) t->toggle = !t->toggle;
}

static void KEEPINRAM(_RunOne)(CIA *c,int64_t now,int delay) {
    if (c->countAt <= now) _CountB(c);
    for (int n = 0;n < 2;n++) {
        CIATIMER *t = &c->timer[n];
        if (t->running) _SkipToLast(c,n,now);
        while (t->running && t->zero <= now) {
            const int64_t at = t->zero;
            t->zero += t->latch + 1;t->most = t->latch;
            _Zero(c,n,at);
            if (c->countAt <= now) _CountB(c);
        }
    }
    if (c->sentAt <= now) {                                                         // The serial register has sent one. Its interrupt
        c->flags |= 8;                                                              // is a cycle before its flag can be read.
        if (c->interruptAt > c->sentAt - 1) c->interruptAt = c->sentAt - 1;
        c->sentAt = CIA_NEVER;
    }
    if (c->interruptAt <= now) {
        c->assertedAt = c->interruptAt;
        const bool early = c->interruptAt + delay <= now;
        c->interruptAt = CIA_NEVER;_CheckAt(c,early);
    }
}

void KEEPINRAM(CIARunAfter)(int64_t now,int more) { _RunOne(&cia1,now,IRQ_DELAY + more);_RunOne(&cia2,now,IRQ_DELAY + more); }
void CIARun(int64_t now) { CIARunAfter(now,0); }

/**
 * @return     When a timer next goes past 0, if anything would notice.
 */
int64_t KEEPINRAM(CIANext)(void) {
    int64_t next = CIA_NEVER;
    for (int i = 0;i < 2;i++) {
        const CIA *c = i ? &cia2 : &cia1;
        for (int n = 0;n < 2;n++) {
            const bool matters = (c->mask & (1 << n)) || (n == 0 && ((c->control[1] & COUNT_A) || (c->sending != 0 && (c->mask & 8))));
            if (matters && c->timer[n].running && c->timer[n].zero + IRQ_DELAY < next) next = c->timer[n].zero + IRQ_DELAY;
        }
        if (c->interruptAt < CIA_NEVER && c->interruptAt + IRQ_DELAY < next) next = c->interruptAt + IRQ_DELAY;
        if ((c->mask & 8) && c->sentAt < CIA_NEVER && c->sentAt - 1 + IRQ_DELAY < next) next = c->sentAt - 1 + IRQ_DELAY;
        if (c->countAt < CIA_NEVER && c->countAt + IRQ_DELAY < next) next = c->countAt + IRQ_DELAY;
    }
    return next;
}

/**
 * @brief      The timers' outputs, instead of port B's top bits.
 */
static uint8_t _Outputs(const CIA *c,uint8_t d,int64_t now) {
    for (int n = 0;n < 2;n++) {
        if (!(c->control[n] & OUTPUT)) continue;
        const bool on = (c->control[n] & TOGGLES) ? c->timer[n].toggle : (c->timer[n].outAt == now);
        d = on ? (d | (0x40 << n)) : (d & ~(0x40 << n));
    }
    return d;
}

uint8_t KEEPINRAM(CIARead)(CIA *c,int reg,int64_t now) {
    _RunOne(c,now,IRQ_DELAY - 1);
    switch (reg & 15) {
        case 0:     return c->inA();
        case 1:     return ((c->control[0] | c->control[1]) & OUTPUT) ? _Outputs(c,c->inB(),now) : c->inB();
        case 2:     return c->directionA;
        case 3:     return c->directionB;
        case 4:     return _Reads(&c->timer[0],now);
        case 5:     return _Reads(&c->timer[0],now) >> 8;
        case 6:     return _Reads(&c->timer[1],now) + (now == c->countedAt);        // (It is seen a cycle later.)
        case 7:     return _Reads(&c->timer[1],now) >> 8;
        case 8: {                                                                   // The tenths let it go on.
            const uint8_t d = c->todLatched ? c->latched[0] : c->tod[0];
            c->todLatched = false;
            return d;
        }
        case 11:    if (!c->todLatched) { memcpy(c->latched,c->tod,4);c->todLatched = true; }
                    return c->latched[3];
        case 9: case 10:
                    return c->todLatched ? c->latched[(reg & 15) - 8] : c->tod[(reg & 15) - 8];
        case 12:    return c->serial;
        case 13: {
            const uint8_t flags = c->flags;
            c->flags = 0;c->interruptAt = CIA_NEVER;c->readAt = now;
            _CheckAt(c,c->interrupt && c->assertedAt < now);                        // (Too late to stop it.)
            return flags;
        }
        case 14:    return c->control[0];
        default:    return c->control[1];
    }
}

/**
 * @brief      A timer's latch was written. If it is loaded in this cycle, it gets the new one.
 */
static void _Latched(CIATIMER *t,int64_t now) {
    if (t->outAt != now) return;
    if (t->running) { t->zero = now + t->latch + 1;t->most = t->latch; } else t->count = t->latch;
}

static void _Control(CIA *c,int n,uint8_t d,int64_t now) {
    CIATIMER *t = &c->timer[n];
    const bool counts = (d & START) && !(d & ((n == 1) ? (COUNT_A | COUNT_CNT) : COUNT_CNT));
    if ((d & START) && !(c->control[n] & START)) t->toggle = true;
    if (n == 0 && !(d & SENDS)) { c->sending = 0;c->sentAt = CIA_NEVER; }
    t->onceTill = (c->control[n] & ONCE) ? now + 1 : -1;                            // (It takes a cycle to clear.)
    if (t->running && counts && !(d & LOAD)) { c->control[n] = d;return; }          // It goes on as it was.
    t->changedAt = now;t->before = (t->running && t->zero <= now + 1) ? t->latch : _Count(t,now + 1);
    if (t->running && t->zero <= now + START_DELAY - (counts ? 0 : 1)) {            // It goes past 0 before it stops. (Stopped
                                                                                    // just as it gets there, it stays at 0.)
        const int64_t at = t->zero;
        t->zero += t->latch + 1;t->most = t->latch;
        c->control[n] = d & ~LOAD;                                                  // (That can stop it, if it's now to stop at 0.)
        _Zero(c,n,at);
        if (!t->running) d = (d & LOAD) | c->control[n];
    } else if (!t->running && t->count == 0 && counts && (d & LOAD)) {              // It is at 0 : it goes past it, then loads.
        c->control[n] = d & ~LOAD;
        t->running = true;_Zero(c,n,now + START_DELAY);
        if (!t->running) d = (d & LOAD) | c->control[n];
    }
    t->count = _Count(t,now + START_DELAY);t->running = false;
    c->control[n] = d & ~LOAD;
    if (d & LOAD) t->count = t->latch;
    if (counts && (d & START)) _Start(t,now + ((d & LOAD) ? 1 : 0));
}

void KEEPINRAM(CIAWrite)(CIA *c,int reg,uint8_t d,int64_t now) {
    _RunOne(c,now,IRQ_DELAY - 1);
    switch (reg & 15) {
        case 0:     c->portA = d;c->changed();break;
        case 1:     c->portB = d;c->changed();break;
        case 2:     c->directionA = d;c->changed();break;
        case 3:     c->directionB = d;c->changed();break;
        case 4: case 6: {
            CIATIMER *t = &c->timer[(reg & 15) == 6];
            t->latch = (t->latch & 0xFF00) | d;_Latched(t,now);
            break;
        }
        case 5: case 7: {
            CIATIMER *t = &c->timer[(reg & 15) == 7];
            t->latch = (t->latch & 0xFF) | (d << 8);_Latched(t,now);
            if (!t->running && !(c->control[(reg & 15) == 7] & START)) t->count = t->latch;
            break;
        }
        case 8: case 9: case 10: case 11: {
            const int n = (reg & 15) - 8;
            if (c->control[1] & ALARM) c->alarm[n] = d;
            else { c->tod[n] = d;if (n == 3) c->todStopped = true;if (n == 0) c->todStopped = false; }
            break;
        }
        case 12:    c->serial = d;
                    if (c->control[0] & SENDS) {
                        if (c->sending < 2 * SENDING) c->sending += SENDING;        // (One can wait for another.)
                        if (c->sent != NULL) c->sent(d);                            // (Whoever has it needn't wait for the flag.)
                    }
                    break;
        case 13:    if (d & 0x80) c->mask |= d & 31; else c->mask &= ~(d & 31);
                    _Check(c);break;
        case 14:    _Control(c,0,d,now);break;
        case 15:    _Control(c,1,d,now);break;
    }
}

static bool _BCD(uint8_t *p,uint8_t limit) {
    if ((++*p & 15) == 10) *p += 6;
    if (*p != limit) return false;
    *p = 0;
    return true;
}

/**
 * @brief      The time of day, from the mains, 50 times a second.
 */
void CIAFrame(CIA *c) {
    if (c->todStopped || ++c->todCount < ((c->control[0] & 0x80) ? 5 : 6)) return;
    c->todCount = 0;
    if (++c->tod[0] == 10) {
        c->tod[0] = 0;
        if (_BCD(&c->tod[1],0x60) && _BCD(&c->tod[2],0x60)) {
            uint8_t h = c->tod[3] & 0x1F,pm = c->tod[3] & 0x80;
            if (h == 0x11) pm ^= 0x80;
            if (h == 0x12) h = 1; else if (h == 9) h = 0x10; else h++;
            c->tod[3] = h | pm;
        }
    }
    if (memcmp(c->tod,c->alarm,4) == 0) CIAFlag(c,2);
}

/**
 * @brief      Reset one. What it is connected to stays.
 */
void CIAReset(CIA *c) {
    c->portA = c->portB = c->directionA = c->directionB = c->serial = 0;
    memset(c->timer,0,sizeof(c->timer));
    for (int n = 0;n < 2;n++) { c->timer[n].latch = c->timer[n].count = 0xFFFF;c->timer[n].outAt = c->timer[n].onceTill = -1;c->timer[n].changedAt = -2; }
    memset(c->control,0,sizeof(c->control));
    c->countAt = CIA_NEVER;c->countedAt = -1;
    c->interruptAt = CIA_NEVER;c->readAt = -1;
    c->mask = c->flags = 0;c->interrupt = false;c->sending = 0;c->sentAt = CIA_NEVER;
    memset(c->tod,0,4);memset(c->alarm,0,4);
    c->tod[3] = 1;c->todStopped = true;c->todLatched = false;c->todCount = 0;
    c->setInterrupt(false,false);
}
