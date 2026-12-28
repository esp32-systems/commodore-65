// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Commodore 65.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      In the runtime, these options can be given (help.txt has them too) :
//
//          -c65 -c64           Start in this mode (otherwise the menu's)
//          -4510               C64 mode as a real C65's : its 4510 and VIC-III, not a C64
//          -turbo              The CPU as fast as it will go
//          -slowdrive          C64 mode's 1541 LOADs as slowly as a real one
//          -fastdrive          C64 mode's drive 8 isn't a 1541, so is faster
//          -8580               The newer SIDs
//          -8 -9 -10 -11 <what>  What is in that drive : a D64, D71 or D81, or a directory, on the storage
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the 128K of RAM when it closes
//          -debug              Start stopped, in the debugger (Scroll Lock)
//          -load <file>        A program (from the PC, not the storage) : loaded and run
//          -type <text>        Type this once BASIC is ready. \n is RETURN
//

#include "c65.h"
#include "c65_module.h"
#include "vic_module.h"
#include "vic3_module.h"
#include "cpu_module.h"
#include "control_module.h"
#include "drives_module.h"
#include "input.h"
#include "sid_module.h"
#include "menu.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define FLAT_OUT_US     (14000)
#define START_FRAMES    (20)                                                        // Before what is on the screen can be believed
#define READY_FRAMES    (180)                                                       // BASIC is, by then, if it doesn't say so

enum { ROM_SYSTEM,ROM_1541 };
static ROMFILE roms[] = { { "911210.bin",C65_ROM_SIZE },{ "dos1541-325302-01+901229-05.bin",0x4000 },{ NULL } };

static int speed = -1;
static const char *disks[DRV_UNITS];
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL,*typeText = NULL,*loadFile = NULL;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-c65") == 0) SETSetStart(START_C65);
        if (strcmp(option,"-c64") == 0) SETSetStart(START_C64);
        if (strcmp(option,"-4510") == 0) C65SetOnly4510(true);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-slowdrive") == 0) C65Set1541Loading(C65_LOAD_REAL);
        if (strcmp(option,"-fastdrive") == 0) C65SetReal1541(false);
        if (strcmp(option,"-8580") == 0) SETSet8580(1);
        if (strcmp(option,"-turbo") == 0) C65SetTurbo(true);
        if (value == NULL) continue;
        if (option[0] == '-' && atoi(option + 1) >= 8 && atoi(option + 1) < 8 + DRV_UNITS) disks[atoi(option + 1) - 8] = value;
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-load") == 0) loadFile = value;
    }
}

static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    C65DrawNextFrame();C65RunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    fwrite(c65Memory,1,C65_RAM_SIZE,f);
    return fclose(f) == 0;
}

#ifdef CPU_DEBUGGER
static uint8_t _ReadPage(int page,uint16_t a) { return c65Memory[page * 0x10000 + a]; } // 0 and 1 RAM, 2 and 3 the ROM

/**
 * @brief      The machine's own part of the debugger's screen. The cycles are the CPU's in C65 mode, and 1MHz ones in C64 mode.
 */
static void _Information(int item,const char **name,char *value) {
    static const char *names[] = { "CPU","LIN","CYC","D11","D16","P1","MHZ","ML","MH" };
    const bool isC64 = C64IsOn();
    *name = names[item];
    #define REG(r)  (isC64 ? vic.reg[r] : VIC3Register(r))
    switch (item) {
        case 0:     strcpy(value,isC64 ? "6510" : "4510");break;
        case 1:     sprintf(value,"%d",isC64 ? vic.raster : VIC3Read(0x12) | ((VIC3Read(0x11) & 0x80) << 1));break;
        case 2:     sprintf(value,"%d",C65FrameCycle());break;
        case 3:     sprintf(value,"%02X",REG(0x11));break;
        case 4:     sprintf(value,"%02X",REG(0x16));break;
        case 5:     sprintf(value,"%02X",c65Memory[1]);break;
        case 6:     strcpy(value,(isC64 || cpu4510.slow) ? "1" : "3.5");break;
        case 7: case 8: {                                                           // MAP for each half : which 8Ks (a digit), and the offset
            const uint8_t *m = &cpu4510.map[(item - 7) * 2];
            if (isC64) strcpy(value,"-"); else sprintf(value,"%02X%02X",m[1],m[0]);
            break;
        }
    }
}
static void _DebuggerReset(void) { INPStart(SETGetStart()); }
#endif

static void _Type(void) {
    char *text = strdup(typeText),*to = text;
    for (const char *p = typeText;*p != '\0';p++) if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    *to = '\0';
    KEYType(text);
    free(text);typeText = NULL;
}

/**
 * @brief      Load a program where it says, and run it if it is a BASIC one.
 */
static void _Load(void) {
    FILE *f = fopen(loadFile,"rb");
    static uint8_t data[0x10002];
    const int size = (f == NULL) ? 0 : (int)fread(data,1,sizeof(data),f);
    if (f != NULL) fclose(f);
    loadFile = NULL;
    if (size < 3) { LOG("It can't be loaded");return; }
    const int address = data[0] | (data[1] << 8),end = address + size - 2;
    for (int i = 0;i < size - 2;i++) C65WritePhysicalMemory(address + i,data[i + 2]);
    const int pointer = C64IsOn() ? 0x2D : 0x82;                                    // Where the program ends
    C65WritePhysicalMemory(pointer,end & 0xFF);C65WritePhysicalMemory(pointer + 1,end >> 8);
    if (address == (C64IsOn() ? 0x0801 : 0x2001)) KEYType("run\n");
}

int MAINPROGRAM(void) {
    STGInitialise();SETReadDisplay();                                               // (It says what the display is.)
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!C65Initialise()) { LOG("Not enough memory");return 1; }
    CTLSetWaiting(true);
    if (!ROMLoad("commodore-65",roms,CTLUpdate)) return 1;
    C65SetROMs(roms[ROM_SYSTEM].data,roms[ROM_1541].data);
    ROMFree(&roms[ROM_SYSTEM]);
    CTLSetWaiting(false);
    if (SIDInitialise(SNDGetSampleFrequency())) SNDSetSource(SIDFill);
    INPInitialise();
    DRVReset();
    SETSetVolume(SETGetVolume());
    SETLoad();
    #ifdef CPU_DEBUGGER
    DBGSetMachine(C65Peek,_Information,_DebuggerReset);
    DBGSetPages(_ReadPage,4,0);
    DBGSetIdle(CTLUpdate);                                                          // Commands work in it too.
    #endif
    _Options();
    for (int i = 0;i < DRV_UNITS;i++) if (disks[i] != NULL) DRVInsert(i,disks[i]);
    INPStart(SETGetStart());
    if (speed >= 0) C65SetSpeed(speed);
    #ifndef RUNTIME
    LOG("Internal memory : %d free, %d of it for DMA",(int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
        (int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    #endif
    LOG("Commodore 65 started");
    C65STATISTICS *s = C65GetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        static bool isReady = false;
        CTLUpdate();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (C65Update()) {
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (loadFile != NULL || typeText != NULL) isReady = isReady || (s->frames % 8 == 0 && s->frames > START_FRAMES && C65IsReady()) || s->frames >= READY_FRAMES;
            if (loadFile != NULL && isReady) _Load();
            if (typeText != NULL && isReady) _Type();
            if (s->frames % 500 == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of 500 drawn, %dus out of step",(int)((s->busy - last.busy) / (500 * 200)),(int)(s->drawn - last.drawn),s->outOfStep);
                last = *s;
            }
            if (enough || C65GetSpeed() != 0 || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
