// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Commodore 65.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the C65 in real time, a frame every 50th of a second. default.d81, in the top
//      directory of the SD card (the runtime's storage directory), is put in unit 8 ; units
//      9-11 use the top directory. The
//      Windows key (or CTRL SHIFT ALT) turns the debugger on (make run ARGS=-debug starts
//      it stopped). Print Screen is the disk menu. It can be controlled from the PC with
//      scripts/control.py (in the runtime, make run ARGS=-control).
//
//      In the runtime, these options can be given too (as make run ARGS="...") :
//
//          -rom <file>         The ROM (a file on the PC, 128K) instead of the one built in
//          -disk <image>       Unit 8's disk (default.d81) : -disk1 to -disk3 for units
//                              9-11. A D64, D71 or D81 image, or a directory (ending /)
//          -load <file.prg>    Put a program (a file on the PC) in memory, as DLOAD would
//          -type <text>        Type it : \n and {return} are RETURN, {stop} {home} {clr}
//                              {del} {inst} {up} {down} {left} {right} {f1}-{f8} {esc}
//                              {tab} {help} are keys
//          -run                Type RUN
//          -fast               Run flat out
//          -go64               Go to C64 mode (GO64, then Y), before loading and typing
//
//      A 128K file c65.rom in the top directory of the SD card (the runtime's storage) is the
//      ROM, if it is there and there is no -rom. Otherwise it is documents/reference/c65-system.rom,
//      built in.
//
//      Loading and typing are done when the C65 first says READY (with -go64, when the C64
//      does). Until then it runs flat out, so it starts quickly.
//

#include "c65pc.h"
#include "cpu_module.h"
#include "vic3_module.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

extern const uint8_t c65Rom[];                                                      // c65_rom.c, made from the ROM.
extern const uint32_t c65Rom_size;

#define FRAME_US        (20000)                                                     // 50 frames a second
#define STARTUP_DISK    "default.d81"                                               // In drive 0 at the start
#define STORAGE_ROM     "c65.rom"                                                   // A ROM on the SD card, used if there

static const char *disks[C65_UNITS] = { STARTUP_DISK };                                // The command line's options
static const char *loadFile = NULL,*typeText = NULL,*romFile = NULL;
static bool runProgram = false,fastOption = false,go64 = false;
static int go64Stage = 0;                                                           // -go64 : 1 typed, 2 READY gone
static bool started = false;                                                        // Loaded and typed
static bool booted = false;                                                         // BASIC has said READY.

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-fast") == 0) fastOption = true;
        if (strcmp(option,"-run") == 0) runProgram = true;
        if (strcmp(option,"-go64") == 0) go64 = true;
        if (value == NULL) continue;
        if (strcmp(option,"-disk") == 0) disks[0] = value;
        for (int d = 1;d < C65_UNITS;d++) {
            if (strncmp(option,"-disk",5) == 0 && option[5] == '0' + d && option[6] == '\0') disks[d] = value;
        }
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-rom") == 0) romFile = value;
    }
    started = (loadFile == NULL && typeText == NULL && !runProgram);                // Nothing to do.
}

/**
 * @brief      Read a ROM : -rom's file on the PC, or c65.rom on the storage.
 *
 * @return     The ROM (128K, to be freed), or NULL to use the one built in.
 */
static uint8_t *_ReadRom(void) {
    uint8_t *rom = malloc(C65_ROM_SIZE);
    if (rom == NULL) return NULL;
    bool ok = false;
    if (romFile != NULL) {                                                          // -rom : a file on the PC
        FILE *f = fopen(romFile,"rb");
        if (f != NULL) {
            ok = fread(rom,1,C65_ROM_SIZE,f) == C65_ROM_SIZE && fgetc(f) == EOF;
            fclose(f);
        }
        if (!ok) LOG("%s is not a 128K ROM",romFile);
    } else if (STGIsAvailable()) {                                                  // c65.rom on the storage
        int32_t h = FSOpen(STORAGE_ROM);
        if (h >= 0) {
            uint8_t extra;
            ok = FSRead(h,rom,C65_ROM_SIZE) == C65_ROM_SIZE && FSRead(h,&extra,1) <= 0;
            FSClose(h);
            if (!ok) LOG("%s is not a 128K ROM",STORAGE_ROM);
        }
    }
    if (!ok) { free(rom);return NULL; }
    LOG("ROM : %s",romFile != NULL ? romFile : STORAGE_ROM);
    return rom;
}

/**
 * @brief      Load a PRG file from the PC into memory, where it says, as DLOAD would.
 */
static void _Load(const char *name) {
    FILE *f = fopen(name,"rb");
    if (f == NULL) { LOG("Can't open %s",name);return; }
    int low = fgetc(f),high = fgetc(f),c;
    uint32_t address = low | (high << 8),start = address;
    while ((c = fgetc(f)) != EOF) C65WritePhysicalMemory(address++,c);
    fclose(f);
    if (start == 0x2001) {                                                          // BASIC : where it ends.
        C65WritePhysicalMemory(0x82,address & 0xFF);C65WritePhysicalMemory(0x83,address >> 8);
    }
    if (start == 0x0801) {                                                          // C64 BASIC : the same.
        C65WritePhysicalMemory(0x2D,address & 0xFF);C65WritePhysicalMemory(0x2E,address >> 8);
    }
    LOG("Loaded %s, $%04X-$%04X",name,(unsigned)start,(unsigned)address - 1);
}

