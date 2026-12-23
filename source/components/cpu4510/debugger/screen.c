// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      screen.c
//      Purpose :   4510 debugger screen, as a grid of characters.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A grid of GRID_WIDTH x GRID_HEIGHT characters (the Neo6502 emulator's 5 x 7 font in
//      6 x 8 cells), which platform.c shows. The rows and columns below are from 0, after a
//      blank row at the top and a blank column on the left (and there is a blank row at
//      the bottom, and a blank column on the right) :
//
//          Rows 0-15, columns 0-20     Disassembly from the code address (the longest
//                                      instruction is 14 characters, from column 5)
//          Rows 0-9, columns 23-33     Registers, one a line (as the Neo6502's), and the
//                                      breakpoint
//          Rows 11-12, columns 23-35   The mapping, from the last MAP : the offset of the
//                                      lower (ML) and upper (MH) 32K, and which of their
//                                      8K blocks are mapped (block 3 or 7 first)
//          Rows 0-7, columns 36-38     Flags, one a line, 0 or 1
//          Row 9, columns 36-38        MAP, if interrupts are held off until EOM
//          Rows 17-24                  Memory from the data address, 38 columns, centred
//                                      under the 40 above
//

#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "cpu_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

#define CODE_LINES      (16)                                                        // Disassembly lines
#define MEMORY_LINES    (8)                                                         // Memory rows
#define MEMORY_WIDTH    (38)                                                        // Memory row : address, 8 bytes, 8 characters
#define LEFT_MARGIN     (1)                                                         // A blank column each side,
#define TOP_MARGIN      (1)                                                         // and a blank row above and below.

DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];                                           // What is shown,
uint8_t dbgRowShift[GRID_HEIGHT];
static DBGCELL work[GRID_HEIGHT][GRID_WIDTH];                                       // and where the screen is drawn first : only
static uint8_t workShift[GRID_HEIGHT];                                              // the changes are copied.
const uint16_t dbgColours[5] = { 0x004,0x0F0,0x0FF,0xFF0,0xF00 };                   // As the Neo6502's.

/**
 * @brief      Put text in the grid. (Not inlined : GCC's array bounds check, -O2, then
 *             wrongly thinks it runs past the end of the strings.)
 *
 * @param[in]  col         Column
 * @param[in]  row         Row
 * @param[in]  text        Text
 * @param[in]  colour      Colour
 * @param[in]  background  Background colour
 */
static __attribute__((noinline)) void Text(int col,int row,const char *text,int colour,int background) {
    row += TOP_MARGIN;
    for (col += LEFT_MARGIN;*text != '\0' && col < GRID_WIDTH - LEFT_MARGIN;text++,col++) {
        int c = (uint8_t)*text;
        if (c < 0x20 || c > 0x7F) c = '?';
        work[row][col].character = c;
        work[row][col].colours = (colour << 4) | background;
    }
}

/**
 * @brief      Put a hex number in the grid
 */
static void Hex(int col,int row,uint32_t value,int digits,int colour,int background) {
    char buffer[12];
    snprintf(buffer,sizeof(buffer),"%0*X",digits,(unsigned)value);
    Text(col,row,buffer,colour,background);
}

/**
 * @brief      Fill the grid with the debugger screen.
 */
