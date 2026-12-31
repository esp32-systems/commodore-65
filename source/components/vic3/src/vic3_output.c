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
//      vic3.c draws each line into a buffer from VIC3OutputBuffer(), then VIC3OutputLine() puts
//      it on the display : if it is not what is there already (a hash of each line is kept),
//      it is scaled, and copied to the frame buffer.
//
//      On the board that is as much work as drawing, so a task on core 1 does it, while core
//      0 carries on with the C65. The buffers are a ring : core 0 fills the one at head, core
//      1 empties the one at tail, in order. If they are all full core 0 waits. Only core 1 uses
//      the hashes, and what core 0 knows of the display comes with each line (VIC3OUTPUT).
//
//      Anything else that draws on the display gets it from DSPGetFrameBuffer(), which waits
//      for the lines queued here first (VIDFlush(), in c65_c64video.c).
//

#include <string.h>
#include "vic3_module_local.h"

static uint32_t lineHash[SCREEN_HEIGHT * 2];                                        // What is on the display.

//
//      4 pixels ($00RRGGBB) to the display's 3 bytes each (blue, green, red) : 3 whole words,
//      as a byte at a time is slow.
//
#define PACK4(p,a,b,c,d) { \
    uint32_t _b = (b),_c = (c); \
    (p)[0] = (a) | (_b << 24); \
    (p)[1] = (_b >> 8) | (_c << 16); \
    (p)[2] = (_c >> 16) | ((d) << 8); \
}

_Static_assert(SCREEN_WIDTH % 8 == 0 && OUT_X % 4 == 0 && DSP_WIDTH % 4 == 0,"Lines are done in whole words");

/**
 * @brief      The same for a wide (H1280) line : 1 to 1 across the whole display, without the
 *             side borders (which aren't drawn). They usually change, so it is made for the
 *             display and hashed together, and not output if it hasn't.
 */
static void _OutputWide(const uint32_t *source,const VIC3OUTPUT *o) {
    uint8_t *out = DSPRowBuffer();                                                  // (In internal RAM)
    uint32_t *p = (uint32_t *)out;
    const uint32_t *s = source + (SCREEN_WIDTH * 2 - DSP_WIDTH) / 2;                // The middle 1280
    uint32_t h1 = 2166136261u ^ 1 ^ (o->rows << 1),h2 = 0x811C9DC5u ^ 0x5A5A,h3 = 0x9747B28Cu; // FNV-1a, in three parts,
    for (int i = 0;i < DSP_WIDTH;i += 4) {                                          // so the multiplies overlap.
        const uint32_t b = s[1],c = s[2];
        const uint32_t w0 = s[0] | (b << 24),w1 = (b >> 8) | (c << 16),w2 = (c >> 16) | (s[3] << 8);
        p[0] = w0;p[1] = w1;p[2] = w2;
        h1 = (h1 ^ w0) * 16777619u;h2 = (h2 ^ w1) * 16777619u;h3 = (h3 ^ w2) * 16777619u;
        s += 4;p += 3;
    }
    const uint32_t hash = h1 ^ (h2 * 0x9E3779B1u) ^ (h3 * 0x85EBCA77u);
    if (!o->always && lineHash[o->slot] == hash) { DSPRowDiscard(out);return; }
    lineHash[o->slot] = hash;
    DSPRowOutput(out,0,DSP_STRIDE,OUT_Y + o->row,o->rows);
}

/**
 * @brief      Copy a line to the display, if it has changed : normally 2 pixels to 3
 *             across, in the middle.
 *
 * @param      source  The line
 * @param[in]  o       What it is, and where it goes
 */
