// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_io.c
//      Purpose :   The Commodore 65's I/O, $D000-$DFFF.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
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
//      $D000-$D07F     VIC-III             $D600-$D6FF     UART ($D600-$D606), $D607 the
//                                                          keyboard's extra row, $D6FF
//                                                          bit 0 runs flat out, $D6FE
//                                                          counts the frames drawn
//      $D080-$D09F     F011 floppy drive   $D700-$D7FF     DMA controller
//      $D100-$D3FF     palette (red, green, blue)
//      $D400-$D5FF     SIDs ($D400 right,  $D800-$DBFF     colour RAM (the first 1K)
//                      $D440 left)
//
//      and always $DC00 CIA1, $DD00 CIA2 (or, with VIC-III register $30 bit 0, the second
//      1K of the colour RAM, $DC00-$DFFF).
//

#include <string.h>
#include "c65_module_local.h"

uint8_t c65PortD607 = 0xFF;

#define COLOUR_RAM_AT_DC00  (VICRegister(0x30) & 1)

static KEEPINRAM(uint8_t _ReadSID(int addr)) {                                                 // Bit 6 : which SID
    int reg = addr & 31;
    if (reg == 0x19 || reg == 0x1A) return C65MousePot(reg - 0x19);                 // The paddles : the mouse
    return SIDRead(&c65SID[(addr >> 6) & 1],reg);
}

static KEEPINRAM(void _WriteSID(int addr,uint8_t data)) {
    SIDWrite(&c65SID[(addr >> 6) & 1],addr & 31,data);
}

/**
 * @brief      Read I/O.
 *
 * @param[in]  address  The address : the low 12 bits are $D000-$DFFF.
 */
KEEPINRAM(uint8_t C65IORead(uint32_t address)) {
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
            if (addr == 0xA0) return (c65Expansion != NULL) ? 0x70 | c65ExpansionControl : 0xFF;  // The RAM expansion
            return 0xFF;                                                            // controller : bit 7 low if there is one,
                                                                                    // and its bits (the ROM writes back what
                                                                                    // it reads : $7F would turn on the VIC's).
        case 0x04:case 0x05:
            return _ReadSID(addr);
        case 0x06:
            if (addr <= 0x606) return C65UartRead(addr & 7);
            if (addr == 0x6FE) return c65FramesDrawn;                               // The emulator's : frames drawn,
            if (addr == 0x6FF) return 0xFE | (c65FastMode ? 1 : 0);                 // and flat out
            return 0xFF;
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
KEEPINRAM(void C65IOWrite(uint32_t address,uint8_t data)) {
    int addr = address & 0xFFF;
    int page = addr >> 8;
    if (page >= 0x0C) {
        if (COLOUR_RAM_AT_DC00) c65Memory[COLOUR_RAM_IO + addr] = data;
        else if (page == 0x0C) CIAWrite(&c65CIA1,addr,data);
        else if (page == 0x0D) CIAWrite(&c65CIA2,addr,data);
        return;
    }
    if (page >= 0x08) { c65Memory[COLOUR_RAM_IO + addr] = data;return; }
    if (addr >= 0x6F0 && addr <= 0x6F9) { C65DriveTrapRequest(addr & 15);return; }  // The ROM's patches (both modes)
    if (!VICIsNewMode()) {
        if (page < 4) VICWrite(addr & 0x3F,data); else _WriteSID(addr,data);
        return;
    }
    switch (page) {
        case 0x00:
            if (addr < 0x80) VICWrite(addr,data);
            else if (addr < 0xA0) C65FDCWrite(addr & 15,data);
            else if (addr == 0xA0) C65SetExpansionControl(data);                    // The RAM expansion controller
            break;
        case 0x01:case 0x02:case 0x03:
            VICWritePalette(addr - 0x100,data);
            break;
        case 0x04:case 0x05:
            _WriteSID(addr,data);
            break;
        case 0x06:
            if (addr <= 0x606) C65UartWrite(addr & 7,data);
            if (addr == 0x607) c65PortD607 = data;
            if (addr == 0x6FF) { C65SetFast(data & 1);C65SetOnly4510(data & 2); }   // The emulator's : flat out, no 6510
            break;
        case 0x07:
            DMAWrite(addr & 15,data);
            if ((addr & 15) == 0) CPUStopExecution();                               // A job starts : the CPU waits.
            break;
    }
}
