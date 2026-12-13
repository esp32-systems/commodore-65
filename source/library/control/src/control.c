// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the C65 from the PC, over the serial link.
//      Date :      11th December 2026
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
//      STATUS                      OK <paused> <typing> (each 0 or 1)
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      MOUNT <drive> <file>        Drive 0-3 (unit 8-11) : a D64/D71/D81 image, or a directory
//      UNMOUNT <drive>             The drive uses the top directory
//      DISK <drive>                OK <file> : the image, or the directory (ending /)
//      TYPE <text>                 Type it (up to 255 characters; wait until STATUS says done)
//      SCREEN                      OK <columns> <rows> <screen codes>, or ERR if not text
//      REGS                        OK <a> <x> <y> <z> <b> <sp> <pc> <p>
//      SETREG <reg> <value>        A X Y Z B SP PC P
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the CPU sees them now
//      POKE <address> <data>       (I/O too)
//      MEMREAD <address> <n>       The same, at 20 bit physical addresses (RAM and ROM; only
//      MEMWRITE <address> <data>   RAM can be written)
//      RESET                       Reset the C65 (disks stay in)
//      PAUSE, RESUME               Stop and start the C65
//      SHOT <file>                 The display, as a PPM file (1280 x 720) on the storage
//

#include <string.h>
#include <ctype.h>
#include "control_module.h"
#include "c65_module.h"
#include "cpu_module.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (MAX_DATA * 2 + 512)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char command[LINE_SIZE];                                                     // The line coming in
static int commandLength = 0;
static char reply[LINE_SIZE];                                                       // The line going out
static uint8_t data[MAX_DATA];
static bool connected = false,paused = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static int _Digit(char c) {
    c = toupper(c);
    return (c >= '0' && c <= '9') ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
}

//
//      An argument as a number.
//
static bool _Number(int n,uint32_t *value) {
    if (n >= argumentCount || *arguments[n] == '\0') return false;
    *value = 0;
    for (char *p = arguments[n];*p != '\0';p++) {
        int d = _Digit(*p);
        if (d < 0) return false;
        *value = (*value << 4) | d;
    }
    return true;
}

//
//      An argument as bytes (two digits each), into a buffer : returns the count, -1 if bad.
//
static int _Bytes(int n,uint8_t *buffer,int size) {
    if (n >= argumentCount) return -1;
    char *p = arguments[n];
    int count = 0;
    while (p[0] != '\0') {
        int h = _Digit(p[0]),l = (p[1] != '\0') ? _Digit(p[1]) : -1;
        if (h < 0 || l < 0 || count >= size) return -1;
        buffer[count++] = (h << 4) | l;
        p += 2;
    }
    return count;
}

//
//      An argument as a name (bytes, ended with a zero).
//
static bool _Name(int n,char *name) {
    int count = _Bytes(n,(uint8_t *)name,FS_MAXFILENAMESIZE);
    if (count < 0) return false;
    name[count] = '\0';
    return true;
}

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static void _Reply(const char *text) {
    strcpy(reply,text);
}

static void _AddHex(const uint8_t *bytes,int count) {
    static const char hex[] = "0123456789ABCDEF";
    char *p = reply + strlen(reply);
    for (int i = 0;i < count && p - reply < LINE_SIZE - 4;i++) {
        *p++ = hex[bytes[i] >> 4];*p++ = hex[bytes[i] & 15];
    }
    *p = '\0';
}

static void _AddText(const char *format,uint32_t value) {
    int n = strlen(reply);
    snprintf(reply + n,LINE_SIZE - n,format,(unsigned)value);
}

static void _Error(const char *message,int32_t code) {
    snprintf(reply,LINE_SIZE,"ERR %s (%d)",message,(int)code);
}

// *******************************************************************************************
//
//                                      File commands
//
// *******************************************************************************************

