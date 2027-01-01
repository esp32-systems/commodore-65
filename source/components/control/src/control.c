// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the C65 from the PC, over the serial link.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the C65's frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK C65CONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames left to run> <frame count>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      ZERO <file> <offset> <n>    Write zeros, as WRITE
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      REGS                        OK <4 or 6> then A X Y Z B SP PC P, of the 4510 or C64 mode's 6510 (Z and B are 0)
//      SETREG <reg> <value>        One of those
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the CPU sees them now, but not the chips
//      POKE <address> <data>
//      IO <address> [<data>]       OK <data> : a chip's register, read (which can change it), or written
//      BANK <bank> <offset> <n>    OK <data> : 0 and 1 RAM, 2 and 3 the ROM
//      BPOKE <bank> <offset> <data>   Change it
//      NMI                         Press RESTORE
//      RESET <mode>                0 C65, 1 C64
//      SCREEN                      OK <columns> <rows> <data> : the text screen, as screen codes
//      TURBO [n]                   OK <n> : 0 or 1
//      TYPE <text>                 Type it, as the C65 has its keys
//      DISK <unit> [<name>]        OK <name> : what is in a drive (8 to B) : an image, a directory, or - for no disk
//      1541                        OK <n> : its half track, 100 motor, 200 asleep, 400 there is one, and its PC
//      PAUSE, RESUME               Stop and start the C65
//      RUN <frames>                Run that many frames, then pause
//      SPEED [n]                   OK <n> : times real speed, 0 flat out
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      NETWORK [<in>]              OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
//                                  4 ready. <in> 0 pretends that the cable is out, 1 in
//      REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
//                                  (a pad), U (unplugged) or M (mouse). id is its VID and PID
//      STATS                       OK <us> <cycles> <us busy> <frames> <drawn> <free memory>
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "control_module.h"
#include "hid_module.h"
#include "hid_module_local.h"
#include "c65_module.h"
#include "c65_c64.h"
#include "cpu_module.h"
#include "drives_module.h"
#include "drive1541_module.h"
#include "network_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_REPORT      (512)                                                       // and a USB report
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char *command = NULL;                                                        // The line coming in
static int commandLength = 0;
static char *reply;                                                                 // The line going out
static uint8_t *data;                                                               // (These are malloced : in PSRAM on the board.)
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static bool waiting = false;                                                        // For the ROMs : there is no machine
#include "control_shared.h"

// *******************************************************************************************
//
//                                      C65 commands
//
// *******************************************************************************************

static void _Registers(void) {
    const bool isC64 = C64IsOn();
    _Reply(isC64 ? "OK 6" : "OK 4");
    _AddText(" %02X",isC64 ? cpu6510.a : cpu4510.a);_AddText(" %02X",isC64 ? cpu6510.x : cpu4510.x);_AddText(" %02X",isC64 ? cpu6510.y : cpu4510.y);
    _AddText(" %02X",isC64 ? 0 : cpu4510.z);_AddText(" %02X",isC64 ? 0 : cpu4510.b);
    _AddText(" %04X",isC64 ? 0x100 + cpu6510.s : (cpu4510.sph << 8) | cpu4510.s);
    _AddText(" %04X",isC64 ? cpu6510.pc : cpu4510.pc);_AddText(" %02X",isC64 ? cpu6510.p : cpu4510.p);
}

static void _SetRegister(void) {
    const bool isC64 = C64IsOn();
    const struct { const char *name;uint8_t *value; } bytes[] = {
        { "A",isC64 ? &cpu6510.a : &cpu4510.a },{ "X",isC64 ? &cpu6510.x : &cpu4510.x },{ "Y",isC64 ? &cpu6510.y : &cpu4510.y },
        { "P",isC64 ? &cpu6510.p : &cpu4510.p },{ "Z",isC64 ? NULL : &cpu4510.z },{ "B",isC64 ? NULL : &cpu4510.b }
    };
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    bool found = false;
    for (int i = 0;i < 6;i++) if (bytes[i].value != NULL && strcmp(r,bytes[i].name) == 0) { *bytes[i].value = value;found = true; }
    if (strcmp(r,"SP") == 0) { if (isC64) cpu6510.s = value; else { cpu4510.s = value;cpu4510.sph = value >> 8; } found = true; }
    if (strcmp(r,"PC") == 0) { if (isC64) { cpu6510.pc = value;cpu6510.jammed = false; } else cpu4510.pc = value;found = true; }
    if (found) _Reply("OK"); else _Error("register",0);
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = C65Peek(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) C65Poke(address + i,data[i]);
    _Reply("OK");
}

static void _IO(void) {
    uint32_t address,value;
    if (!_Number(1,&address)) { _Error("arguments",0);return; }
    if (argumentCount > 2) {
        if (!_Number(2,&value)) { _Error("arguments",0);return; }
        C65PokeIO(address,value);_Reply("OK");
    } else { _Reply("OK");_AddText(" %02X",C65PeekIO(address)); }
}

#define BANKS           (4)                                                         // 0 and 1 RAM, 2 and 3 the ROM
static uint8_t *_RAMBank(int bank) { return c65Memory + bank * 0x10000; }

