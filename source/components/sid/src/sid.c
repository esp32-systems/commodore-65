// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sid.c
//      Purpose :   MOS 6581 SID sound chip emulation.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      SIDWrite() only stores the register : SIDRender() (called from the sound task) does
//      everything else, so only it changes the voices, and the two need no locking. A gate
//      change is counted by SIDWrite(), so it is seen when rendering (up to a sound block
//      late) even if the gate went off and on again in between.
//
//      Each sample, the oscillators move on a sample's worth of cycles. The envelope steps
//      at the 6581's rates (with the slower steps of the exponential decay), and the filter
//      is a state variable one, with a cutoff roughly the 6581's (30Hz to 12kHz).
//

#include <math.h>
#include <string.h>
#include "sid_module.h"

enum { ENV_ATTACK,ENV_DECAY,ENV_RELEASE };

//
//      Cycles between envelope steps, for each rate (attack; decay and release are the same,
//      the "3 times longer" being the exponential slowing).
//
static const uint16_t envelopePeriod[16] = {
    9,32,63,95,149,220,267,313,392,977,1954,3126,3907,11720,19532,31251
};

/**
 * @brief      Set up a SID, and reset it.
 *
 * @param      sid         The SID
 * @param[in]  sampleRate  Samples a second it is rendered at
 */
void SIDInitialise(SIDSTATE *sid,int sampleRate) {
    sid->sampleRate = sampleRate;
    sid->phaseStep = (uint32_t)(256.0 * SID_CLOCK / sampleRate);                    // Phase (x256) per unit of frequency
    sid->cyclesPerSample = (uint32_t)(256.0 * SID_CLOCK / sampleRate);
    SIDReset(sid);
}

/**
 * @brief      Reset : silent.
 */
void SIDReset(SIDSTATE *sid) {
    for (int i = 0;i < 32;i++) sid->registers[i] = 0;
    memset(sid->voice,0,sizeof(sid->voice));
    for (int v = 0;v < 3;v++) {
        sid->voice[v].noise = 0x7FFFF8;
        sid->voice[v].envState = ENV_RELEASE;
    }
    sid->low = sid->band = 0.0f;
}

/**
 * @brief      Write a register.
 */
void SIDWrite(SIDSTATE *sid,int reg,uint8_t data) {
    reg &= 31;
    if (reg < 21 && reg % 7 == 4 && ((sid->registers[reg] ^ data) & 1)) {          // A gate change : counted, so
        SIDVOICE *v = &sid->voice[reg / 7];                                         // one off and on again between
        if (data & 1) v->gateOns++; else v->gateOffs++;                             // two renders is still seen.
    }
    sid->registers[reg] = data;
}

/**
 * @brief      Read a register : voice 3's oscillator and envelope, and the paddles (none).
 */
uint8_t SIDRead(SIDSTATE *sid,int reg) {
    switch (reg & 31) {
        case 0x19:case 0x1A:    return 0xFF;                                        // Paddles
        case 0x1B:              return sid->voice[2].phase >> 24;                   // Oscillator 3 (top bits)
        case 0x1C:              return sid->voice[2].envLevel;                      // Envelope 3
        default:                return 0;                                           // Write only
    }
}

//
//      Clock the noise shift register.
//
static inline void _ClockNoise(SIDVOICE *v) {
    uint32_t bit = ((v->noise >> 22) ^ (v->noise >> 17)) & 1;
    v->noise = ((v->noise << 1) | bit) & 0x7FFFFF;
}

//
//      The noise output : 8 bits of the shift register, as 12.
//
static inline uint32_t _NoiseOutput(uint32_t n) {
    return (((n >> 22) & 1) << 11) | (((n >> 20) & 1) << 10) | (((n >> 16) & 1) << 9) | (((n >> 13) & 1) << 8) |
           (((n >> 11) & 1) << 7) | (((n >> 7) & 1) << 6) | (((n >> 4) & 1) << 5) | (((n >> 2) & 1) << 4);
}

/**
 * @brief      Move the envelope on a sample's cycles.
 */
static void _Envelope(SIDSTATE *sid,SIDVOICE *v,const volatile uint8_t *r) {
    if (v->gateOns != v->seenOns) {                                                 // Gate on (perhaps after off) :
        v->seenOns = v->gateOns;v->seenOffs = v->gateOffs;                          // attack.
        v->envState = ENV_ATTACK;
        if (!(r[4] & 1)) v->envState = ENV_RELEASE;                                 // (On and off again : release.)
    } else if (v->gateOffs != v->seenOffs) {                                        // Gate off : release.
        v->seenOffs = v->gateOffs;
        v->envState = ENV_RELEASE;
    }
    int rate;
    switch (v->envState) {
        case ENV_ATTACK:    rate = r[5] >> 4;break;
        case ENV_DECAY:     rate = r[5] & 15;break;
        default:            rate = r[6] & 15;break;
    }
    v->envCounter += sid->cyclesPerSample;
    uint32_t period = envelopePeriod[rate] << 8;
    while (v->envCounter >= period) {
        v->envCounter -= period;
        if (v->envState == ENV_ATTACK) {
            if (++v->envLevel == 255) v->envState = ENV_DECAY;
            continue;
        }
        uint8_t level = v->envLevel;                                                // Exponential : slower as it falls.
        uint8_t slow = (level >= 94) ? 1 : (level >= 55) ? 2 : (level >= 27) ? 4 : (level >= 15) ? 8 : (level >= 7) ? 16 : 30;
        if (++v->expCounter < slow) continue;
        v->expCounter = 0;
        if (v->envState == ENV_DECAY) {
            uint8_t sustain = (r[6] >> 4) * 17;
            if (level > sustain) v->envLevel--;
        } else if (level > 0) {
            v->envLevel--;
        }
    }
}

