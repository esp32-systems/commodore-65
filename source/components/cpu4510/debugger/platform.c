// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      platform.c
//      Purpose :   4510 and 6510 debugger : the screen and sound, on the board and in the runtime.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The grid is drawn on the display's frame buffer (display_module.h), which both the
//      board and the runtime have : three times size (720 x 600), in the middle. What was
//      there is kept when it is first shown, and put back when it goes, so the display is
//      as the application left it. Only the cells that change are drawn.
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

#define SCALE           (3)
#define AREA_WIDTH      (GRID_WIDTH * CELL_WIDTH * SCALE)                           // The grid, on the display.
#define AREA_HEIGHT     (GRID_HEIGHT * CELL_HEIGHT * SCALE)
#define X_ORIGIN        ((DSP_WIDTH - AREA_WIDTH) / 2)
#define Y_ORIGIN        ((DSP_HEIGHT - AREA_HEIGHT) / 2)
#define MARGIN          (CELL_HEIGHT * SCALE)                                       // An empty line above it, and one below
#define BOX_TOP         (Y_ORIGIN - MARGIN)                                         // All that is drawn on
#define BOX_HEIGHT      (AREA_HEIGHT + MARGIN * 2)

static bool onDisplay = false;                                                      // The grid is drawn on the display.
static uint8_t *saved = NULL;                                                       // What was under it.
static DBGCELL painted[GRID_HEIGHT][GRID_WIDTH];                                    // What is drawn there.
static uint8_t paintedShift[GRID_HEIGHT];
static uint8_t colourBytes[5][3];                                                   // Colours, as the frame buffer's bytes.

static void _DrawRow(uint8_t *fb,int row);
#include "debugger_platform_shared.h"

/**
 * @brief      Draw a row of the grid on the frame buffer.
 */
static void _DrawRow(uint8_t *fb,int row) {
    int y = Y_ORIGIN + row * CELL_HEIGHT * SCALE;
    _Fill(fb,X_ORIGIN,y,AREA_WIDTH,CELL_HEIGHT * SCALE,DBG_BACKGROUND);
    for (int col = 0;col < GRID_WIDTH;col++) {
        DBGCELL *cell = &dbgGrid[row][col];
        int x = X_ORIGIN + (col * CELL_WIDTH + dbgRowShift[row]) * SCALE;
        if (x + CELL_WIDTH * SCALE > X_ORIGIN + AREA_WIDTH) continue;               // (Shifted off the edge.)
        if ((cell->colours & 15) != DBG_BACKGROUND) _Fill(fb,x,y,CELL_WIDTH * SCALE,CELL_HEIGHT * SCALE,cell->colours & 15);
        const uint8_t *glyph = commonFont + (cell->character - 0x20) * 5;
        for (int column = 0;column < 5;column++) {                                  // Each column, runs of set pixels.
            uint8_t bits = glyph[column];
            for (int line = 0;line < 7;) {
                if ((bits & (1 << line)) == 0) { line++;continue; }
                int start = line;
                while (line < 7 && (bits & (1 << line)) != 0) line++;
                _Fill(fb,x + column * SCALE,y + start * SCALE,SCALE,(line - start) * SCALE,cell->colours >> 4);
            }
        }
    }
}