static void _Bank(void) {
    uint32_t bank,offset,count;
    if (!_Number(1,&bank) || !_Number(2,&offset) || !_Number(3,&count) || bank >= BANKS ||
        count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = _RAMBank(bank)[(offset + i) & 0xFFFF];
    _Reply("OK ");
    _AddHex(data,count);
}

static void _BankPoke(void) {
    uint32_t bank,offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Number(1,&bank) || !_Number(2,&offset) || count < 0 || bank >= BANKS) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) _RAMBank(bank)[(offset + i) & 0xFFFF] = data[i];
    _Reply("OK");
}

static void _Screen(void) {
    uint8_t *chars;
    int columns,rows;
    if (!C65GetTextScreen(&chars,&columns,&rows)) { _Error("it isn't text",0);return; }
    _Reply("OK");_AddText(" %X",columns);_AddText(" %X ",rows);
    _AddHex(chars,columns * rows);
}

static void _Turbo(void) {
    uint32_t n;
    if (_Number(1,&n)) C65SetTurbo(n != 0);
    _Reply("OK");_AddText(" %X",C65GetTurbo());
}

/**
 * @brief      MOUSE dx dy buttons : as if it had moved. dx and dy are 16 bits, signed.
 */
static void _Mouse(void) {
    uint32_t x = 0,y = 0,b = 0;
    if (!_Number(1,&x) || !_Number(2,&y)) { _Error("arguments",0);return; }
    _Number(3,&b);
    uint8_t report[9] = { x,x >> 8,y,y >> 8,0,0,b & 1,(b >> 1) & 1,(b >> 2) & 1 };
    USBREPORT r = { .type = 'M',.data = report,.length = sizeof(report) };
    HIDProcessMouseReport(&r);
    _Reply("OK");
}

/**
 * @brief      JOYSTICK port bits : hold a joystick, 1 or 2. 1 up, 2 down, 4 left, 8 right, 10 fire ; 0 lets go.
 */
static void _Joystick(void) {
    uint32_t port,bits;
    if (!_Number(1,&port) || !_Number(2,&bits) || port < 1 || port > 2 || bits > 0x1F) { _Error("arguments",0);return; }
    KEYHoldJoystick(port - 1,bits);
    _Reply("OK");
}

static void _Type(void) {
    int count = _Bytes(1,data,MAX_DATA - 1);
    if (count < 0) { _Error("arguments",0);return; }
    data[count] = '\0';
    KEYType((char *)data);
    _Reply("OK");
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > C65_MAX_SPEED) { _Error("arguments",0);return; }
        C65SetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",C65GetSpeed());
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    C65RunFrames(frames);
    C65DrawNextFrame();                                                            // (So a picture is of now.)
    _Reply("OK");
}

static void _Reset(void) {
    uint32_t mode = 0;
    _Number(1,&mode);
    C65Reset(mode == 1 ? START_C64 : START_C65);
    _Reply("OK");
}

static void _Disk(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t unit;
    if (!_Number(1,&unit) || unit < 8 || unit >= 8 + DRV_UNITS) { _Error("unit",0);return; }
    if (argumentCount > 2 && (!_Name(2,name) || !DRVInsert(unit - 8,name))) { _Error("open",0);return; }
    if (argumentCount > 2 && unit == 8) C65DiskChanged();
    _Reply("OK ");
    _AddHex((const uint8_t *)DRVWhere(unit - 8),strlen(DRVWhere(unit - 8)));
}

static void _Statistics(void) {
    const C65STATISTICS *s = C65GetStatistics();
    snprintf(reply,LINE_SIZE,"OK %llX %llX %llX %X %X %X",(unsigned long long)COMClockMicroseconds(),
             (unsigned long long)s->cycles,(unsigned long long)s->busy,(unsigned)s->frames,(unsigned)s->drawn,
             (unsigned)COMGetFreeSystemMemory());
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK C65CONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");         // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it is waiting for its ROMs",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",C65IsPaused());_AddText(" %X",C65FramesLeft());_AddText(" %X",C65GetStatistics()->frames); }
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"BANK") == 0) _Bank();
    else if (strcmp(word,"BPOKE") == 0) _BankPoke();
    else if (strcmp(word,"IO") == 0) _IO();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"TURBO") == 0) _Turbo();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"MOUSE") == 0) _Mouse();
    else if (strcmp(word,"JOYSTICK") == 0) _Joystick();
    else if (strcmp(word,"NMI") == 0) { C65PressNMI();_Reply("OK"); }
    else if (strcmp(word,"RESET") == 0) _Reset();
    else if (strcmp(word,"DISK") == 0) _Disk();
    else if (strcmp(word,"1541") == 0) { _Reply("OK");_AddText(" %X",D41Position()); }
    else if (strcmp(word,"PAUSE") == 0) { C65Pause(true);C65DrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { C65Pause(false);_Reply("OK"); }
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (_SharedCommand(word)) { }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    if (command == NULL) {
        char *lines = malloc(LINE_SIZE * 2 + MAX_DATA);
        if (lines == NULL) return;
        command = lines;reply = lines + LINE_SIZE;data = (uint8_t *)(lines + LINE_SIZE * 2);
    }
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
