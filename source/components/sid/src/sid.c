// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sid.c
//      Purpose :   SIDs : any number of 6581s and 8580s.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Core 0 only puts each write in a queue, with its time. The sound task, on core 1, makes the samples :
//      it goes through the same times a little later (PLAY_BEHIND), so a write is heard exactly where it should
//      be, whatever the machine did in the meantime. That is what makes digis, played with the volume, work.
//
//      The sound's clock and the machine's are not quite the same, so the cycles in each sample are changed by
//      up to 1 in 200 to stay the same time behind.
//
//      A program can read voice 3, so core 0 has a copy of that voice, moved on when it is looked at. (Without
//      sync, as it doesn't have voice 2.)
//
//      Each sample is the average of 2 steps, of about 10 cycles. Oscillators and envelopes are exact at each.
//

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "sid_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define EVENTS          (4096)                                                      // A power of 2
#define PLAY_BEHIND     (SID_CLOCK * 36 / 1000)                                     // Cycles. More than a frame and a block
#define PLAY_MOST       (SID_CLOCK * 120 / 1000)                                    // Any more, and miss some out
#define STEPS           (2)                                                         // In a sample
#define CUTOFFS         (256)                                                       // Worked out before, for each 8 of the register
#define LEVEL           (10000.0f)                                                  // A voice, top to bottom. Any more than 12000, and
                                                                                    // three loud ones don't fit in 16 bits.
#define RESET_EVENT     (32)                                                        // Not a register

typedef struct { uint32_t time;uint8_t chip,reg,data; } EVENT;

enum { ATTACK,DECAY,RELEASE };

//
//      With no waveform on, what a voice last put out stays for a while, then its bits go one by one. (Cycles,
//      for a 6581 and an 8580.)
//
static const int32_t fadeStart[2] = { 182000,4400000 },fadeBit[2] = { 1500,50000 };

typedef struct {
    uint32_t phase;                                                                 // 24 bits
    uint32_t noise;                                                                 // 23 bits
    uint32_t testTime;                                                              // Cycles the test bit has been on
    uint32_t counter;                                                               // The envelope's : 15 bits
    uint16_t last;                                                                  // What it put out, 12 bits
    int32_t fades;                                                                  // With no waveform : cycles until that fades a little more
    uint8_t state,level,exponent,slow;
    bool stuck,rose;                                                                // Envelope at 0. Top bit has just been set
    uint16_t rate,pitch,width;                                                      // From the registers : the envelope's now, the
                                                                                    // oscillator's, and the pulse's
    uint32_t noiseFrom,noiseOut;                                                    // What that noise puts out
} VOICE;

typedef struct {
    VOICE voice[3];
    uint8_t reg[32];
    float low,band;                                                                 // The filter's
    float cutoff,damping,volume;                                                    // From the registers
} SID;

static SIDCHIP chips[SID_CHIPS];
static SID *sids;                                                                   // Core 1's
static EVENT *events;
static uint32_t in = 0,out = 0;
static bool lost = false;                                                           // The queue was full
static uint32_t machineTime = 0;                                                    // Which core 1 looks at

static uint8_t shadow[SID_CHIPS][32];                                               // Core 0's : what was written
static VOICE third[SID_CHIPS];                                                      // and voice 3
static int64_t thirdTime[SID_CHIPS];

static float cutoffs[2][CUTOFFS];
static float stepsASecond;
static uint32_t cyclesPerStep;                                                      // x 65536
static uint32_t playTime = 0,playPart = 0;                                          // Where the sound has got to
static float steady = 0.0f;                                                         // The output's average, taken away

#define GET(v)          __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)        __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

static const uint16_t rates[16] = { 9,32,63,95,149,220,267,313,392,977,1954,3126,3907,11720,19532,31251 };

// *******************************************************************************************
//
//                                          A voice
//
// *******************************************************************************************

static inline void _Rate(VOICE *v,const uint8_t *r) {
    v->rate = rates[(v->state == RELEASE) ? r[6] & 15 : (v->state == ATTACK) ? r[5] >> 4 : r[5] & 15];
}

/**
 * @brief      The envelope takes a step.
 */
