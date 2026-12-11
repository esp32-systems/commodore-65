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
