// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.h
//      Purpose :   Keys that aren't the C65's, and the joysticks.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

void INPInitialise(void);
void INPUpdate(void);                                                               // Call it all the time
void INPStart(int mode);                                                            // Restart, a C65START
int INPGetFirstPort(void);                                                          // The first joystick's : 0 port 1, 1 port 2, 2 both
void INPSetFirstPort(int n);
int INPGetMousePort(void);                                                          // 1, 2, or 0 for no mouse
void INPSetMousePort(int n);
