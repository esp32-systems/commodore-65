// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic3_output.c
//      Purpose :   VIC-III : lines drawn, to the display, on the board by core 1.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      vic3.c draws each line into a buffer from VICOutputBuffer(), then VICOutputLine() puts
//      it on the display : if it is not what is there already (a hash of each line is kept),
//      it is scaled, and copied to the frame buffer.
//
//      On the board that is as much work as drawing, so a task on core 1 does it, while core
//      0 carries on with the C65. The buffers are a ring : core 0 fills the one at head, core
//      1 empties the one at tail, in order. If they are all full core 0 waits. Only core 1 uses
//      the hashes, and what core 0 knows of the display comes with each line (VICOUTPUT).
//
//      Anything else that draws on the display gets it from DSPGetFrameBuffer(), which waits
//      for the lines queued here first (DSPSetWait()).
//

#include <string.h>
#include "vic3_module_local.h"

static uint32_t lineHash[SCREEN_HEIGHT * 2];                                        // What is on the display.

/**
 * @brief      Copy a line to the display, if it has changed : normally 2 pixels to 3
 *             across, in the middle; a wide (H1280) line 1 to 1 across the whole display,
 *             without the side borders.
 *
 * @param      source  The line
 * @param[in]  o       What it is, and where it goes
 */
static void _Output(uint32_t *source,const VICOUTPUT *o) {
    int count = o->wide ? SCREEN_WIDTH * 2 : SCREEN_WIDTH;
    if (o->mono) {                                                                  // No colour : grey.
        for (int i = 0;i < count;i++) {
            uint32_t c = source[i];
            uint32_t g = (((c >> 16) & 0xFF) * 77 + ((c >> 8) & 0xFF) * 150 + (c & 0xFF) * 29) >> 8;
            source[i] = g * 0x010101;
        }
    }
    uint32_t h1 = 2166136261u ^ (o->wide ? 1 : 0) ^ (o->rows << 1),h2 = 0x811C9DC5u ^ 0x5A5A; // FNV-1a, and how it is drawn :
    for (int i = 0;i < count;i += 2) {                                              // two halves (even and odd pixels),
        h1 = (h1 ^ source[i]) * 16777619u;                                          // so the multiplies overlap.
        h2 = (h2 ^ source[i+1]) * 16777619u;
    }
    uint32_t hash = h1 ^ (h2 * 0x9E3779B1u);
    if (!o->always && lineHash[o->slot] == hash) return;
    lineHash[o->slot] = hash;
    uint8_t *out = DSPRowBuffer();                                                  // Built here (internal RAM), then copied
    if (o->wide) {                                                                  // to its rows.
        uint8_t *p = out;
        uint32_t *s = source + (SCREEN_WIDTH * 2 - DSP_WIDTH) / 2;                  // (The middle 1280.)
        for (int i = 0;i < DSP_WIDTH;i++) {
            uint32_t a = *s++;
            p[0] = a;p[1] = a >> 8;p[2] = a >> 16;
            p += 3;
        }
    } else {
        if (o->clearSides) {
            memset(out,0,OUT_X * DSP_BYTES_PER_PIXEL);
            memset(out + (OUT_X + OUT_WIDTH) * DSP_BYTES_PER_PIXEL,0,(DSP_WIDTH - OUT_X - OUT_WIDTH) * DSP_BYTES_PER_PIXEL);
        }
        uint8_t *p = out + OUT_X * DSP_BYTES_PER_PIXEL;
        for (int i = 0;i < SCREEN_WIDTH;i += 2) {                                   // 2 pixels to 3
            uint32_t a = source[i],b = source[i+1];
            p[0] = a;p[1] = a >> 8;p[2] = a >> 16;
            p[3] = a;p[4] = a >> 8;p[5] = a >> 16;
            p[6] = b;p[7] = b >> 8;p[8] = b >> 16;
            p += 9;
        }
    }
    bool wholeWidth = o->wide || o->clearSides;
    int width = wholeWidth ? DSP_STRIDE : OUT_WIDTH * DSP_BYTES_PER_PIXEL;
    int from = wholeWidth ? 0 : OUT_X * DSP_BYTES_PER_PIXEL;
    DSPRowOutput(out,from,width,OUT_Y + o->row,o->rows);
}

#ifdef RUNTIME

// *******************************************************************************************
//
//                              On the PC : done at once
//
// *******************************************************************************************

static uint32_t buffer[SCREEN_WIDTH * 2];

void VICOutputInitialise(void) {
}

uint32_t *VICOutputBuffer(void) {
    return buffer;
}

void VICOutputLine(const VICOUTPUT *out) {
    _Output(buffer,out);
}

#else

// *******************************************************************************************
//
//                              On the board : by core 1
//
// *******************************************************************************************

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define OUTPUT_CORE     (1)
#define OUTPUT_PRIORITY (3)                                                         // Below the sound's and USB's : they
                                                                                    // are short, and can't wait.
#define LINES           (8)                                                         // In the ring (a power of 2)

static uint32_t buffers[LINES][SCREEN_WIDTH * 2];
static VICOUTPUT outputs[LINES];
static uint32_t head = 0,tail = 0;                                                  // Lines queued, and done, ever.
static bool sleeping = false;                                                       // The task is waiting to be told.
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void _OutputTask(void *arg) {
    while (true) {
        while (GET(tail) != GET(head)) {
            int n = tail % LINES;
            _Output(buffers[n],&outputs[n]);
            SET(tail,tail + 1);
        }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (GET(tail) == GET(head)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);         // (after this, core 0 sees sleeping).
        SET(sleeping,false);
    }
}

/**
 * @brief      Wait until all the lines have been output (the frame buffer is wanted).
 */
static void _WaitForLines(void) {
    while (GET(tail) != GET(head)) { }
}

/**
 * @brief      Start the task.
 */
void VICOutputInitialise(void) {
    if (task != NULL) return;
    xTaskCreatePinnedToCore(_OutputTask,"vic",4096,NULL,OUTPUT_PRIORITY,&task,OUTPUT_CORE);
    DSPSetWait(_WaitForLines);
}

/**
 * @return     Where to draw the next line : waits for one to be free.
 */
uint32_t *VICOutputBuffer(void) {
    while (head - GET(tail) == LINES) { }
    return buffers[head % LINES];
}

/**
 * @brief      Queue the line drawn in the last VICOutputBuffer().
 */
void VICOutputLine(const VICOUTPUT *out) {
    outputs[head % LINES] = *out;
    SET(head,head + 1);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

#endif
