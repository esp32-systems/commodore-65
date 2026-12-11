// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      render.c
//      Purpose :   The display in the runtime : the frame buffer, shown in the window.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

static uint8_t *frameBuffer = NULL;                                                 // As the board's : 3 bytes a pixel,
static SDL_Surface *frameSurface = NULL;                                            // blue, green, red.

/**
 * @brief      Start the display : the frame buffer, all black.
 */
void DSPInitialise(void) {
    if (frameBuffer != NULL) return;
    frameBuffer = calloc(DSP_STRIDE * DSP_HEIGHT,1);
    frameSurface = SDL_CreateSurfaceFrom(DSP_WIDTH,DSP_HEIGHT,SDL_PIXELFORMAT_BGR24,frameBuffer,DSP_STRIDE);
}

/**
 * @return     The frame buffer : DSP_HEIGHT lines of DSP_STRIDE bytes, 3 bytes a pixel
 *             (blue, green, red).
 */
uint8_t *DSPGetFrameBuffer(void) {
    return frameBuffer;
}

/**
 * @brief      Make lines written show : the window is drawn from the frame buffer each
 *             frame, so there is nothing to do.
 *
 * @param[in]  y      First line
 * @param[in]  lines  Number of lines
 */
void DSPFlush(int y,int lines) {
}

/**
 * @brief      Show the frame buffer, scaled to fit the window.
 *
 * @param      surface  The window's surface ; NULL (headless) draws nothing.
 */
void RNDRender(SDL_Surface *surface) {
    if (surface == NULL || frameSurface == NULL) return;
    SDL_BlitSurfaceScaled(frameSurface,NULL,surface,NULL,SDL_SCALEMODE_LINEAR);
}
