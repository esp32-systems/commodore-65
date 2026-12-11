// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_io.c
//      Purpose :   The Commodore 65's I/O, $D000-$DFFF.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
//      Adapted from xemu's C65 emulator (targets/c65/commodore_65.c), by LGB (Gabor
//      Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Until the VIC-III is unlocked ("new mode") the I/O is the C64's : the VIC-II's
//      registers repeat through $D000-$D3FF, and SIDs fill $D400-$D7FF. Unlocked :
//
//      $D000-$D07F     VIC-III             $D600-$D6FF     UART (not done : $D607 kept)
//      $D080-$D09F     F011 floppy drive   $D700-$D7FF     DMA controller
//      $D100-$D3FF     palette (red, green, blue)
//      $D400-$D5FF     SIDs                $D800-$DBFF     colour RAM (the first 1K)
//
//      and always $DC00 CIA1, $DD00 CIA2 (or, with VIC-III register $30 bit 0, the second
//      1K of the colour RAM, $DC00-$DFFF).
//

#include <string.h>
#include "c65_module_local.h"

uint8_t c65PortD607 = 0xFF;

#define COLOUR_RAM_AT_DC00  (VICRegister(0x30) & 1)

static uint8_t _ReadSID(int addr) {                                                 // (No SIDs yet : the mouse
    return 0xFF;                                                                    // pots read nothing.)
}

static void _WriteSID(int addr,uint8_t data) {
}

/**
 * @brief      Read I/O.
 *
 * @param[in]  address  The address : the low 12 bits are $D000-$DFFF.
 */
uint8_t C65IORead(uint32_t address) {
    int addr = address & 0xFFF;
    int page = addr >> 8;
    if (page >= 0x0C) {                                                             // CIAs, or colour RAM
        if (COLOUR_RAM_AT_DC00) return c65Memory[COLOUR_RAM_IO + addr];
        if (page == 0x0C) return CIARead(&c65CIA1,addr);
        if (page == 0x0D) return CIARead(&c65CIA2,addr);
        return 0xFF;
    }
    if (page >= 0x08) return c65Memory[COLOUR_RAM_IO + addr];                       // Colour RAM
    if (!VICIsNewMode()) {                                                          // C64 I/O
        return (page < 4) ? VICRead(addr & 0x3F) : _ReadSID(addr);
    }
    switch (page) {
        case 0x00:
            if (addr < 0x80) return VICRead(addr);
            if (addr < 0xA0) return C65FDCRead(addr & 15);
            return 0xFF;
        case 0x04:case 0x05:
            return _ReadSID(addr);
        case 0x07:
            return DMARead(addr & 15);
        default:                                                                    // Palette (write only), UART
            return 0xFF;
    }
}

/**
 * @brief      Write I/O.
 *
 * @param[in]  address  The address : the low 12 bits are $D000-$DFFF.
 * @param[in]  data     The value
 */
void C65IOWrite(uint32_t address,uint8_t data) {
    int addr = address & 0xFFF;
    int page = addr >> 8;
    if (page >= 0x0C) {
        if (COLOUR_RAM_AT_DC00) c65Memory[COLOUR_RAM_IO + addr] = data;
        else if (page == 0x0C) CIAWrite(&c65CIA1,addr,data);
        else if (page == 0x0D) CIAWrite(&c65CIA2,addr,data);
        return;
    }
    if (page >= 0x08) { c65Memory[COLOUR_RAM_IO + addr] = data;return; }
    if (!VICIsNewMode()) {
        if (page < 4) VICWrite(addr & 0x3F,data); else _WriteSID(addr,data);
        return;
    }
    switch (page) {
        case 0x00:
            if (addr < 0x80) VICWrite(addr,data);
            else if (addr < 0xA0) C65FDCWrite(addr & 15,data);
            break;
        case 0x01:case 0x02:case 0x03:
            VICWritePalette(addr - 0x100,data);
            break;
        case 0x04:case 0x05:
            _WriteSID(addr,data);
            break;
        case 0x06:
            if (addr == 0x607) c65PortD607 = data;
            break;
        case 0x07:
            DMAWrite(addr & 15,data);
            if ((addr & 15) == 0) CPUStopExecution();                               // A job starts : the CPU waits.
            break;
    }
}

// *******************************************************************************************
//
//          The F011 floppy controller : for now, registers only, and no disk.
//
// *******************************************************************************************

static uint8_t fdcRegisters[16];

void C65FDCReset(void) {
    memset(fdcRegisters,0,sizeof(fdcRegisters));
    fdcRegisters[8] = fdcRegisters[9] = 0xFF;                                       // Clock, step
}

uint8_t C65FDCRead(int reg) {
    if (reg == 2 || reg == 3) return 0;                                             // Status : not busy, no disk
    return fdcRegisters[reg & 15];
}

void C65FDCWrite(int reg,uint8_t data) {
    fdcRegisters[reg & 15] = data;
}
