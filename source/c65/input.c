// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys that aren't the C65's, and the joysticks.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ctrl-F11        The menu
//      Ctrl-Escape     Restart
//      Ctrl-F12        Turbo, on or off
//

#include <string.h>
#include "c65.h"
#include "c65_module.h"
#include "drives_module.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

static volatile bool resetWanted = false,turboWanted = false;
#define BOTH_PORTS      (2)
static int firstPort = 1,mousePort = 1;

#define MOUSE_SLOWER    (2)                                                         // Mice now send more for the same movement.

int INPGetMousePort(void) { return mousePort; }
void INPSetMousePort(int n) { mousePort = n; }

int INPGetFirstPort(void) { return firstPort; }
void INPSetFirstPort(int n) { firstPort = (n >= 0 && n <= BOTH_PORTS) ? n : 1; }

/**
 * @brief      A key has gone down or up. (This is in the keyboard's task.)
 */
static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {
    if (!isDown || MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    if (DBGIsStopped()) return;                                                     // They are the debugger's.
    #endif
    const bool ctrl = (modifiers & 0x11) != 0;
    if (code == KEY_ESC && ctrl) resetWanted = true;
    if (code == KEY_F12 && ctrl) turboWanted = true;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

void INPStart(int mode) { C65Reset((C65START)mode); }

static uint8_t _Pad(int n) {
    const HIDGAMEPAD *p = HIDReadGamepad(n);
    if (p == NULL || !p->connected) return 0xFF;
    return ~((p->dy < 0 ? 1 : 0) | (p->dy > 0 ? 2 : 0) | (p->dx < 0 ? 4 : 0) | (p->dx > 0 ? 8 : 0) | ((p->a || p->b || p->x || p->y) ? 16 : 0));
}

/**
 * @brief      A port's gamepad : 0 the first, 1 the second. The first has both ports, if that was chosen and there is no second.
 */
static int _PadFor(int port) {
    const HIDGAMEPAD *second = HIDReadGamepad(1);
    if (firstPort == BOTH_PORTS) return (port == 1 || second == NULL || !second->connected) ? 0 : 1;
    return (port == firstPort) ? 0 : 1;
}

void INPUpdate(void) {
    for (int port = 0;port < 2;port++) KEYSetJoystick(port,_Pad(_PadFor(port)));
    int32_t x,y,buttons;
    const bool isMouse = HIDGetMouseMovement(&x,&y);
    HIDGetMouseStatus(NULL,NULL,&buttons);
    buttons = (buttons & 1) | ((buttons & 4) >> 1) | ((buttons & 2) << 1);      // Here 2 is the right one, and 4 the middle one.
    KEYSetMouse(isMouse ? mousePort - 1 : -1,x / MOUSE_SLOWER,-y / MOUSE_SLOWER,(buttons & 1) != 0,(buttons & 2) != 0);
    if (turboWanted) { turboWanted = false;C65SetTurbo(!C65GetTurbo()); }
    if (resetWanted) { resetWanted = false;INPStart(SETGetStart()); }
}
