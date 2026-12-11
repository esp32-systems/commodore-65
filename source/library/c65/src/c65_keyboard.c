// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_keyboard.c
//      Purpose :   The Commodore 65's keyboard, from the USB keyboard.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
//      Adapted from xemu (xemu/c64_kbd_mapping.c and .h), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The keyboard is the C64's 8x8 matrix, scanned by CIA1 (port A selects rows, port B
//      reads them), with a ninth row for the C65's extra keys (selected by $D607 bit 1).
//      A position is $RC : row R, column C. With bit 3 set, the key is pressed with SHIFT
//      (cursor up and left, the even function keys).
//
//      PC key          C65 key             PC key          C65 key
//      Backspace       INST/DEL            Left ALT        Commodore
//      Home            CLR/HOME            Right ALT       ALT
//      Insert          +                   Tab             TAB
//      Delete          Pound               Escape          ESC
//      [               @                   End             RUN/STOP
//      ]               *                   Page Up         HELP
//      '               :                   Page Down       RESTORE
//      \               Up arrow            F9-F12          F9-F12
//      `               Left arrow
//

#include <string.h>
#include <ctype.h>
#include "c65_module_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"

#define SHIFTED         (8)
#define RIGHT_SHIFT     (0x64)
#define EXTRA_ROW       (8)                                                         // The C65's own keys
#define RESTORE         (0x90)

static const uint8_t keyMap[][2] = {
    { KEY_BACKSPACE,0x00 },{ KEY_ENTER,0x01 },{ KEY_KPENTER,0x01 },
    { KEY_RIGHT,0x02 },{ KEY_LEFT,0x02|SHIFTED },
    { KEY_F7,0x03 },{ KEY_F8,0x03|SHIFTED },{ KEY_F1,0x04 },{ KEY_F2,0x04|SHIFTED },
    { KEY_F3,0x05 },{ KEY_F4,0x05|SHIFTED },{ KEY_F5,0x06 },{ KEY_F6,0x06|SHIFTED },
    { KEY_DOWN,0x07 },{ KEY_UP,0x07|SHIFTED },
    { KEY_3,0x10 },{ KEY_W,0x11 },{ KEY_A,0x12 },{ KEY_4,0x13 },
    { KEY_Z,0x14 },{ KEY_S,0x15 },{ KEY_E,0x16 },{ KEY_LEFTSHIFT,0x17 },
    { KEY_5,0x20 },{ KEY_R,0x21 },{ KEY_D,0x22 },{ KEY_6,0x23 },
    { KEY_C,0x24 },{ KEY_F,0x25 },{ KEY_T,0x26 },{ KEY_X,0x27 },
    { KEY_7,0x30 },{ KEY_Y,0x31 },{ KEY_G,0x32 },{ KEY_8,0x33 },
    { KEY_B,0x34 },{ KEY_H,0x35 },{ KEY_U,0x36 },{ KEY_V,0x37 },
    { KEY_9,0x40 },{ KEY_I,0x41 },{ KEY_J,0x42 },{ KEY_0,0x43 },
    { KEY_M,0x44 },{ KEY_K,0x45 },{ KEY_O,0x46 },{ KEY_N,0x47 },
    { KEY_INSERT,0x50 },{ KEY_KPPLUS,0x50 },{ KEY_P,0x51 },{ KEY_L,0x52 },
    { KEY_MINUS,0x53 },{ KEY_KPMINUS,0x53 },{ KEY_DOT,0x54 },{ KEY_APOSTROPHE,0x55 },
    { KEY_LEFTBRACE,0x56 },{ KEY_COMMA,0x57 },
    { KEY_DELETE,0x60 },{ KEY_RIGHTBRACE,0x61 },{ KEY_KPASTERISK,0x61 },{ KEY_SEMICOLON,0x62 },
    { KEY_HOME,0x63 },{ KEY_RIGHTSHIFT,0x64 },{ KEY_EQUAL,0x65 },{ KEY_BACKSLASH,0x66 },
    { KEY_SLASH,0x67 },{ KEY_KPSLASH,0x67 },
    { KEY_1,0x70 },{ KEY_GRAVE,0x71 },{ KEY_LEFTCTRL,0x72 },{ KEY_RIGHTCTRL,0x72 },
    { KEY_2,0x73 },{ KEY_SPACE,0x74 },{ KEY_LEFTALT,0x75 },{ KEY_Q,0x76 },{ KEY_END,0x77 },
    { KEY_SCROLLLOCK,0x80 },{ KEY_TAB,0x81 },{ KEY_RIGHTALT,0x82 },{ KEY_PAGEUP,0x83 },
    { KEY_F9,0x84 },{ KEY_F10,0x84|SHIFTED },{ KEY_F11,0x85 },{ KEY_F12,0x85|SHIFTED },
    { KEY_ESC,0x87 },
    { KEY_PAGEDOWN,RESTORE },
};