/**
 * @brief      A voice's waveform output now, 12 bits.
 */
static inline uint32_t _Waveform(SIDVOICE *v,SIDVOICE *ringSource,const volatile uint8_t *r) {
    uint8_t control = r[4];
    uint32_t acc = v->phase >> 8;                                                   // 24 bits
    uint32_t out = 0xFFF;
    bool any = false;
    if (control & 0x10) {                                                           // Triangle (ring modulated)
        uint32_t msb = acc & 0x800000;
        if (control & 0x04) msb ^= (ringSource->phase >> 8) & 0x800000;
        out &= ((msb ? ~acc : acc) >> 11) & 0xFFF;any = true;
    }
    if (control & 0x20) { out &= acc >> 12;any = true; }                            // Sawtooth
    if (control & 0x40) {                                                           // Pulse
        uint32_t width = r[2] | ((r[3] & 15) << 8);
        out &= ((control & 0x08) || (acc >> 12) >= width) ? 0xFFF : 0;any = true;
    }
    if (control & 0x80) { out &= _NoiseOutput(v->noise);any = true; }               // Noise
    return any ? out : 0x800;                                                       // None : the middle (silent)
}

/**
 * @brief      Render samples.
 *
 * @param      sid     The SID
 * @param      buffer  Where to put them, 16 bit signed (added to what is there)
 * @param[in]  count   How many
 * @param[in]  step    Samples apart (2 for one side of stereo)
 */
void SIDRender(SIDSTATE *sid,int16_t *buffer,int count,int step) {
    const volatile uint8_t *r = sid->registers;
    while (count--) {
        for (int i = 0;i < 3;i++) {                                                 // Oscillators
            SIDVOICE *v = &sid->voice[i];
            const volatile uint8_t *vr = r + i * 7;
            if (vr[4] & 0x08) {                                                     // Test : held at 0
                v->phase = 0;v->msbRise = false;continue;
            }
            uint32_t old = v->phase;
            uint32_t freq = vr[0] | (vr[1] << 8);
            v->phase = old + freq * sid->phaseStep;
            v->msbRise = !(old & 0x80000000) && (v->phase & 0x80000000);
            uint32_t clocks = ((v->phase >> 28) - (old >> 28)) & 15;                // Bit 19 cycles : noise clocks
            for (uint32_t c = 0;c < clocks && c < 8;c++) _ClockNoise(v);
        }
        for (int i = 0;i < 3;i++) {                                                 // Sync : reset by the voice before.
            int src = (i + 2) % 3;
            if ((r[i * 7 + 4] & 0x02) && sid->voice[src].msbRise) sid->voice[i].phase = 0;
        }
        float direct = 0.0f,filtered = 0.0f;
        uint8_t route = r[0x17],mode = r[0x18];
        for (int i = 0;i < 3;i++) {
            SIDVOICE *v = &sid->voice[i];
            _Envelope(sid,v,r + i * 7);
            int wave = (int)_Waveform(v,&sid->voice[(i + 2) % 3],r + i * 7) - 0x800;
            float out = (float)(wave * v->envLevel) / (2048.0f * 255.0f);           // -1 to 1
            if (route & (1 << i)) filtered += out;
            else if (i != 2 || !(mode & 0x80)) direct += out;                       // (Voice 3 can be off.)
        }
        if (mode & 0x70) {                                                          // The filter
            uint32_t cutoff = (r[0x15] & 7) | (r[0x16] << 3);
            float fc = 30.0f + cutoff * 5.8f;
            float f = 2.0f * sinf(3.14159265f * fc / sid->sampleRate);
            if (f > 1.0f) f = 1.0f;
            float q = 1.0f / (0.707f + (route >> 4) / 8.0f);
            float high = filtered - sid->low - q * sid->band;
            sid->band += f * high;
            sid->low += f * sid->band;
            float out = 0.0f;
            if (mode & 0x10) out += sid->low;
            if (mode & 0x20) out += sid->band;
            if (mode & 0x40) out += high;
            direct += out;
        } else {
            direct += filtered;
        }
        int sample = (int)(direct * (mode & 15) * (32767.0f / 15.0f / 3.0f));             // 3 voices at full : full scale
        int total = *buffer + sample;
        *buffer = (total > 32767) ? 32767 : (total < -32768) ? -32768 : total;
        buffer += step;
    }
}
