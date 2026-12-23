// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Sound test : a beep, then a 440Hz tone on the left only, the right only,
//                  then both, two seconds each, over and over.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <math.h>
#include "c65pc.h"

#define TONE_HZ     (440)
#define TONE_LEVEL  (8000)

static volatile int channels = 0;                                                   // Bit 0 left, bit 1 right.
static uint32_t phase = 0;

/**
 * @brief      The sound source : a sine wave on the channels selected.
 *
 * @param      stereo  Samples, left then right
 * @param[in]  frames  Number of pairs
 */
static void ToneSource(int16_t *stereo,int frames) {
    uint32_t step = (uint32_t)(((uint64_t)TONE_HZ << 32) / SNDGetSampleFrequency());
    for (int i = 0;i < frames;i++) {
        int16_t level = (int16_t)(sinf((float)phase * (2.0f * (float)M_PI / 4294967296.0f)) * TONE_LEVEL);
        phase += step;
        stereo[i*2] = (channels & 1) ? level : 0;
        stereo[i*2+1] = (channels & 2) ? level : 0;
    }
}

/**
 * @brief      Play the test for ever.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    SNDInitialise();
    SNDSetSource(ToneSource);
    LOG("Sound started, %d samples a second",SNDGetSampleFrequency());
    SNDBeep(1000,300);
    COMWait(1000);
    static const char *names[] = { "","left","right","both" };
    while (COMAppRunning()) {
        for (int c = 1;c <= 3;c++) {
            LOG("Tone : %s",names[c]);
            channels = c;
            COMWait(2000);
        }
        channels = 0;
        COMWait(1000);
    }
    return 0;
}
