// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Tests the 4510 emulation and its debugger : a small program, in 64K of
//                  plain memory, which fills a 40 x 25 "screen" at $0400, shown as blocks.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Scroll Lock (which is always the debugger's) stops the
//      program (or start the runtime with make run ARGS=-debug). The CPU runs at 3.5MHz,
//      as the C65's.
//

#include "c65pc.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

static uint8_t *memory;                                                             // 64K, from the heap.

#define CPU_READ(a)         (memory[a])
#define CPU_WRITE(a,d)      { memory[a] = (d); }
#define CPU_POINTER(a)      (&memory[a])
#include "cpu_execute.h"

#define CPU_HZ          (3500000)                                                   // The C65's fast speed.
#define SCREEN          (0x0400)                                                    // The "screen", 40 x 25 bytes.
#define CELL            (24)                                                        // Each byte, as a block of pixels.

//
//      The program, at $1FF6 :
//
//      1FF6  A9 80             lda #$80            a MAP, which does nothing here, for the
//      1FF8  A2 31             ldx #$31            debugger to show : lower offset $18000,
//      1FFA  A0 00             ldy #$00            blocks 0 and 1 ; upper offset $30000,
//      1FFC  A3 83             ldz #$83            block 7.
//      1FFE  5C                map
//      1FFF  EA                eom
//      2000  A2 00     start:  ldx #$00
//      2002  8A        loop:   txa
//      2003  18                clc
//      2004  6D 00 30          adc $3000           the frame count, so the pattern moves
//      2007  9D 00 04          sta $0400,X
//      200A  9D 00 05          sta $0500,X
//      200D  9D 00 06          sta $0600,X
//      2010  9D E8 06          sta $06E8,X
//      2013  E8                inx
//      2014  D0 EC             bne loop
//      2016  EE 00 30          inc $3000
//      2019  20 20 20          jsr sub
//      201C  4C 00 20          jmp start
//      2020  E3 10     sub:    inw $10             a 16 bit count of the passes
//      2022  60                rts
//
static const uint8_t program[] = {
    0xA9,0x80,0xA2,0x31,0xA0,0x00,0xA3,0x83,0x5C,0xEA,
    0xA2,0x00,0x8A,0x18,0x6D,0x00,0x30,0x9D,0x00,0x04,0x9D,0x00,0x05,0x9D,0x00,0x06,
    0x9D,0xE8,0x06,0xE8,0xD0,0xEC,0xEE,0x00,0x30,0x20,0x20,0x20,0x4C,0x00,0x20,0xEA,
    0xE3,0x10,0x60
};

/**
 * @brief      Draw the screen bytes that have changed, as coloured blocks.
 */
static void DrawScreen(void) {
    static uint8_t shown[1000];
    static bool first = true;
    int x0 = (DSP_WIDTH - 40 * CELL) / 2,y0 = (DSP_HEIGHT - 25 * CELL) / 2;
    for (int i = 0;i < 1000;i++) {
        uint8_t c = memory[SCREEN + i];
        if (first || c != shown[i]) {
            shown[i] = c;
            uint32_t rgb = ((c & 0xE0) << 16) | ((c & 0x1C) << 11) | ((c & 0x03) << 6);   // RRRGGGBB
            DSPFillRect(x0 + (i % 40) * CELL,y0 + (i / 40) * CELL,CELL,CELL,rgb);
        }
    }
    first = false;
    DSPFlush(y0,25 * CELL);
}

/**
 * @brief      Run the program at 3.5MHz, drawing the screen 50 times a second, and log the
 *             speed the CPU could run at (the cycles run for the time spent running them).
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();                                                                // Keyboard (for the debugger), USB.
    SNDInitialise();
    #ifndef RUNTIME
    memory = heap_caps_calloc(0x10000,1,MALLOC_CAP_INTERNAL);                       // Internal RAM : PSRAM is slower.
    #else
    memory = calloc(0x10000,1);
    #endif
    memcpy(memory + 0x1FF6,program,sizeof(program));
    memory[0xFFFC] = 0xF6;memory[0xFFFD] = 0x1F;                                    // Reset vector.
    CPUReset();
    uint64_t t0 = COMClockMicroseconds();                                           // Benchmark : the core on its own,
    for (int i = 0;i < 10000;i++) CPUExecuteInstructions(1000);
    uint64_t t1 = COMClockMicroseconds();
    for (int i = 0;i < 10000;i++) CPUExecute(1000);                                 // and through the debugger.
    uint64_t t2 = COMClockMicroseconds();
    LOG("Benchmark : core %u MHz, with the debugger %u MHz",(unsigned)(10000000 / (t1 - t0)),(unsigned)(10000000 / (t2 - t1)));
    CPUReset();
    LOG("4510 running at $%04X",cpu4510.pc);

    uint32_t start = COMClock(),nextFrame = start,nextReport = start + 1000;
    uint64_t cyclesDone = 0,busyUs = 0,lastCycles = 0;
    while (COMAppRunning()) {
        uint32_t now = COMClock();
        uint64_t target = (uint64_t)(now - start) * (CPU_HZ / 1000);                // Where the CPU should be by now.
        if (target > cyclesDone + CPU_HZ / 10) cyclesDone = target - CPU_HZ / 10;    // (Not more than 1/10s behind.)
        if (cyclesDone < target) {
            uint64_t t0 = COMClockMicroseconds();
            while (cyclesDone < target) cyclesDone += CPUExecute(1000);             // Slices of 1000 cycles, for the debugger.
            busyUs += COMClockMicroseconds() - t0;
        }
        if (now >= nextFrame) {
            nextFrame = now + 20;
            cpu4510.frameStart = cpu4510.totalCycles;                               // (The debugger shows the cycles since.)
            if (!DBGIsShowing()) DrawScreen();
        }
        if (now >= nextReport) {
            nextReport += 1000;
            uint64_t run = cpu4510.totalCycles - lastCycles;lastCycles = cpu4510.totalCycles;
            if (busyUs > 0) LOG("%u cycles a second, %u MHz possible, $10 = %u",(unsigned)run,
                                (unsigned)(run / busyUs),memory[0x10] | (memory[0x11] << 8));
            busyUs = 0;
        }
        COMUpdate();
    }
    return 0;
}
