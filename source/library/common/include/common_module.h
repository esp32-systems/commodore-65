// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common_module.h
//      Purpose :   Common include files
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

#define APIX

//
//      Where files are kept : 1 (the default) the microSD card, 0 a USB key on the board's
//      hub. It is here, rather than in the storage part, because the USB part needs it too
//      (TinyUSB's mass storage support is only built for a USB key).
//
#ifndef USESDCARD
#define USESDCARD           (1)
#endif

#ifdef DEBUG
#define LOG   COMPrint
#define ASSERT(x) if (!(x)) ERROR("Assert")
#else
#define LOG(...)    {}
#define ASSERT(x)   {}
#endif

#define ERROR(x) COMError(x,__LINE__,__FILE__)

typedef void (*COMUPDATEFUNCTION)(void);

void COMInitialise(void);
APIX void COMWrite(char *s);
void COMPrint(char *format,...);
void COMError(char *msg,int line,char *fileName);

APIX uint32_t COMClock(void);
APIX uint64_t COMClockMicroseconds(void);
APIX uint32_t COMGetFreeSystemMemory(void);
APIX void COMWait(uint32_t ms);

bool COMAppRunning(void);
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc);
void COMUpdate(void);
APIX char *COMPlatformName(void);
APIX void COMSerialWrite(uint8_t byte);                                             // The serial link (on the board, the
APIX int COMSerialRead(void);                                                       // USB-C port the log uses) : next byte, or -1.

//
//      The application's main function is MAINPROGRAM() : in the runtime, the SDL wrapper
//      calls it ; on the board, app_main() (in common.c) does.
//
#ifdef RUNTIME
bool SYSYield(void);
void SYSExit(int code);                                                             // Close the runtime, with an exit code
#define KEEPINRAM(x) x
#else
#include "esp_attr.h"
#define KEEPINRAM(x) IRAM_ATTR x
void *COMGetI2CBus(void);                                                           // The board's I2C bus (an
                                                                                    // i2c_master_bus_handle_t) : HDMI and audio.
#endif
#define MAINPROGRAM MainApplication
int MAINPROGRAM(void);