/**
 * @brief      Add text to type, with its {key}s and \n, to a buffer.
 */
static void _AddTyping(char *buffer,int size,const char *text) {
    static const char *names[] = { "return","stop","home","clr","del","inst","down","up","right","left",
                                   "f1","f2","f3","f4","f5","f6","f7","f8","esc","tab","help",NULL };
    static const uint8_t codes[] = { 0x0D,0x03,0x13,0x93,0x14,0x94,0x11,0x91,0x1D,0x9D,
                                     0x85,0x89,0x86,0x8A,0x87,0x8B,0x88,0x8C,0x1B,0x09,0x1F };
    int n = strlen(buffer);
    while (*text != '\0' && n < size - 1) {
        uint8_t c = *text++;
        if (c == '\\' && *text == 'n') { c = 0x0D;text++; }
        if (c == '{') {
            const char *end = strchr(text,'}');
            for (int i = 0;end != NULL && names[i] != NULL;i++) {
                if (strncasecmp(text,names[i],end - text) == 0 && (int)strlen(names[i]) == end - text) {
                    c = codes[i];text = end + 1;break;
                }
            }
        }
        buffer[n++] = c;
    }
    buffer[n] = '\0';
}

/**
 * @brief      Load and type, once BASIC is ready.
 */
static void _Start(void) {
    static char typing[256];
    if (loadFile != NULL) _Load(loadFile);
    typing[0] = '\0';
    if (typeText != NULL) _AddTyping(typing,sizeof(typing),typeText);
    if (runProgram) _AddTyping(typing,sizeof(typing),"run\n");
    if (typing[0] != '\0') C65TypeText(typing);
    started = true;
}

/**
 * @brief      -go64 : when the C65 is ready, type GO64 and Y ; when READY has gone and come
 *             back (the C64's), it has started.
 */
static void _Go64(void) {
    bool ready = C65IsReady();
    if (go64Stage == 0 && ready) { C65TypeText("go64\ry\r");go64Stage = 1; }
    if (go64Stage == 1 && !ready && !C65IsTyping()) go64Stage = 2;
    if (go64Stage == 2 && ready) go64 = false;                                      // (The C64's READY : carry on.)
}

/**
 * @brief      Run the C65.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    _Options();
    uint8_t *rom = _ReadRom();                                                      // Another ROM, or NULL
    bool ok = (rom != NULL) ? C65Initialise(rom) : (c65Rom_size == C65_ROM_SIZE && C65Initialise(c65Rom));
    free(rom);                                                                      // (It is copied.)
    if (!ok) {
        LOG("Cannot start the C65");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    C65SetFast(true);                                                               // Flat out until BASIC has started.
    for (int d = 0;d < C65_UNITS;d++) {
        if (STGIsAvailable() && disks[d] != NULL) C65InsertDisk(d,disks[d]);        // (Logged if it isn't there.)
    }
    LOG("C65 running at $%04X",cpu4510.pc);
    uint64_t next = COMClockMicroseconds(),busy = 0;
    uint32_t frames = 0;
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        bool menu = C65DiskMenuUpdate();                                            // The disk menu (Print Screen)
        uint64_t now = COMClockMicroseconds();
        if (C65IsRunningFast()) next = now;                                         // Flat out : no waiting.
        if (now >= next && !CTLIsPaused() && !menu) {
            if (now - next > 10 * FRAME_US) next = now;                             // Too far behind : catch up.
            next += FRAME_US;
            C65RunFrame();
            if (!booted && go64) _Go64();                                           // -go64 : to C64 mode first.
            if (!booted && !go64 && C65IsReady()) {                                 // Started : the C65's speed (or -fast),
                booted = true;                                                      // then the command line's load and typing.
                C65SetFast(fastOption);
                if (!started) _Start();
            }
            busy += COMClockMicroseconds() - now;
            if (++frames == 250) {                                                  // Every 5 seconds, how busy.
                uint64_t all = 250 * FRAME_US;
                LOG("%u%% of the time running the C65 (CPU %u%%, VIC-III %u%% of which output %u%%, CIAs %u%%), %uK of on chip memory free",
                    (unsigned)(busy * 100 / all),(unsigned)(c65TimeCPU * 100 / all),(unsigned)(c65TimeVIC * 100 / all),(unsigned)(vicTimeOutput * 100 / all),
                    (unsigned)(c65TimeOther * 100 / all),(unsigned)(COMGetFreeSystemMemory() / 1024));
                frames = 0;busy = 0;c65TimeCPU = c65TimeVIC = c65TimeOther = vicTimeOutput = 0;
            }
        }
        COMUpdate();
    }
    return 0;
}