static void _Step(VOICE *v,const uint8_t *r) {
    if (v->state != ATTACK && ++v->exponent < v->slow) return;
    v->exponent = 0;
    if (v->stuck) return;
    switch (v->state) {
        case ATTACK:
            if (++v->level == 0xFF) { v->state = DECAY;_Rate(v,r); }
            break;
        case DECAY:
            if (v->level != (r[6] >> 4) * 17) v->level--;
            break;
        case RELEASE:
            v->level--;
            break;
    }
    switch (v->level) {                                                             // It slows as it falls.
        case 0xFF:  v->slow = 1;break;
        case 0x5D:  v->slow = 2;break;
        case 0x36:  v->slow = 4;break;
        case 0x1A:  v->slow = 8;break;
        case 0x0E:  v->slow = 16;break;
        case 0x06:  v->slow = 30;break;
        case 0x00:  v->slow = 1;v->stuck = true;break;
    }
}

/**
 * @brief      Move a voice on. The counter goes on until it is the same as the rate's : so if the rate is made
 *             less than it is already, it has to go all the way round first (the "ADSR delay bug").
 */
static inline __attribute__((always_inline)) void _Advance(VOICE *v,const uint8_t *r,uint32_t cycles,bool is8580) {
    if (v->counter < v->rate && v->counter + cycles < v->rate) v->counter += cycles; // (Mostly there is no step.)
    else {
        uint32_t left = cycles;
        while (true) {
            const uint32_t next = (v->counter < v->rate) ? v->rate - v->counter : v->rate + 0x7FFF - v->counter;
            if (next > left) { v->counter += left;if (v->counter >= 0x7FFF) v->counter -= 0x7FFF;break; }
            left -= next;v->counter = 0;
            _Step(v,r);
        }
    }
    if ((r[4] & 0xF0) == 0 && v->last != 0) {
        v->fades -= cycles;
        while (v->fades <= 0 && v->last != 0) { v->last &= v->last >> 1;v->fades += fadeBit[is8580]; }
    }
    v->rose = false;
    if (r[4] & 8) { v->phase = 0;v->testTime += cycles;return; }                    // Test : held at 0
    const uint32_t old = v->phase,add = v->pitch * cycles;
    v->phase = (old + add) & 0xFFFFFF;
    v->rose = !(old & 0x800000) && (v->phase & 0x800000);
    uint32_t clocks = ((old + add + 0x80000) >> 20) - ((old + 0x80000) >> 20);      // Each time bit 19 is set
    if (clocks > 64) clocks = 64;                                                   // (It is as random as any.)
    while (clocks-- != 0) v->noise = ((v->noise << 1) | (((v->noise >> 22) ^ (v->noise >> 17)) & 1)) & 0x7FFFFF;
}

static inline uint32_t _Noise(uint32_t n) {
    return ((n >> 11) & 0x800) | ((n >> 10) & 0x400) | ((n >> 7) & 0x200) | ((n >> 5) & 0x100) |
           ((n >> 4) & 0x80) | ((n >> 1) & 0x40) | ((n << 1) & 0x20) | ((n << 2) & 0x10);
}

/**
 * @brief      What a voice puts out, 12 bits. With more than one waveform on, each pulls the others' 1s down, and
 *             in a 6581 the bit next to it as well.
 */
static inline __attribute__((always_inline)) uint32_t _Wave(VOICE *v,const VOICE *before,const uint8_t *r,bool is8580) {
    const uint8_t control = r[4];
    uint32_t n = 0xFFF;
    if ((control & 0xF0) == 0) return v->last;                                      // None : it stays, and fades.
    if (control & 0x10) {                                                           // Triangle, and ring modulation
        const uint32_t top = (control & 4) ? v->phase ^ before->phase : v->phase;
        n &= (((top & 0x800000) ? ~v->phase : v->phase) >> 11) & 0xFFF;
    }
    if (control & 0x20) n &= v->phase >> 12;                                        // Sawtooth
    if (control & 0x40) {                                                           // Pulse. It comes a cycle late.
        const uint32_t was = (v->phase - v->pitch) & 0xFFFFFF;
        if (!(control & 8) && (was >> 12) < v->width) n = 0;
    }
    const uint32_t which = control & 0xF0;
    if (which == 0x30 || which == 0x50 || which == 0x60 || which == 0x70) n &= is8580 ? (n << 1) | 0x001 : (n << 1) & (n << 2);
    if (control & 0x80) {
        if (v->noise != v->noiseFrom) { v->noiseFrom = v->noise;v->noiseOut = _Noise(v->noise); }
        const uint32_t noise = v->noiseOut;
        n &= noise;
        if (which != 0x80) {                                                        // It is written into the noise, which stops.
            const uint32_t gone = noise & ~n;
            v->noise &= ~(((gone & 0x800) << 11) | ((gone & 0x400) << 10) | ((gone & 0x200) << 7) | ((gone & 0x100) << 5) |
                          ((gone & 0x80) << 4) | ((gone & 0x40) << 1) | ((gone & 0x20) >> 1) | ((gone & 0x10) >> 2));
        }
    }
    v->last = n;
    return n;
}

