// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vic3_module_local.h
//      Purpose :   VIC-III : its internals (drawing, and output to the display).
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "vic3_module.h"
#include "display_module.h"

#define LEFT_BORDER     (32)                                                        // Screen, in 640 pixel units
#define RIGHT_BORDER    (32)
#define TOP_BORDER      (16)
#define BOTTOM_BORDER   (16)
#define SCREEN_WIDTH    (640 + LEFT_BORDER + RIGHT_BORDER)
#define SCREEN_HEIGHT   (200 + TOP_BORDER + BOTTOM_BORDER)

#define OUT_WIDTH       (SCREEN_WIDTH * 3 / 2)                                      // On the display
#define OUT_HEIGHT      (SCREEN_HEIGHT * 3)
#define OUT_X           ((DSP_WIDTH - OUT_WIDTH) / 2)
#define OUT_Y           ((DSP_HEIGHT - OUT_HEIGHT) / 2)

//
//      The output of the lines drawn (vic3_output.c) : on the board, on core 1.
//
typedef struct {
    int slot;                                                                       // Its place in the hashes : its line,
                                                                                    // or V400's odd ones, SCREEN_HEIGHT on
    int row,rows;                                                                   // The first display row, and how many
    bool wide;                                                                      // H1280 : SCREEN_WIDTH * 2 pixels
    bool mono;                                                                      // To be made grey
    bool clearSides;                                                                // The row was wide : clear its sides.
    bool always;                                                                    // Output it even if it is the same.
} VIC3OUTPUT;

void VIC3OutputInitialise(void);
uint32_t *VIC3OutputBuffer(void);                                                    // Where to draw the next line,
void VIC3OutputLine(const VIC3OUTPUT *out);                                           // then output it.
