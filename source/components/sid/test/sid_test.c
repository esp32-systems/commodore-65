// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sid_test.c
//      Purpose :   Tests of the SID : frequencies, envelopes, digis and reading voice 3.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "sid_module.h"

#define RATE    (48000)
static int16_t s[RATE * 4];
static int wrong = 0;
static int64_t now = 0;

static void _Check(const char *name,double got,double want,double most) {
    const bool ok = fabs(got - want) <= most;
    printf("%-44s %10.2f, should be %10.2f   %s\n",name,got,want,ok ? "ok" : "WRONG");
    if (!ok) wrong++;
}
static void _W(int reg,int d) { SIDWriteAt(0xD400 + reg,d,now); }
static void _Run(double seconds) {
    const int n = (int)(RATE * seconds);now += (int64_t)(n * (double)SID_CLOCK / RATE + 0.5);
    SIDMake(now + 1000,s,n);
}
static void _Start(void) { SIDReset(now);_Run(0.01);_W(24,15); }

static double _Frequency(double seconds) {                                          // From when it first and last rises through 0
    const int n = (int)(RATE * seconds);double first = -1,last = 0;int count = 0;
    bool low = false;
    for (int i = 1;i < n;i++) {
        if (s[i * 2] < -500) low = true;
        if (low && s[i * 2] >= 0) {
            const double at = i - (double)s[i * 2] / (s[i * 2] - s[i * 2 - 2] + 1e-9);
            if (first < 0) first = at; else count++;
            last = at;low = false;
        }
    }
    return count * (double)RATE / (last - first);
}
static int _Top(int from,int to) { int m = -32768,l = 32767;for (int i = from;i < to;i++) { if (s[i*2] > m) m = s[i*2];if (s[i*2] < l) l = s[i*2]; }return m - l; }

int main(void) {
    SIDInitialise(RATE);
    for (int model = 0;model < 2;model++) {
        SIDCHIP chip = { SID_USUAL,model == 1,255,255 };SIDSetChip(0,&chip);
        printf("\n%s\n",model ? "8580" : "6581");
        static const int waves[] = { 0x10,0x20,0x40 },freqs[] = { 1000,7493,30000 };
        for (int w = 0;w < 3;w++) for (int f = 0;f < 3;f++) {
            char name[64];snprintf(name,64,"Wave %02X, register %d : Hz",waves[w],freqs[f]);
            _Start();_W(0,freqs[f]);_W(1,freqs[f] >> 8);_W(3,8);_W(5,0);_W(6,0xF0);_W(4,waves[w] | 1);
            _Run(1);_Run(2);
            const double want = freqs[f] * (double)SID_CLOCK / 16777216;
            _Check(name,_Frequency(2),want,want * 0.001);
        }
        _Start();_W(1,0x20);_W(5,0xA0);_W(6,0xF0);_W(4,0x21);_Run(1);               // Attack 10 : 500ms
        const int full = _Top(40000,48000);int i = 0;
        while (i < 47000 && _Top(i,i + 200) < full * 0.98) i += 48;
        _Check("Attack of 500ms : ms",i / 48.0,498,15);
        _W(6,0xF8);_W(4,0x20);_Run(1);i = 0;                                        // Release 8 : 300ms
        while (i < 47000 && _Top(i,i + 200) > full * 0.02) i += 48;
        _Check("Release of 300ms, to 1 in 50 : ms",i / 48.0,245,40);
        _Start();                                                                   // Digi : 1kHz square with the volume
        for (int k = 0;k < 200;k++) { _W(24,(k & 1) ? 15 : 0);now += 493; }
        now -= 200 * 493;_Run(0.1);
        const int digi = _Top(1000,4000);
        if (model == 0) _Check("Digi's size, 6581",digi > 8000,1,0); else _Check("Digi's size, 8580 : small",digi < 3000,1,0);
    }
    _Start();_W(14,0);_W(15,0x10);_W(18,0x20);now += 1000;                          // Voice 3, sawtooth : read it
    _Check("Voice 3 read after 1000 cycles",SIDReadAt(0xD41B,now),((1000 * 0x1000) >> 16) & 255,0);
    _W(19,0x00);_W(20,0xF0);_W(18,0x21);now += 9 * 100 + 5;
    const int level = SIDReadAt(0xD41C,now);_Check("Envelope 3 after 100 steps of 9",level,100,1);
    _W(19,0xF0);now += 5000;_W(19,0x00);now += 9000;                                // The delay bug : the counter is past 9.
    _Check("ADSR bug : nothing for 9000 cycles",SIDReadAt(0xD41C,now),level,1);
    now += 40000;_Check("and then it goes on",SIDReadAt(0xD41C,now),255,0);
    _Start();_W(24,15);_W(6,0xF0);_W(0,0x45);_W(1,0x1D);_W(4,0x21);                 // As the sound task does it : a frame at a time
    int at = 0;
    for (int f = 0;f < 100;f++) {
        now += 312 * 63;SIDAdvance(now);
        for (int k = 0;k < 4;k++) { SIDFill(s + at * 2,240);if (f >= 40) at += 240; }
    }
    _Check("Played in time with the machine : Hz",_Frequency(1),440.02,440 * 0.006);
    _W(24,0);
    for (int f = 0;f < 4;f++) { now += 312 * 63;SIDAdvance(now);for (int k = 0;k < 4;k++) SIDFill(s,240); }
    _Check("Volume 0 is heard : silent",_Top(0,240),0,600);
    printf("\n%d wrong\n",wrong);
    return wrong != 0;
}