/**
 * @brief      A register is written.
 */
static void _Write(VOICE *voices,uint8_t *regs,int reg,uint8_t d,int first,bool is8580) {
    const uint8_t before = regs[reg];
    if (reg >= 21 || reg / 7 < first) { regs[reg] = d;return; }
    VOICE *v = &voices[reg / 7 - first];
    const uint8_t *r = regs + reg / 7 * 7;
    if (reg % 7 != 4) {
        regs[reg] = d;
        v->pitch = r[0] | (r[1] << 8);v->width = r[2] | ((r[3] & 15) << 8);
        _Rate(v,r);
        return;
    }
    if ((before & 0xF0) != 0 && (d & 0xF0) == 0) {                                  // What it puts out now is what stays.
        _Wave(v,(first == 0) ? &voices[(reg / 7 + 2) % 3] : v,regs + reg - 4,is8580);
        v->fades = fadeStart[is8580];
    }
    regs[reg] = d;
    if (!(before & 1) && (d & 1)) { v->state = ATTACK;v->stuck = false; }
    if ((before & 1) && !(d & 1)) v->state = RELEASE;
    _Rate(v,r);
    if (!(before & 8) && (d & 8)) v->testTime = 0;
    if ((before & 8) && !(d & 8)) {
        if (v->testTime > 0x8000) v->noise = 0x7FFFF8;                              // Long enough to start the noise again
        else v->noise = ((v->noise << 1) | ((~v->noise >> 17) & 1)) & 0x7FFFFF;
    }
}

static void _ResetVoice(VOICE *v) {
    memset(v,0,sizeof(VOICE));
    v->noise = 0x7FFFF8;v->state = RELEASE;v->slow = 1;v->stuck = true;
    v->rate = rates[0];v->noiseFrom = v->noise;v->noiseOut = _Noise(v->noise);      // (The registers are 0 as well.)
}

// *******************************************************************************************
//
//                                      Core 0 : the machine
//
// *******************************************************************************************

/**
 * @brief      The clock it is given : it, and so its notes, are faster in an NTSC machine.
 */
void SIDSetClock(int clock) { cyclesPerStep = (uint32_t)(65536.0 * clock / stepsASecond + 0.5); }

/**
 * @brief      The filter's cutoff. An 8580's is a straight line ; a 6581's hardly changes, then rises steeply.
 *             (They are all different, so this is one that is about usual.)
 */
static float _Cutoff(bool is8580,int n) {
    static const uint16_t points[][2] = { { 0,220 },{ 256,250 },{ 384,300 },{ 512,420 },{ 640,780 },{ 768,1600 },{ 896,3200 },
                    { 1023,5400 },{ 1152,7200 },{ 1280,9500 },{ 1408,12000 },{ 1536,14500 },{ 1792,17000 },{ 2048,18000 } };
    if (is8580) return 30.0f + n * 6.1f;
    int i = 0;
    while (n >= points[i + 1][0]) i++;
    return points[i][1] + (float)(n - points[i][0]) * (points[i + 1][1] - points[i][1]) / (points[i + 1][0] - points[i][0]);
}

