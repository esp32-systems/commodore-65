// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_diskmenu.c
//      Purpose :   The disk menu : choosing the disk image, or directory, for each unit.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the C65's display, and the C65 stops (and is silent)
//      while it is open. It lists the directories and .d64, .d71 and .d81 files on the
//      storage, from where the unit is, and "(this directory)" : the unit uses the files in
//      the directory shown, as an SD2IEC does.
//
//          Up, down, Page Up, Page Down    Move
//          Return                          Put the disk in the unit (or go into the directory)
//          Tab                             The next unit (8 to 11)
//          F                               Flat out, or the C65's speed
//          R                               Reset, and run "START" (the disk's menu)
//          Print Screen, or Backspace      Close it
//
//      It is drawn with the C65's own font, from its ROM.
//      The commit the emulator was built from (commit.cmake) is in the frame, bottom right.
//

#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>
#include "c65_module_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)

#define COLUMNS         (36)                                                        // Characters across
#define ROWS            (18)                                                        // and down
#define LIST_ROWS       (13)                                                        // The list, from row 3
#define SCALE           (3)                                                         // Pixel size
#define BOX_WIDTH       ((COLUMNS + 2) * 8 * SCALE)                                 // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * 8 * SCALE)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define FONT            (0x29800)                                                   // The ROM's upper and lower case font
#define MAX_ENTRIES     (256)

#define COLOUR_BORDER   (0x7C70DA)                                                  // (The C65's light blue,
#define COLOUR_PAPER    (0x3E31A2)                                                  // blue,
#define COLOUR_INK      (0xFFFFFF)                                                  // and white.)
#define COLOUR_TITLE    (0xBFCE72)                                                  // (Yellow.)

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
} ENTRY;

static bool open = false;
static bool releasing = false;                                                      // Closed : waiting for the keys to go up
static int drive = 0;                                                               // Units 8-11 are drives 0-3
static char directory[FS_MAXFILENAMESIZE+1];                                        // The directory shown ("/..." )
static ENTRY *entries = NULL;
static int entryCount,selected,top;
static bool wasDown[256];
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static uint8_t inverse[ROWS];                                                       // Rows shown reversed

// *******************************************************************************************
//
//                                      The directory
//
// *******************************************************************************************

static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsDisk(const char *name) {
    int n = strlen(name);
    return n > 4 && (strcasecmp(name + n - 4,".d81") == 0 || strcasecmp(name + n - 4,".d64") == 0 ||
                     strcasecmp(name + n - 4,".d71") == 0);
}

//
//      Read the directory : first "(this directory)", then ".." and the directories, then
//      the disks.
//
static void _ReadDirectory(void) {
    entryCount = 0;
    strcpy(entries[entryCount].name,"(this directory)");entries[entryCount++].isDirectory = false;
    if (strcmp(directory,"/") != 0) {
        strcpy(entries[entryCount].name,"..");entries[entryCount++].isDirectory = true;
    }
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h >= 0) {
        FSOBJECTINFO info;
        int32_t e;
        while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
            if (e != 0 || info.name[0] == '.') continue;
            if (!info.isDirectory && !_IsDisk(info.name)) continue;
            strcpy(entries[entryCount].name,info.name);
            entries[entryCount++].isDirectory = info.isDirectory;
        }
        FSCloseDirectory(h);
    }
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
    selected = top = 0;
}

//
//      The full name of an entry : false if it is too long.
//
static bool _FullName(char *buffer,const char *name) {
    if (strlen(directory) + strlen(name) + 1 > FS_MAXFILENAMESIZE) return false;
    strcpy(buffer,directory);
    if (buffer[strlen(buffer)-1] != '/') strcat(buffer,"/");
    strcat(buffer,name);
    return true;
}

//
//      Start where the unit is : in its directory, or in the image's, with the image selected.
//      (C65GetDisk() gives "/...", a directory ending with "/".)
//
static void _StartAt(void) {
    const char *disk = C65GetDisk(drive);
    const char *slash = strrchr(disk,'/');
    int n = (slash == NULL) ? 0 : slash - disk;
    if (n == 0 || n > FS_MAXFILENAMESIZE) strcpy(directory,"/");
    else { memcpy(directory,disk,n);directory[n] = '\0'; }
    _ReadDirectory();
    if (slash != NULL && slash[1] != '\0') {                                        // An image : select it.
        for (int i = 1;i < entryCount;i++) {
            if (!entries[i].isDirectory && strcasecmp(entries[i].name,slash + 1) == 0) selected = i;
        }
    }
}

// *******************************************************************************************
//
//                                          Drawing
//
// *******************************************************************************************

static void _Print(int row,const char *s) {
    memset(text[row],' ',COLUMNS);text[row][COLUMNS] = '\0';
    int n = strlen(s);
    memcpy(text[row],s,n > COLUMNS ? COLUMNS : n);
}

static uint8_t _ScreenCode(char c) {                                                // ASCII : the lower case set's code
    if (c >= 'a' && c <= 'z') return c - 'a' + 1;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 65;
    if (c == '@') return 0;
    if (c == '[') return 27;
    if (c == ']') return 29;
    if (c == '_') return 100;
    if (c >= ' ' && c <= '?') return c;
    return '?';
}