void DBGDrawScreen(void) {
    for (int row = 0;row < GRID_HEIGHT;row++) {
        workShift[row] = 0;
        for (int col = 0;col < GRID_WIDTH;col++) {
            work[row][col].character = ' ';
            work[row][col].colours = DBG_BACKGROUND;
        }
    }

    char buffer[48];
    uint16_t a = dbg.codeAddress;                                                   // Disassembly
    for (int row = 0;row < CODE_LINES;row++) {
        bool isPC = (a == cpu4510.pc);
        Hex(0,row,a,4,isPC ? DBG_HIGHLIGHT : DBG_ADDRESS,(a == dbg.breakpoint) ? DBG_BREAKPOINT : DBG_BACKGROUND);
        int size = DBGDisassemble(a,buffer);
        buffer[16] = '\0';                                                         // Longer than any there is.
        Text(5,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_DATA,DBG_BACKGROUND);
        a += size;
    }

    struct { const char *name;uint32_t value;int digits; } regs[] = {               // Registers
        { "A",cpu4510.a,2 },{ "X",cpu4510.x,2 },{ "Y",cpu4510.y,2 },{ "Z",cpu4510.z,2 },
        { "B",cpu4510.b,2 },{ "SP",(cpu4510.sph << 8) | cpu4510.s,4 },{ "PC",cpu4510.pc,4 },
        { "P",cpu4510.p,2 },{ "CY",(uint32_t)(cpu4510.totalCycles - cpu4510.frameStart),8 }
    };
    int count = sizeof(regs)/sizeof(regs[0]);
    for (int i = 0;i < count;i++) {
        Text(23,i,regs[i].name,DBG_ADDRESS,DBG_BACKGROUND);
        Hex(26,i,regs[i].value,regs[i].digits,DBG_DATA,DBG_BACKGROUND);
    }
    Text(23,count,"BP",DBG_ADDRESS,DBG_BACKGROUND);                                 // The breakpoint, if there is one.
    if (dbg.breakpoint >= 0) Hex(26,count,dbg.breakpoint,4,DBG_DATA,DBG_BACKGROUND);
    else Text(26,count,"----",DBG_DATA,DBG_BACKGROUND);

    static const char *flags[8] = { "N","V","E","B","D","I","Z","C" };             // Flags, 0 or 1
    for (int i = 0;i < 8;i++) {
        Text(36,i,flags[i],DBG_ADDRESS,DBG_BACKGROUND);
        Text(38,i,(cpu4510.p & (0x80 >> i)) ? "1" : "0",DBG_DATA,DBG_BACKGROUND);
    }
    if (cpu4510.mapInhibit) Text(36,9,"MAP",DBG_HIGHLIGHT,DBG_BACKGROUND);          // Interrupts held off until EOM.

    for (int half = 0;half < 2;half++) {                                            // The mapping, from MAP's A X (lower)
        uint8_t low = cpu4510.map[half * 2],high = cpu4510.map[half * 2 + 1];       // and Y Z (upper) : offset, block mask.
        Text(23,11 + half,half ? "MH" : "ML",DBG_ADDRESS,DBG_BACKGROUND);
        Hex(26,11 + half,((high & 15) << 16) | (low << 8),5,DBG_DATA,DBG_BACKGROUND);
        char mask[5];
        for (int i = 0;i < 4;i++) mask[i] = (high & (0x80 >> i)) ? '1' : '0';
        mask[4] = '\0';
        Text(32,11 + half,mask,DBG_DATA,DBG_BACKGROUND);
    }

    a = dbg.dataAddress;                                                            // Memory, centred.
    for (int row = CODE_LINES+1;row < CODE_LINES+1+MEMORY_LINES;row++) {
        workShift[row + TOP_MARGIN] = (GRID_WIDTH - 2 * LEFT_MARGIN - MEMORY_WIDTH) * CELL_WIDTH / 2;
        Hex(0,row,a,4,DBG_ADDRESS,DBG_BACKGROUND);
        for (int col = 0;col < 8;col++) {
            uint8_t c = CPUPeek(a);
            Hex(5+col*3,row,c,2,DBG_DATA,DBG_BACKGROUND);
            char ch[2] = { (char)((c >= 0x20 && c < 0x7F) ? c : '.'),'\0' };
            Text(30+col,row,ch,DBG_DATA,DBG_BACKGROUND);
            a++;
        }
    }

    for (int row = 0;row < GRID_HEIGHT;row++) {                                     // Copy the changes to the screen.
        dbgRowShift[row] = workShift[row];
        for (int col = 0;col < GRID_WIDTH;col++) {
            if (work[row][col].character != dbgGrid[row][col].character ||
                        work[row][col].colours != dbgGrid[row][col].colours) dbgGrid[row][col] = work[row][col];
        }
    }
}
