// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_keyboard.c
//      Purpose :   The Commodore 65's keyboard, from the USB keyboard.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu (xemu/c64_kbd_mapping.c and .h), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The joysticks are read by CIA1 as well : port 2 (port A) is the first gamepad and the
//      numeric keypad (8 2 4 6 and the diagonals, 0 or 5 fire), port 1 (port B) the second.
//      Port 1 also has the mouse, as a 1351 : its position in the SID's paddle registers,
//      its left button fire and its right button up.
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
#include "hid_module.h"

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
static uint8_t joystick[2] = { 0xFF,0xFF };                                         // Ports 1 and 2 : bit clear, pressed
static uint8_t mousePot[2] = { 0,0 };                                               // 1351 mouse in port 1 : X, Y

//
//      The numeric keypad as a joystick in port 2 : directions (up, down, left, right) and fire.
//
static const uint8_t keypadJoystick[][2] = {
    { KEY_KP8,0x01 },{ KEY_KP2,0x02 },{ KEY_KP4,0x04 },{ KEY_KP6,0x08 },
    { KEY_KP7,0x05 },{ KEY_KP9,0x09 },{ KEY_KP1,0x06 },{ KEY_KP3,0x0A },
    { KEY_KP0,0x10 },{ KEY_KP5,0x10 }
};

/**
 * @brief      A gamepad's joystick bits (up, down, left, right, fire : clear if pressed).
 *
 * @param[in]  player  The gamepad : only a real one (not the keyboard's stand in)
 */
static uint8_t _ReadPad(int player) {
    HIDGAMEPAD *pad = HIDReadGamepad(player);
    if (pad == NULL || !pad->connected) return 0xFF;
    uint8_t bits = 0;
    if (pad->dy < 0) bits |= 0x01;
    if (pad->dy > 0) bits |= 0x02;
    if (pad->dx < 0) bits |= 0x04;
    if (pad->dx > 0) bits |= 0x08;
    if (pad->a || pad->b || pad->x || pad->y) bits |= 0x10;
    return ~bits;
}

//
//      Typing : characters, and their keys (SHIFTED for the shifted ones).
//
static const char typeChars[] = "abcdefghijklmnopqrstuvwxyz0123456789 \r\n\":;,.=+-*/()!$<>?#%&'@[]^";
static const uint8_t typeKeys[] = {
    0x12,0x34,0x24,0x22,0x16,0x25,0x32,0x35,0x41,0x42,0x45,0x52,0x44,                // a-m
    0x47,0x46,0x51,0x76,0x21,0x15,0x26,0x36,0x37,0x11,0x27,0x31,0x14,                // n-z
    0x43,0x70,0x73,0x10,0x13,0x20,0x23,0x30,0x33,0x40,                               // 0-9
    0x74,0x01,0x01,0x73|SHIFTED,0x55,0x62,0x57,0x54,0x65,0x50,0x53,0x61,0x67,        // space ... /
    0x33|SHIFTED,0x40|SHIFTED,0x70|SHIFTED,0x13|SHIFTED,0x57|SHIFTED,0x54|SHIFTED,0x67|SHIFTED,
    0x10|SHIFTED,0x20|SHIFTED,0x23|SHIFTED,0x30|SHIFTED,0x56,0x55|SHIFTED,0x62|SHIFTED,0x66 // # ... ^ (up arrow)
};

//
//      Special keys, as the C64's control codes.
//
static const uint8_t typeSpecial[][2] = {
    { 0x0D,0x01 },{ 0x03,0x77 },{ 0x13,0x63 },{ 0x93,0x63|SHIFTED },                 // RETURN, RUN/STOP, HOME, CLR
    { 0x14,0x00 },{ 0x94,0x00|SHIFTED },                                             // DEL, INST
    { 0x11,0x07 },{ 0x91,0x07|SHIFTED },{ 0x1D,0x02 },{ 0x9D,0x02|SHIFTED },         // down, up, right, left
    { 0x85,0x04 },{ 0x89,0x04|SHIFTED },{ 0x86,0x05 },{ 0x8A,0x05|SHIFTED },         // F1-F8
    { 0x87,0x06 },{ 0x8B,0x06|SHIFTED },{ 0x88,0x03 },{ 0x8C,0x03|SHIFTED },
    { 0x1B,0x87 },{ 0x09,0x81 },{ 0x1F,0x83 },                                       // ESC, TAB, HELP
};

#define TYPE_FRAMES     (3)                                                         // Frames a key is down, and up

static char typeBuffer[256];
static int typePosition = -1,typeFrame;                                             // -1 : not typing

/**
 * @brief      Type some text, as if on the keyboard : a key every 6 frames. Letters are
 *             typed unshifted (upper case on the C65), \n is RETURN, and the C64's control
 *             codes are their keys ($0D RETURN, $03 RUN/STOP, $13 HOME, $93 CLR, $14 DEL,
 *             $94 INST, $11 $91 $1D $9D down up right left, $85-$8C F1-F8) and $1B ESC,
 *             $09 TAB, $1F HELP.
 *
 * @param[in]  text  The text (up to 255 characters); it is copied.
 */
void C65TypeText(const char *text) {
    strncpy(typeBuffer,text,sizeof(typeBuffer) - 1);typeBuffer[sizeof(typeBuffer) - 1] = '\0';
    typePosition = 0;typeFrame = 0;
}

/**
 * @brief      The SID's paddle registers ($D419, $D41A) : the 1351 mouse in port 1.
 *
 * @param[in]  axis  0 X, 1 Y
 *
 * @return     Its position, mod 64, in bits 1-6.
 */
uint8_t C65MousePot(int axis) {
    return mousePot[axis & 1];
}

/**
 * @return     true if C65TypeText() is still typing.
 */
bool C65IsTyping(void) {
    return typePosition >= 0;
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
    joystick[0] = _ReadPad(1);                                                      // Port 1 : the second pad,
    int32_t mx,my,buttons;                                                          // and the mouse, a 1351 : its
    HIDGetMouseStatus(&mx,&my,&buttons);                                            // position (mod 64) in the paddles,
    mousePot[0] = (mx & 63) << 1;                                                   // Y up the screen, left button
    mousePot[1] = (-my & 63) << 1;                                                  // fire, right button up.
    if (buttons & 1) joystick[0] &= ~0x10;
    if (buttons & 4) joystick[0] &= ~0x01;
    joystick[1] = _ReadPad(0);                                                      // Port 2 : the first, and the keypad.
    for (unsigned i = 0;i < sizeof(keypadJoystick) / sizeof(keypadJoystick[0]);i++) {
        if (KBDIsUSBKeyDown(keypadJoystick[i][0])) joystick[1] &= ~keypadJoystick[i][1];
    }
}

static void _PressTyped(void) {
    if (typePosition < 0) return;
    uint8_t c = (uint8_t)typeBuffer[typePosition];
    if (c == '\0') { typePosition = -1;return; }
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
    if (typeFrame < TYPE_FRAMES) {                                                  // Down
        int pos = -1;
        const char *p = (c < 0x80 && c != 0x0D && c != 0x09) ? strchr(typeChars,c) : NULL;
        if (p != NULL && c != 0) pos = typeKeys[p - typeChars];
        for (unsigned i = 0;i < sizeof(typeSpecial) / sizeof(typeSpecial[0]);i++) {
            if (typeSpecial[i][0] == c) pos = typeSpecial[i][1];
        }
        if (pos >= 0) {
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
    uint8_t result = effect & joystick[0];                                         // (Port B : joystick 1 too.)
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
    return result & effect & joystick[1];                                           // (Port A : joystick 2 too.)
}