static uint8_t matrix[10];                                                          // Bit clear : pressed
static bool restore;

//
//      Typing : characters, and their keys (SHIFTED for the shifted ones).
//
static const char typeChars[] = "abcdefghijklmnopqrstuvwxyz0123456789 \r\n\":;,.=+-*/()!$<>?";
static const uint8_t typeKeys[] = {
    0x12,0x34,0x24,0x22,0x16,0x25,0x32,0x35,0x41,0x42,0x45,0x52,0x44,                // a-m
    0x47,0x46,0x51,0x76,0x21,0x15,0x26,0x36,0x37,0x11,0x27,0x31,0x14,                // n-z
    0x43,0x70,0x73,0x10,0x13,0x20,0x23,0x30,0x33,0x40,                               // 0-9
    0x74,0x01,0x01,0x73|SHIFTED,0x55,0x62,0x57,0x54,0x65,0x50,0x53,0x61,0x67,        // space ... /
    0x33|SHIFTED,0x40|SHIFTED,0x70|SHIFTED,0x13|SHIFTED,0x57|SHIFTED,0x54|SHIFTED,0x67|SHIFTED
};

#define TYPE_FRAMES     (3)                                                         // Frames a key is down, and up

static char typeBuffer[256];
static int typePosition = -1,typeFrame;                                             // -1 : not typing

/**
 * @brief      Type some text, as if on the keyboard : a key every 6 frames. Letters are
 *             typed unshifted (upper case on the C65), \n is RETURN.
 *
 * @param[in]  text  The text (up to 255 characters); it is copied.
 */
void C65TypeText(const char *text) {
    strncpy(typeBuffer,text,sizeof(typeBuffer) - 1);typeBuffer[sizeof(typeBuffer) - 1] = '\0';
    typePosition = 0;typeFrame = 0;
}

//
//      Press the next typed key, if typing.
//
static void _PressTyped(void);

static void _Press(int pos) {
    matrix[pos >> 4] &= ~(1 << (pos & 7));
}

/**
 * @brief      Read the USB keyboard into the matrix (once a frame).
 */
void C65KeyboardUpdate(void) {
    memset(matrix,0xFF,sizeof(matrix));
    restore = false;
    for (unsigned i = 0;i < sizeof(keyMap) / sizeof(keyMap[0]);i++) {
        if (KBDIsUSBKeyDown(keyMap[i][0])) {
            int pos = keyMap[i][1];
            if (pos == RESTORE) { restore = true;continue; }
            _Press(pos);
            if (pos & SHIFTED) _Press(RIGHT_SHIFT);
        }
    }
    _PressTyped();
}

static void _PressTyped(void) {
    if (typePosition < 0) return;
    char c = tolower(typeBuffer[typePosition]);
    if (c == '\0') { typePosition = -1;return; }
    if (typeFrame < TYPE_FRAMES) {                                                  // Down
        const char *p = strchr(typeChars,c);
        if (p != NULL) {
            int pos = typeKeys[p - typeChars];
            _Press(pos);
            if (pos & SHIFTED) _Press(RIGHT_SHIFT);
        }
    }
    if (++typeFrame == TYPE_FRAMES * 2) { typeFrame = 0;typePosition++; }           // then up, then the next.
}

/**
 * @return     true if RESTORE is pressed (it is not in the matrix : it is NMI).
 */
bool C65KeyboardRestore(void) {
    return restore;
}

/**
 * @brief      Read the columns (CIA1 port B).
 *
 * @param[in]  select  The rows selected (port A's outputs, 0 selects)
 * @param[in]  effect  Port B's own outputs (0 pulls a line low)
 */
uint8_t C65KeyboardReadB(uint8_t select,uint8_t effect) {
    uint8_t result = effect;
    for (int r = 0;r < 8;r++) if (!(select & (1 << r))) result &= matrix[r];
    if (!(c65PortD607 & 2)) result &= matrix[EXTRA_ROW];
    return result;
}

/**
 * @brief      Read the rows (CIA1 port A), the other way round.
 *
 * @param[in]  select  The columns selected (port B's outputs, 0 selects)
 * @param[in]  effect  Port A's own outputs
 */
uint8_t C65KeyboardReadA(uint8_t select,uint8_t effect) {
    uint8_t columns = ~select,result = 0;
    for (int r = 0;r < 8;r++) if ((matrix[r] & columns) == columns) result |= (1 << r);
    return result & effect;
}
