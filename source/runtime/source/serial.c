// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      serial.c
//      Purpose :   The serial link, on the PC : the terminal the runtime was started from.
//      Date :      10th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Sent bytes go to stdout, as the log does. Received bytes are read from stdin without
//      waiting ; the terminal is left as it is, so it passes a line at a time, when Enter is
//      pressed, and echoes what is typed.
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

#ifdef _WIN32
#include <conio.h>
#else
#include <poll.h>
#endif

/**
 * @brief      Send a byte.
 *
 * @param[in]  byte  The byte.
 */
void COMSerialWrite(uint8_t byte) {
    fputc(byte,stdout);
    fflush(stdout);
}

/**
 * @return     The next byte typed, or -1 if there is none.
 */
int COMSerialRead(void) {
#ifdef _WIN32
    return _kbhit() ? (int)(uint8_t)_getch() : -1;
#else
    struct pollfd input = { .fd = 0, .events = POLLIN };
    if (poll(&input,1,0) <= 0 || !(input.revents & POLLIN)) return -1;
    uint8_t byte;
    return (read(0,&byte,1) == 1) ? (int)byte : -1;
#endif
}