bool SIDInitialise(int sampleRate) {
    #ifdef RUNTIME
    events = malloc(sizeof(EVENT) * EVENTS);sids = calloc(SID_CHIPS,sizeof(SID));
    #else
    events = heap_caps_malloc(sizeof(EVENT) * EVENTS,MALLOC_CAP_SPIRAM);
    sids = heap_caps_calloc(SID_CHIPS,sizeof(SID),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    #endif
    if (events == NULL || sids == NULL) return false;
    const float stepRate = (float)sampleRate * STEPS;
    stepsASecond = stepRate;SIDSetClock(SID_CLOCK);
    for (int m = 0;m < 2;m++) for (int i = 0;i < CUTOFFS;i++) {
        const float f = 2.0f * sinf(3.14159265f * _Cutoff(m != 0,i * 8 + 4) / stepRate);
        cutoffs[m][i] = (f > 0.95f) ? 0.95f : f;                                    // (Any more isn't stable.)
    }
    chips[0] = (SIDCHIP){ SID_USUAL,false,255,255 };
    for (int c = 0;c < SID_CHIPS;c++) for (int i = 0;i < 3;i++) _ResetVoice(&sids[c].voice[i]);
    SIDReset(0);
    return true;
}

void SIDSetChip(int n,const SIDCHIP *chip) { if (n >= 0 && n < SID_CHIPS) chips[n] = *chip; }
void SIDGetChip(int n,SIDCHIP *chip) { *chip = chips[n & (SID_CHIPS - 1)]; }

static void KEEPINRAM(_Put)(int chip,int reg,uint8_t d,int64_t now) {
    if (in - GET(out) >= EVENTS) { SET(lost,true);return; }                         // It will copy them all instead.
    events[in % EVENTS] = (EVENT){ (uint32_t)now,chip,reg,d };
    SET(in,in + 1);
}

/**
 * @brief      Which SID is at an address. The first is also wherever there is no other in $D400 to $D4FF, and in
 *             C64 mode to $D7FF.
 */
static int KEEPINRAM(_Find)(uint16_t a) {
    for (int i = 1;i < SID_CHIPS;i++) if (chips[i].address == (a & 0xFFE0)) return i;
    return ((a & 0xFC00) == SID_USUAL && chips[0].address != 0) ? 0 : -1;
}

void SIDReset(int64_t now) {
    memset(shadow,0,sizeof(shadow));
    for (int i = 0;i < SID_CHIPS;i++) {
        _ResetVoice(&third[i]);thirdTime[i] = now;
        _Put(i,RESET_EVENT,0,now);
    }
    SET(machineTime,(uint32_t)now);
}

static void _MoveThird(int n,int64_t now) {
    if (now > thirdTime[n]) { _Advance(&third[n],shadow[n] + 14,(uint32_t)(now - thirdTime[n]),chips[n].is8580);thirdTime[n] = now; }
}

void KEEPINRAM(SIDWriteAt)(uint16_t a,uint8_t d,int64_t now) {
    const int n = _Find(a);
    if (n < 0) return;
    const int reg = a & 31;
    if (reg >= 14 && reg < 21) _MoveThird(n,now);
    _Write(&third[n],shadow[n],reg,d,2,chips[n].is8580);
    _Put(n,reg,d,now);
}

int SIDReadAt(uint16_t a,int64_t now) {
    const int n = _Find(a);
    if (n < 0) return -1;
    switch (a & 31) {
        case 25: case 26:   return 0xFF;                                            // Paddles
        case 27:            _MoveThird(n,now);return _Wave(&third[n],&third[n],shadow[n] + 14,chips[n].is8580) >> 4;
        case 28:            _MoveThird(n,now);return third[n].level;
    }
    return 0;
}

void SIDAdvance(int64_t now) { SET(machineTime,(uint32_t)now); }

// *******************************************************************************************
//
//                                      Core 1 : the sound
//
// *******************************************************************************************

/**
 * @brief      The filter's settings and the volume, from the registers.
 */
static void _Settings(SID *s,bool is8580) {
    const uint8_t *r = s->reg;
    s->cutoff = cutoffs[is8580][((r[0x15] & 7) | (r[0x16] << 3)) >> 3];
    s->damping = 1.0f / (0.707f + (r[0x17] >> 4) * (1.0f / 15.0f));
    s->volume = (float)(r[0x18] & 15);
}

/**
 * @brief      Move a SID on, and add what it puts out. A voice is 1 from top to bottom, and in a 6581 it is about
 *             a half when silent : that, times the volume, is how digis are heard.
 */
static inline __attribute__((always_inline)) float _Sound(SID *s,uint32_t cycles,bool is8580) {
    const uint8_t *r = s->reg;
    for (int i = 0;i < 3;i++) _Advance(&s->voice[i],r + i * 7,cycles,is8580);
    if ((r[4] | r[11] | r[18]) & 2) {                                               // Sync
        for (int i = 0;i < 3;i++) if ((r[i * 7 + 4] & 2) && s->voice[(i + 2) % 3].rose) s->voice[i].phase = 0;
    }
    const uint8_t route = r[0x17],mode = r[0x18];
    float direct = 0.0f,filtered = 0.0f;
    for (int i = 0;i < 3;i++) {
        VOICE *v = &s->voice[i];
        float voice = is8580 ? 0.02f : 0.5f;
        if (v->level != 0 || (r[i * 7 + 4] & 0x80)) {                               // (Noise can be changed by what it puts out.)
            const int wave = (int)_Wave(v,&s->voice[(i == 0) ? 2 : i - 1],r + i * 7,is8580) - (is8580 ? 0x800 : 0x380);
            voice = (float)(wave * v->level) * (1.0f / (4096.0f * 255.0f)) + (is8580 ? 0.02f : 0.5f);
        }
        if (route & (1 << i)) filtered += voice;
        else if (i != 2 || !(mode & 0x80)) direct += voice;                         // (Voice 3 can be off.)
    }
    s->low += s->cutoff * s->band;
    const float high = filtered - s->low - s->damping * s->band;
    s->band += s->cutoff * high;
    if (mode & 0x10) direct += s->low;
    if (mode & 0x20) direct += s->band;
    if (mode & 0x40) direct += high;
    return direct * s->volume * (1.0f / 15.0f);
}

static void _Apply(const EVENT *e) {
    SID *s = &sids[e->chip];
    if (e->reg != RESET_EVENT) {
        _Write(s->voice,s->reg,e->reg,e->data,0,chips[e->chip].is8580);
        if (e->reg >= 21) _Settings(s,chips[e->chip].is8580);
        return;
    }
    for (int i = 0;i < 3;i++) _ResetVoice(&s->voice[i]);
    memset(s->reg,0,sizeof(s->reg));s->low = s->band = 0.0f;
    _Settings(s,chips[e->chip].is8580);
}

/**
 * @brief      Do the writes up to a time.
 */
static inline void _Writes(uint32_t until) {
    while (out != GET(in) && (int32_t)(events[out % EVENTS].time - until) <= 0) {
        _Apply(&events[out % EVENTS]);
        SET(out,out + 1);
    }
}

static void _Make(int16_t *stereo,int frames,uint32_t step,uint32_t until) {
    struct { SID *s;float left,right;bool is8580; } on[SID_CHIPS];                  // Those there are
    int count = 0;
    for (int c = 0;c < SID_CHIPS;c++) {
        const SIDCHIP chip = chips[c];
        if (chip.address == 0) continue;
        on[count].s = &sids[c];on[count].left = chip.left;on[count].right = chip.right;on[count++].is8580 = chip.is8580;
        _Settings(&sids[c],chip.is8580);                                            // (It may be another sort now.)
    }
    const uint32_t queued = GET(in);                                                // Any that come after are for later than this.
    bool waiting = out != queued;
    uint32_t next = events[out % EVENTS].time;                                      // When the next write is, if there is one
    for (;frames > 0;frames--) {
        float left = 0.0f,right = 0.0f;
        for (int i = 0;i < STEPS;i++) {
            playPart += step;
            const uint32_t cycles = playPart >> 16;
            playPart &= 0xFFFF;
            if ((int32_t)(until - playTime) > (int32_t)cycles) playTime += cycles;  // (Stopped : the same sound goes on.)
            if (waiting && (int32_t)(next - playTime) <= 0) {
                _Writes(playTime);
                waiting = (int32_t)(queued - out) > 0;next = events[out % EVENTS].time;
            }
            for (int c = 0;c < count;c++) {
                const float n = on[c].is8580 ? _Sound(on[c].s,cycles,true) : _Sound(on[c].s,cycles,false);
                left += n * on[c].left;right += n * on[c].right;
            }
        }
        left *= 1.0f / (STEPS * 255.0f);right *= 1.0f / (STEPS * 255.0f);
        steady += ((left + right) * 0.5f - steady) * 0.0005f;                       // Nothing below about 4Hz
        const int l = (int)((left - steady) * LEVEL),r = (int)((right - steady) * LEVEL);
        *stereo++ = (l > 32767) ? 32767 : (l < -32768) ? -32768 : l;
        *stereo++ = (r > 32767) ? 32767 : (r < -32768) ? -32768 : r;
    }
}

void SIDFill(int16_t *stereo,int frames) {
    static float average = PLAY_BEHIND;
    const uint32_t now = GET(machineTime);
    int32_t behind = (int32_t)(now - playTime);
    if (GET(lost)) {                                                                // Start again, from what was written.
        SET(lost,false);
        SET(out,GET(in));
        for (int c = 0;c < SID_CHIPS;c++) for (int r = 0;r < 32;r++) _Write(sids[c].voice,sids[c].reg,r,shadow[c][r],0,chips[c].is8580);
    }
    if (behind > PLAY_MOST || behind < 0) {                                         // Faster than real, or restarted
        playTime = now - PLAY_BEHIND;
        _Writes(playTime);
        behind = PLAY_BEHIND;average = PLAY_BEHIND;
    }
    average += ((float)behind - average) * 0.02f;
    float change = (average - PLAY_BEHIND) * (0.005f / (PLAY_BEHIND / 2));
    change = (change > 0.005f) ? 0.005f : (change < -0.005f) ? -0.005f : change;
    _Make(stereo,frames,(uint32_t)((float)cyclesPerStep * (1.0f + change)),now);
}

void SIDMake(int64_t until,int16_t *stereo,int frames) { _Make(stereo,frames,cyclesPerStep,(uint32_t)until); }
