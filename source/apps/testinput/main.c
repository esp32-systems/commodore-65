// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Input test : logs the keys typed, the mouse and the gamepad as they change.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "c65pc.h"

/**
 * @brief      Log the input devices as they change, for ever.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    HIDInitialise();                                                                // Keyboard, mouse, gamepad, USB.
    LOG("Waiting for the USB devices");
    USBWaitForDevices();
    LOG("USB devices settled (%u changes)",(unsigned)USBDeviceChanges());

    int32_t lastX = 0,lastY = 0,lastButtons = 0,lastWheel = 0;
    char lastPad[64] = "";
    while (COMAppRunning()) {
        COMUpdate();
        int key = KBDGetKey();                                                      // Keys typed
        if (key != 0) LOG("Key %d '%c'",key,(key >= ' ' && key < 127) ? key : '.');

        int32_t x,y,buttons,wheel;                                                  // Mouse
        HIDGetMouseStatus(&x,&y,&buttons);
        wheel = HIDGetMouseWheel();
        if (x != lastX || y != lastY || buttons != lastButtons || wheel != lastWheel) {
            LOG("Mouse %d,%d buttons %d wheel %d",(int)x,(int)y,(int)buttons,(int)wheel);
            lastX = x;lastY = y;lastButtons = buttons;lastWheel = wheel;
        }

        HIDGAMEPAD *pad = HIDReadGamepad(0);                                        // Gamepad (or keyboard stand in)
        char text[64] = "none";
        if (pad != NULL) {
            snprintf(text,sizeof(text),"%s dx %d dy %d A%d B%d X%d Y%d",pad->connected ? "pad" : "keys",
                     pad->dx,pad->dy,pad->a,pad->b,pad->x,pad->y);
        }
        if (strcmp(text,lastPad) != 0) {
            LOG("Gamepad 0 : %s",text);
            strcpy(lastPad,text);
        }
        COMWait(10);
    }
    return 0;
}