static void _DrawCharacter(uint8_t *fb,int col,int row,char c,uint32_t ink,uint32_t paper) {
    uint8_t code = _ScreenCode(c);
    int x = BOX_X + (col + 1) * 8 * SCALE,y = BOX_Y + (row + 1) * 8 * SCALE;
    uint8_t inkBytes[3] = { ink & 0xFF,(ink >> 8) & 0xFF,ink >> 16 };
    uint8_t paperBytes[3] = { paper & 0xFF,(paper >> 8) & 0xFF,paper >> 16 };
    for (int line = 0;line < 8 * SCALE;line++) {
        uint8_t bits = C65ReadPhysical(FONT + code * 8 + line / SCALE);
        uint8_t *p = fb + (y + line) * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL;
        for (int i = 0;i < 8 * SCALE;i++) {
            const uint8_t *c = (bits & (0x80 >> (i / SCALE))) ? inkBytes : paperBytes;
            *p++ = c[0];*p++ = c[1];*p++ = c[2];
        }
    }
}

static void _Draw(void) {
    char line[FS_MAXFILENAMESIZE * 2 + 16];                                         // (_Print() cuts it to fit.)
    const char *disk = C65GetDisk(drive);
    snprintf(line,sizeof(line),"Unit %d : %s",drive + 8,disk);
    _Print(0,line);
    _Print(1,directory);
    _Print(2,C65IsFast() ? "Speed : flat out" : "Speed : the C65's");
    memset(inverse,0,sizeof(inverse));
    if (selected < top) top = selected;
    if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
    for (int i = 0;i < LIST_ROWS;i++) {
        int n = top + i;
        if (n < entryCount) {
            snprintf(line,sizeof(line)," %s%s",entries[n].name,entries[n].isDirectory ? "/" : "");
            _Print(3 + i,line);
            inverse[3 + i] = (n == selected);
        } else {
            _Print(3 + i,"");
        }
    }
    _Print(ROWS - 2,"RETURN choose  TAB unit  F speed");
    _Print(ROWS - 1,"R reset  BKSP START  PRTSC close");
    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {
        for (int col = 0;col < COLUMNS;col++) {
            uint32_t ink = (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = COLOUR_PAPER;
            if (inverse[row]) { uint32_t t = ink;ink = paper;paper = t; }
            _DrawCharacter(fb,col,row,text[row][col],ink,paper);
        }
    }
    const char *commit = BUILD_COMMIT;                                              // The commit, in the frame's bottom
    int start = COLUMNS + 1 - (int)strlen(commit);                                  // edge, right justified.
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_PAPER,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
}

// *******************************************************************************************
//
//                                      Keys and choosing
//
// *******************************************************************************************

static bool _Pressed(uint8_t key) {                                                 // Newly down
    bool down = KBDIsUSBKeyDown(key);
    bool pressed = down && !wasDown[key];
    wasDown[key] = down;
    return pressed;
}

static void _Close(void) {
    open = false;releasing = true;
    SNDMute(false);
    VICSetFrameSkip(false);                                                         // Draw the whole display again.
}

static void _Choose(void) {
    ENTRY *e = &entries[selected];
    char name[FS_MAXFILENAMESIZE+1];
    if (selected == 0) {                                                            // (this directory)
        if (C65InsertDisk(drive,directory)) _Close();
    } else if (strcmp(e->name,"..") == 0) {                                         // Up a directory
        char *slash = strrchr(directory,'/');
        if (slash == directory) slash[1] = '\0'; else *slash = '\0';
        _ReadDirectory();
    } else if (!_FullName(name,e->name)) {                                          // (Too long.)
        return;
    } else if (e->isDirectory) {                                                    // Into a directory
        strcpy(directory,name);
        _ReadDirectory();
    } else {                                                                        // A disk
        if (C65InsertDisk(drive,name)) _Close();
    }
}

/**
 * @brief      The disk menu : opened by Print Screen. Call it each time round the main
 *             loop.
 *
 * @return     true if it is open : the C65 should not run.
 */
bool C65DiskMenuUpdate(void) {
    if (releasing) {                                                                // So the C65 doesn't get them.
        releasing = KBDIsUSBKeyDown(KEY_ENTER) || KBDIsUSBKeyDown(KEY_KPENTER) ||
                    KBDIsUSBKeyDown(KEY_BACKSPACE) || KBDIsUSBKeyDown(KEY_SYSRQ) ||
                    KBDIsUSBKeyDown(KEY_R);
        if (releasing) return true;
    }
    if (!open) {
        if (!_Pressed(KEY_SYSRQ)) return false;
        if (!STGIsAvailable()) return false;
        if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
        if (entries == NULL) return false;
        open = true;
        SNDMute(true);
        VICSetFrameSkip(true);
        for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);                // Only keys pressed from now.
        _StartAt();
        _Draw();
        return true;
    }
    int was = selected;
    bool redraw = false;
    if (_Pressed(KEY_UP) && selected > 0) selected--;
    if (_Pressed(KEY_DOWN) && selected < entryCount - 1) selected++;
    if (_Pressed(KEY_PAGEUP)) selected = (selected > LIST_ROWS) ? selected - LIST_ROWS : 0;
    if (_Pressed(KEY_PAGEDOWN)) selected = (selected + LIST_ROWS < entryCount) ? selected + LIST_ROWS : entryCount - 1;
    if (_Pressed(KEY_TAB)) { drive = (drive + 1) % C65_UNITS;_StartAt();redraw = true; }
    if (_Pressed(KEY_F)) { C65SetFast(!C65IsFast());redraw = true; }
    if (_Pressed(KEY_BACKSPACE)) { C65ResetAndType("run \"start\"\r");_Close(); }
    if (_Pressed(KEY_R)) { C65Reset();_Close(); }                                  // The C65's reset, not the board's
    if (_Pressed(KEY_ENTER) || _Pressed(KEY_KPENTER)) { _Choose();redraw = true; }
    if (open && _Pressed(KEY_SYSRQ)) _Close();
    if (open && (redraw || selected != was)) _Draw();
    return true;
}