static void _Dir(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t h = FSOpenDirectory(name[0] == '\0' ? "/" : name);
    if (h < 0) { _Error("directory",h);return; }
    _Reply("OK ");
    FSOBJECTINFO info;
    bool first = true;
    int32_t e;
    while ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME) {
        if (e != 0) continue;                                                       // (Too long a name.)
        if (strlen(reply) + strlen(info.name) * 2 + 16 >= LINE_SIZE) break;
        if (!first) strcat(reply,",");
        first = false;
        _AddText(info.isDirectory ? "D:%X:" : "F:%X:",info.size);
        _AddHex((uint8_t *)info.name,strlen(info.name));
    }
    FSCloseDirectory(h);
}

static void _Read(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset,count;
    if (!_Name(1,name) || !_Number(2,&offset) || !_Number(3,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t got = FSSeek(h,offset);
    if (got >= 0) got = FSRead(h,data,count);
    FSClose(h);
    if (got < 0 && got != FSERR_EOF) { _Error("read",got);return; }
    _Reply("OK ");
    _AddHex(data,got < 0 ? 0 : got);
}

static void _Write(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Name(1,name) || !_Number(2,&offset) || count < 0) { _Error("arguments",0);return; }
    int32_t h = FSOpen(name);
    if (h < 0) { _Error("open",h);return; }
    int32_t done = FSSeek(h,offset);
    if (done >= 0) done = FSWrite(h,data,count);
    int32_t closed = FSClose(h);
    if (done != count) { _Error("write",done);return; }
    if (closed < 0) { _Error("close",closed);return; }
    _Reply("OK");
}

static void _NameCommand(int32_t (*action)(char *),const char *what) {
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,name)) { _Error("name",0);return; }
    int32_t e = action(name);
    if (e < 0) _Error(what,e); else _Reply("OK");
}

static int32_t _DeleteAny(char *name) {                                             // A file, or an empty directory
    int32_t h = FSOpenDirectory(name);
    if (h >= 0) {                                                                   // It is a directory.
        FSCloseDirectory(h);
        return FSDeleteDirectory(name);
    }
    return FSDelete(name);
}

static void _Rename(void) {
    char from[FS_MAXFILENAMESIZE+1],to[FS_MAXFILENAMESIZE+1];
    if (!_Name(1,from) || !_Name(2,to)) { _Error("names",0);return; }
    int32_t e = FSRename(from,to);
    if (e < 0) _Error("rename",e); else _Reply("OK");
}

// *******************************************************************************************
//
//                                      C65 commands
//
// *******************************************************************************************

static void _Mount(bool in) {
    uint32_t drive;
    char name[FS_MAXFILENAMESIZE+1];
    if (!_Number(1,&drive) || drive >= C65_UNITS || (in && !_Name(2,name))) { _Error("arguments",0);return; }
    if (!C65InsertDisk(drive,in ? name : NULL)) { _Error("not a disk image or directory",0);return; }
    _Reply("OK");
}

//
//      The display, as a PPM file : P6, then the pixels red, green, blue (the frame buffer is
//      blue, green, red).
//
static void _Shot(void) {
    char name[FS_MAXFILENAMESIZE+1];
    static uint8_t row[DSP_STRIDE];
    if (!_Name(1,name)) { _Error("arguments",0);return; }
    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) { _Error("no display",0);return; }
    int32_t e = FSCreate(name);
    int32_t h = (e < 0) ? e : FSOpen(name);
    if (h < 0) { _Error("create",h);return; }
    char header[32];
    snprintf(header,sizeof(header),"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    e = FSWrite(h,header,strlen(header));
    for (int y = 0;y < DSP_HEIGHT && e >= 0;y++) {
        const uint8_t *p = fb + y * DSP_STRIDE;
        for (int x = 0;x < DSP_WIDTH * 3;x += 3) { row[x] = p[x+2];row[x+1] = p[x+1];row[x+2] = p[x]; }
        e = FSWrite(h,row,DSP_STRIDE);
    }
    FSClose(h);
    if (e < 0) _Error("write",e); else _Reply("OK");
}

static void _Disk(void) {
    uint32_t drive;
    if (!_Number(1,&drive) || drive >= C65_UNITS) { _Error("drive",0);return; }
    const char *name = C65GetDisk(drive);
    _Reply("OK");
    strcat(reply," ");_AddHex((const uint8_t *)name,strlen(name));
}

