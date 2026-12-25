// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_c64video.c
//      Purpose :   C64 mode's picture.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Core 0 queues a copy of each line's VICLINE as it ends, and core 1 draws it. The PC draws it at once.
//      A line the same as it was in the last frame isn't drawn. The VIC-III's lines go another way (vic3_output.c).
//
//      The VIC's 384 x 240 is shown 3 x 3, so 1152 x 720 in the middle of 1280 x 720. From c128_video.c.
//

#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "common_module.h"
#include "display_module.h"
#include "c65_c64.h"
#include "vic3_module.h"
#include "vic_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define LEFT            ((DSP_WIDTH - VIC_WIDTH * 3) / 2 * DSP_BYTES_PER_PIXEL)

static bool drawing = false;
static volatile bool redraw = true;                                                 // The next frame, all of it
static VICLINE *seen;                                                               // The last frame's
static bool *sideOpen;                                                              // The side border is off after a line

static void *_Allocate(int size,bool internal) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | (internal ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM));
    #endif
}

static inline int _Size(const VICLINE *l) { return offsetof(VICLINE,change) + l->changes * sizeof(l->change[0]); }

/**
 * @brief      Draw a line, if it isn't what is there already.
 */
static void KEEPINRAM(_Do)(const VICLINE *l) {
    static bool all = false,sideChanged = false;
    static uint32_t pixels[VIC_WIDTH];
    const int y = l->line - VIC_TOP;
    if (y == 0) { all = redraw;redraw = false;sideChanged = false; }
    const int size = _Size(l);
    if (!all && !sideChanged && memcmp(&seen[y],l,size) == 0) return;
    memcpy(&seen[y],l,size);
    bool open = (y > 0) ? sideOpen[y - 1] : false;
    VICDraw(l,pixels,&open);
    sideChanged = open != sideOpen[y];sideOpen[y] = open;
    uint8_t *buffer = DSPRowBuffer();
    uint32_t *to = (uint32_t *)(buffer + LEFT);
    const uint32_t *from = pixels;
    for (int i = 0;i < VIC_WIDTH / 4;i++,from += 4,to += 9) {                       // 4 pixels are 9 words.
        const uint32_t a = from[0],b = from[1],c = from[2],d = from[3];
        to[0] = a | (a << 24);to[1] = (a >> 8) | (a << 16);to[2] = (a >> 16) | (b << 8);
        to[3] = b | (b << 24);to[4] = (b >> 8) | (c << 16);to[5] = (c >> 16) | (c << 8);
        to[6] = c | (d << 24);to[7] = (d >> 8) | (d << 16);to[8] = (d >> 16) | (d << 8);
    }
    DSPRowOutput(buffer,LEFT,VIC_WIDTH * 3 * DSP_BYTES_PER_PIXEL,y * 3,3);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
static void _Queue(const VICLINE *l) { _Do(l); }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }

#else

#define JOBS_MOST       (128)                                                       // Powers of 2
#define JOBS_LEAST      (32)
#define LEAVE_FREE      (24 * 1024)                                                 // Of what DMA can use, for the SD card, the 1541 and so on
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static VICLINE *jobs;
static int jobCount = JOBS_MOST;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % jobCount]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

static void KEEPINRAM(_Queue)(const VICLINE *l) {
    if (added - GET(taken) >= jobCount) { _Wake();while (added - GET(taken) >= jobCount) { } }
    memcpy(&jobs[added % jobCount],l,_Size(l));
    SET(added,added + 1);
    if (l->line == VIC_TOP + VIC_HEIGHT - 1 || l->line == C65_LINES - 1 || added - GET(taken) >= WAKE_AT) _Wake();
}

bool KEEPINRAM(VIDReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn, and the VIC-III's lines, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task || VIC3IsOutputting()) return;          // (It is the drawing that wants it.)
    _Wake();
    while (!VIDReady()) vTaskDelay(1);
    VIC3Flush();
}

static bool _QueueInitialise(void) {
    const int together = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    const int spare = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) - LEAVE_FREE;
    const int space = (together < spare) ? together : spare;
    while (jobCount > JOBS_LEAST && jobCount * (int)sizeof(VICLINE) > space) jobCount /= 2;
    jobs = _Allocate(jobCount * sizeof(VICLINE),true);
    const bool internal = jobs != NULL;
    if (!internal) { jobCount = JOBS_MOST;jobs = _Allocate(jobCount * sizeof(VICLINE),false); }
    LOG("The video queue is %d lines of %d bytes, in %s memory. %d is free for DMA",jobCount,(int)sizeof(VICLINE),internal ? "internal" : "external",
        (int)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"vic2",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

// *******************************************************************************************
//
//                                      What the machine calls
//
// *******************************************************************************************

bool VIDInitialise(void) {
    seen = _Allocate(VIC_HEIGHT * sizeof(VICLINE),false);sideOpen = _Allocate(VIC_HEIGHT * sizeof(bool),true);
    return seen != NULL && sideOpen != NULL && _QueueInitialise();
}

void VIDRedraw(void) { redraw = true; }

/**
 * @brief      The picture is to be C64 mode's, or the VIC-III's. They aren't the same size.
 */
void VIDShow(bool c64) {
    VIDFlush();
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); }
    if (c64) redraw = true; else VIC3Redraw();
}

void VIDStartFrame(bool draw) { drawing = draw; }

void KEEPINRAM(VIDEndLine)(int line) { if (drawing && line >= VIC_TOP && line < VIC_TOP + VIC_HEIGHT) _Queue(vic.now); }