static void _Output(uint32_t *source,const VIC3OUTPUT *o) {
    int count = o->wide ? SCREEN_WIDTH * 2 : SCREEN_WIDTH;
    if (o->mono) {                                                                  // No colour : grey.
        for (int i = 0;i < count;i++) {
            uint32_t c = source[i];
            uint32_t g = (((c >> 16) & 0xFF) * 77 + ((c >> 8) & 0xFF) * 150 + (c & 0xFF) * 29) >> 8;
            source[i] = g * 0x010101;
        }
    }
    if (o->wide) { _OutputWide(source,o);return; }
    uint32_t h1 = 2166136261u ^ (o->rows << 1),h2 = 0x811C9DC5u ^ 0x5A5A; // FNV-1a, and how it is drawn :
    for (int i = 0;i < count;i += 2) {                                              // two halves (even and odd pixels),
        h1 = (h1 ^ source[i]) * 16777619u;                                          // so the multiplies overlap.
        h2 = (h2 ^ source[i+1]) * 16777619u;
    }
    uint32_t hash = h1 ^ (h2 * 0x9E3779B1u);
    if (!o->always && lineHash[o->slot] == hash) return;
    lineHash[o->slot] = hash;
    uint8_t *out = DSPRowBuffer();                                                  // Built here (internal RAM), then copied
    if (o->clearSides) {                                                            // to its rows.
        memset(out,0,OUT_X * DSP_BYTES_PER_PIXEL);
        memset(out + (OUT_X + OUT_WIDTH) * DSP_BYTES_PER_PIXEL,0,(DSP_WIDTH - OUT_X - OUT_WIDTH) * DSP_BYTES_PER_PIXEL);
    }
    uint32_t *p = (uint32_t *)(out + OUT_X * DSP_BYTES_PER_PIXEL);
    uint32_t *s = source;
    for (int i = 0;i < SCREEN_WIDTH;i += 8) {                                       // 2 pixels to 3 : 8 to 12
        PACK4(p,s[0],s[0],s[1],s[2]);
        PACK4(p + 3,s[2],s[3],s[4],s[4]);
        PACK4(p + 6,s[5],s[6],s[6],s[7]);
        s += 8;p += 9;
    }
    int width = o->clearSides ? DSP_STRIDE : OUT_WIDTH * DSP_BYTES_PER_PIXEL;
    int from = o->clearSides ? 0 : OUT_X * DSP_BYTES_PER_PIXEL;
    DSPRowOutput(out,from,width,OUT_Y + o->row,o->rows);
}

#ifdef RUNTIME

// *******************************************************************************************
//
//                              On the PC : done at once
//
// *******************************************************************************************

static uint32_t buffer[SCREEN_WIDTH * 2];

void VIC3OutputInitialise(void) {
}
void VIC3Flush(void) { }
bool VIC3IsOutputting(void) { return false; }

uint32_t *VIC3OutputBuffer(void) {
    return buffer;
}

void VIC3OutputLine(const VIC3OUTPUT *out) {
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
#include "esp_heap_caps.h"

#define OUTPUT_CORE     (1)
#define OUTPUT_PRIORITY (3)                                                         // Below the sound's and USB's : they
                                                                                    // are short, and can't wait.
#define LINES           (16)                                                       // In the ring (a power of 2)

static uint32_t (*buffers)[SCREEN_WIDTH * 2];                                       // LINES of them : 90K
static VIC3OUTPUT outputs[LINES];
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
void VIC3Flush(void) {
    while (GET(tail) != GET(head)) { }
}
bool VIC3IsOutputting(void) { return xTaskGetCurrentTaskHandle() == task; }

/**
 * @brief      Start the task.
 */
void VIC3OutputInitialise(void) {
    if (task != NULL) return;
    const int size = LINES * sizeof(buffers[0]);
    buffers = heap_caps_calloc(1,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (buffers == NULL) { LOG("VIC-III : its lines are in PSRAM");buffers = heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM); }
    xTaskCreatePinnedToCore(_OutputTask,"vic3",4096,NULL,OUTPUT_PRIORITY,&task,OUTPUT_CORE);
}

/**
 * @return     Where to draw the next line : waits for one to be free.
 */
uint32_t *VIC3OutputBuffer(void) {
    while (head - GET(tail) == LINES) { }
    return buffers[head % LINES];
}

/**
 * @brief      Queue the line drawn in the last VIC3OutputBuffer().
 */
void VIC3OutputLine(const VIC3OUTPUT *out) {
    outputs[head % LINES] = *out;
    SET(head,head + 1);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

#endif