static void _Type(void) {
    char text[256];
    int count = _Bytes(1,(uint8_t *)text,255);
    if (count < 0) { _Error("text",0);return; }
    text[count] = '\0';
    C65TypeText(text);
    _Reply("OK");
}

static void _Screen(void) {
    uint8_t *chars;
    int columns,rows;
    if (!C65GetTextScreen(&chars,&columns,&rows)) { _Error("not text",0);return; }
    _Reply("OK");
    _AddText(" %X",columns);_AddText(" %X ",rows);
    _AddHex(chars,columns * rows);
}

static void _Registers(void) {
    _Reply("OK");
    _AddText(" %02X",cpu4510.a);_AddText(" %02X",cpu4510.x);_AddText(" %02X",cpu4510.y);
    _AddText(" %02X",cpu4510.z);_AddText(" %02X",cpu4510.b);
    _AddText(" %04X",(cpu4510.sph << 8) | cpu4510.s);_AddText(" %04X",cpu4510.pc);
    _AddText(" %02X",cpu4510.p);
}

static void _SetRegister(void) {
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    if (strcmp(r,"A") == 0) cpu4510.a = value & 0xFF;
    else if (strcmp(r,"X") == 0) cpu4510.x = value & 0xFF;
    else if (strcmp(r,"Y") == 0) cpu4510.y = value & 0xFF;
    else if (strcmp(r,"Z") == 0) cpu4510.z = value & 0xFF;
    else if (strcmp(r,"B") == 0) cpu4510.b = value & 0xFF;
    else if (strcmp(r,"SP") == 0) { cpu4510.s = value & 0xFF;cpu4510.sph = (value >> 8) & 0xFF; }
    else if (strcmp(r,"PC") == 0) cpu4510.pc = value & 0xFFFF;
    else if (strcmp(r,"P") == 0) cpu4510.p = value & 0xFF;
    else { _Error("register",0);return; }
    _Reply("OK");
}

static void _Peek(bool physical) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) {
        uint32_t a = address + i;
        data[i] = physical ? C65ReadPhysical(a & 0xFFFFF) : C65ReadCPU(a & 0xFFFF);
    }
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(bool physical) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) {
        uint32_t a = address + i;
        if (physical) C65WritePhysicalMemory(a & 0xFFFFF,data[i]); else C65WriteCPU(a & 0xFFFF,data[i]);
    }
    _Reply("OK");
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
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",paused);_AddText(" %d",C65IsTyping()); }
    else if (strcmp(word,"DIR") == 0) _Dir();
    else if (strcmp(word,"READ") == 0) _Read();
    else if (strcmp(word,"WRITE") == 0) _Write();
    else if (strcmp(word,"CREATE") == 0) _NameCommand(FSCreate,"create");
    else if (strcmp(word,"DELETE") == 0) _NameCommand(_DeleteAny,"delete");
    else if (strcmp(word,"MKDIR") == 0) _NameCommand(FSCreateDirectory,"mkdir");
    else if (strcmp(word,"RENAME") == 0) _Rename();
    else if (strcmp(word,"MOUNT") == 0) _Mount(true);
    else if (strcmp(word,"UNMOUNT") == 0) _Mount(false);
    else if (strcmp(word,"DISK") == 0) _Disk();
    else if (strcmp(word,"SHOT") == 0) _Shot();
    else if (strcmp(word,"TYPE") == 0) _Type();
    else if (strcmp(word,"SCREEN") == 0) _Screen();
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek(false);
    else if (strcmp(word,"POKE") == 0) _Poke(false);
    else if (strcmp(word,"MEMREAD") == 0) _Peek(true);
    else if (strcmp(word,"MEMWRITE") == 0) _Poke(true);
    else if (strcmp(word,"RESET") == 0) { C65Reset();_Reply("OK"); }
    else if (strcmp(word,"PAUSE") == 0) { paused = true;_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { paused = false;_Reply("OK"); }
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
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                lastCommand = COMClock();
                _Execute();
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

/**
 * @return     true if the C65 is paused (PAUSE).
 */
bool CTLIsPaused(void) {
    return paused;
}
