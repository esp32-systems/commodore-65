// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_disassemble.c
//      Purpose :   4510 disassembler.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      The mnemonics and addressing modes are from xemu's tables (cpu65ce02_disasm_tables.c),
//      by LGB (Gabor Lenart), GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"

static const struct { const char *name;uint8_t mode; } opcodes[256] = {
    { "brk",CPU_AM_IMP }, { "ora",CPU_AM_ZPXI }, { "cle",CPU_AM_IMP }, { "see",CPU_AM_IMP }, { "tsb",CPU_AM_ZP }, { "ora",CPU_AM_ZP }, { "asl",CPU_AM_ZP }, { "rmb0",CPU_AM_ZP },
    { "php",CPU_AM_IMP }, { "ora",CPU_AM_IMM }, { "asl",CPU_AM_ACC }, { "tsy",CPU_AM_IMP }, { "tsb",CPU_AM_ABS }, { "ora",CPU_AM_ABS }, { "asl",CPU_AM_ABS }, { "bbr0",CPU_AM_ZPREL },
    { "bpl",CPU_AM_REL }, { "ora",CPU_AM_ZPIY }, { "ora",CPU_AM_ZPIZ }, { "bpl",CPU_AM_RELW }, { "trb",CPU_AM_ZP }, { "ora",CPU_AM_ZPX }, { "asl",CPU_AM_ZPX }, { "rmb1",CPU_AM_ZP },
    { "clc",CPU_AM_IMP }, { "ora",CPU_AM_ABSY }, { "inc",CPU_AM_ACC }, { "inz",CPU_AM_IMP }, { "trb",CPU_AM_ABS }, { "ora",CPU_AM_ABSX }, { "asl",CPU_AM_ABSX }, { "bbr1",CPU_AM_ZPREL },
    { "jsr",CPU_AM_ABS }, { "and",CPU_AM_ZPXI }, { "jsr",CPU_AM_IND }, { "jsr",CPU_AM_INDX }, { "bit",CPU_AM_ZP }, { "and",CPU_AM_ZP }, { "rol",CPU_AM_ZP }, { "rmb2",CPU_AM_ZP },
    { "plp",CPU_AM_IMP }, { "and",CPU_AM_IMM }, { "rol",CPU_AM_ACC }, { "tys",CPU_AM_IMP }, { "bit",CPU_AM_ABS }, { "and",CPU_AM_ABS }, { "rol",CPU_AM_ABS }, { "bbr2",CPU_AM_ZPREL },
    { "bmi",CPU_AM_REL }, { "and",CPU_AM_ZPIY }, { "and",CPU_AM_ZPIZ }, { "bmi",CPU_AM_RELW }, { "bit",CPU_AM_ZPX }, { "and",CPU_AM_ZPX }, { "rol",CPU_AM_ZPX }, { "rmb3",CPU_AM_ZP },
    { "sec",CPU_AM_IMP }, { "and",CPU_AM_ABSY }, { "dec",CPU_AM_ACC }, { "dez",CPU_AM_IMP }, { "bit",CPU_AM_ABSX }, { "and",CPU_AM_ABSX }, { "rol",CPU_AM_ABSX }, { "bbr3",CPU_AM_ZPREL },
    { "rti",CPU_AM_IMP }, { "eor",CPU_AM_ZPXI }, { "neg",CPU_AM_ACC }, { "asr",CPU_AM_ACC }, { "asr",CPU_AM_ZP }, { "eor",CPU_AM_ZP }, { "lsr",CPU_AM_ZP }, { "rmb4",CPU_AM_ZP },
    { "pha",CPU_AM_IMP }, { "eor",CPU_AM_IMM }, { "lsr",CPU_AM_ACC }, { "taz",CPU_AM_IMP }, { "jmp",CPU_AM_ABS }, { "eor",CPU_AM_ABS }, { "lsr",CPU_AM_ABS }, { "bbr4",CPU_AM_ZPREL },
    { "bvc",CPU_AM_REL }, { "eor",CPU_AM_ZPIY }, { "eor",CPU_AM_ZPIZ }, { "bvc",CPU_AM_RELW }, { "asr",CPU_AM_ZPX }, { "eor",CPU_AM_ZPX }, { "lsr",CPU_AM_ZPX }, { "rmb5",CPU_AM_ZP },
    { "cli",CPU_AM_IMP }, { "eor",CPU_AM_ABSY }, { "phy",CPU_AM_IMP }, { "tab",CPU_AM_IMP }, { "map",CPU_AM_IMP }, { "eor",CPU_AM_ABSX }, { "lsr",CPU_AM_ABSX }, { "bbr5",CPU_AM_ZPREL },
    { "rts",CPU_AM_IMP }, { "adc",CPU_AM_ZPXI }, { "rts",CPU_AM_IMM }, { "bsr",CPU_AM_RELW }, { "stz",CPU_AM_ZP }, { "adc",CPU_AM_ZP }, { "ror",CPU_AM_ZP }, { "rmb6",CPU_AM_ZP },
    { "pla",CPU_AM_IMP }, { "adc",CPU_AM_IMM }, { "ror",CPU_AM_ACC }, { "tza",CPU_AM_IMP }, { "jmp",CPU_AM_IND }, { "adc",CPU_AM_ABS }, { "ror",CPU_AM_ABS }, { "bbr6",CPU_AM_ZPREL },
    { "bvs",CPU_AM_REL }, { "adc",CPU_AM_ZPIY }, { "adc",CPU_AM_ZPIZ }, { "bvs",CPU_AM_RELW }, { "stz",CPU_AM_ZPX }, { "adc",CPU_AM_ZPX }, { "ror",CPU_AM_ZPX }, { "rmb7",CPU_AM_ZP },
    { "sei",CPU_AM_IMP }, { "adc",CPU_AM_ABSY }, { "ply",CPU_AM_IMP }, { "tba",CPU_AM_IMP }, { "jmp",CPU_AM_INDX }, { "adc",CPU_AM_ABSX }, { "ror",CPU_AM_ABSX }, { "bbr7",CPU_AM_ZPREL },
    { "bra",CPU_AM_REL }, { "sta",CPU_AM_ZPXI }, { "sta",CPU_AM_SPIY }, { "bra",CPU_AM_RELW }, { "sty",CPU_AM_ZP }, { "sta",CPU_AM_ZP }, { "stx",CPU_AM_ZP }, { "smb0",CPU_AM_ZP },
    { "dey",CPU_AM_IMP }, { "bit",CPU_AM_IMM }, { "txa",CPU_AM_IMP }, { "sty",CPU_AM_ABSX }, { "sty",CPU_AM_ABS }, { "sta",CPU_AM_ABS }, { "stx",CPU_AM_ABS }, { "bbs0",CPU_AM_ZPREL },
    { "bcc",CPU_AM_REL }, { "sta",CPU_AM_ZPIY }, { "sta",CPU_AM_ZPIZ }, { "bcc",CPU_AM_RELW }, { "sty",CPU_AM_ZPX }, { "sta",CPU_AM_ZPX }, { "stx",CPU_AM_ZPY }, { "smb1",CPU_AM_ZP },
    { "tya",CPU_AM_IMP }, { "sta",CPU_AM_ABSY }, { "txs",CPU_AM_IMP }, { "stx",CPU_AM_ABSY }, { "stz",CPU_AM_ABS }, { "sta",CPU_AM_ABSX }, { "stz",CPU_AM_ABSX }, { "bbs1",CPU_AM_ZPREL },
    { "ldy",CPU_AM_IMM }, { "lda",CPU_AM_ZPXI }, { "ldx",CPU_AM_IMM }, { "ldz",CPU_AM_IMM }, { "ldy",CPU_AM_ZP }, { "lda",CPU_AM_ZP }, { "ldx",CPU_AM_ZP }, { "smb2",CPU_AM_ZP },
    { "tay",CPU_AM_IMP }, { "lda",CPU_AM_IMM }, { "tax",CPU_AM_IMP }, { "ldz",CPU_AM_ABS }, { "ldy",CPU_AM_ABS }, { "lda",CPU_AM_ABS }, { "ldx",CPU_AM_ABS }, { "bbs2",CPU_AM_ZPREL },
    { "bcs",CPU_AM_REL }, { "lda",CPU_AM_ZPIY }, { "lda",CPU_AM_ZPIZ }, { "bcs",CPU_AM_RELW }, { "ldy",CPU_AM_ZPX }, { "lda",CPU_AM_ZPX }, { "ldx",CPU_AM_ZPY }, { "smb3",CPU_AM_ZP },
    { "clv",CPU_AM_IMP }, { "lda",CPU_AM_ABSY }, { "tsx",CPU_AM_IMP }, { "ldz",CPU_AM_ABSX }, { "ldy",CPU_AM_ABSX }, { "lda",CPU_AM_ABSX }, { "ldx",CPU_AM_ABSY }, { "bbs3",CPU_AM_ZPREL },
    { "cpy",CPU_AM_IMM }, { "cmp",CPU_AM_ZPXI }, { "cpz",CPU_AM_IMM }, { "dew",CPU_AM_ZP }, { "cpy",CPU_AM_ZP }, { "cmp",CPU_AM_ZP }, { "dec",CPU_AM_ZP }, { "smb4",CPU_AM_ZP },
    { "iny",CPU_AM_IMP }, { "cmp",CPU_AM_IMM }, { "dex",CPU_AM_IMP }, { "asw",CPU_AM_ABS }, { "cpy",CPU_AM_ABS }, { "cmp",CPU_AM_ABS }, { "dec",CPU_AM_ABS }, { "bbs4",CPU_AM_ZPREL },
    { "bne",CPU_AM_REL }, { "cmp",CPU_AM_ZPIY }, { "cmp",CPU_AM_ZPIZ }, { "bne",CPU_AM_RELW }, { "cpz",CPU_AM_ZP }, { "cmp",CPU_AM_ZPX }, { "dec",CPU_AM_ZPX }, { "smb5",CPU_AM_ZP },
    { "cld",CPU_AM_IMP }, { "cmp",CPU_AM_ABSY }, { "phx",CPU_AM_IMP }, { "phz",CPU_AM_IMP }, { "cpz",CPU_AM_ABS }, { "cmp",CPU_AM_ABSX }, { "dec",CPU_AM_ABSX }, { "bbs5",CPU_AM_ZPREL },
    { "cpx",CPU_AM_IMM }, { "sbc",CPU_AM_ZPXI }, { "lda",CPU_AM_SPIY }, { "inw",CPU_AM_ZP }, { "cpx",CPU_AM_ZP }, { "sbc",CPU_AM_ZP }, { "inc",CPU_AM_ZP }, { "smb6",CPU_AM_ZP },
    { "inx",CPU_AM_IMP }, { "sbc",CPU_AM_IMM }, { "eom",CPU_AM_IMP }, { "row",CPU_AM_ABS }, { "cpx",CPU_AM_ABS }, { "sbc",CPU_AM_ABS }, { "inc",CPU_AM_ABS }, { "bbs6",CPU_AM_ZPREL },
    { "beq",CPU_AM_REL }, { "sbc",CPU_AM_ZPIY }, { "sbc",CPU_AM_ZPIZ }, { "beq",CPU_AM_RELW }, { "phw",CPU_AM_IMMW }, { "sbc",CPU_AM_ZPX }, { "inc",CPU_AM_ZPX }, { "smb7",CPU_AM_ZP },
    { "sed",CPU_AM_IMP }, { "sbc",CPU_AM_ABSY }, { "plx",CPU_AM_IMP }, { "plz",CPU_AM_IMP }, { "phw",CPU_AM_ABS }, { "sbc",CPU_AM_ABSX }, { "inc",CPU_AM_ABSX }, { "bbs7",CPU_AM_ZPREL },
};

static const uint8_t modeSize[] = {                                                 // Operand bytes, by addressing mode.
    0,0,1,2,1,1,1,2,2,2,2,2,1,1,1,1,1,2,2
};

static int _Disassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer,const char *name,int mode) {
    unsigned b1 = read((uint16_t)(address+1)),b2 = read((uint16_t)(address+2));
    unsigned word = b1 | (b2 << 8);
    switch (mode) {
        case CPU_AM_IMP:    sprintf(buffer,"%s",name);break;
        case CPU_AM_ACC:    sprintf(buffer,"%s A",name);break;
        case CPU_AM_IMM:    sprintf(buffer,"%s #$%02X",name,b1);break;
        case CPU_AM_IMMW:   sprintf(buffer,"%s #$%04X",name,word);break;
        case CPU_AM_ZP:     sprintf(buffer,"%s $%02X",name,b1);break;
        case CPU_AM_ZPX:    sprintf(buffer,"%s $%02X,X",name,b1);break;
        case CPU_AM_ZPY:    sprintf(buffer,"%s $%02X,Y",name,b1);break;
        case CPU_AM_ABS:    sprintf(buffer,"%s $%04X",name,word);break;
        case CPU_AM_ABSX:   sprintf(buffer,"%s $%04X,X",name,word);break;
        case CPU_AM_ABSY:   sprintf(buffer,"%s $%04X,Y",name,word);break;
        case CPU_AM_IND:    sprintf(buffer,"%s ($%04X)",name,word);break;
        case CPU_AM_INDX:   sprintf(buffer,"%s ($%04X,X)",name,word);break;
        case CPU_AM_ZPXI:   sprintf(buffer,"%s ($%02X,X)",name,b1);break;
        case CPU_AM_ZPIY:   sprintf(buffer,"%s ($%02X),Y",name,b1);break;
        case CPU_AM_ZPIZ:   sprintf(buffer,"%s ($%02X),Z",name,b1);break;
        case CPU_AM_SPIY:   sprintf(buffer,"%s ($%02X,SP),Y",name,b1);break;
        case CPU_AM_REL:    sprintf(buffer,"%s $%04X",name,(unsigned)((address + 2 + (int8_t)b1) & 0xFFFF));break;
        case CPU_AM_RELW:   sprintf(buffer,"%s $%04X",name,(unsigned)((address + 2 + (int16_t)word) & 0xFFFF));break;
        case CPU_AM_ZPREL:  sprintf(buffer,"%s $%02X,$%04X",name,b1,(unsigned)((address + 3 + (int8_t)b2) & 0xFFFF));break;
    }
    return 1 + modeSize[mode];
}

/**
 * @brief      Disassemble one instruction. Mnemonics are in lower case, registers in upper
 *             case, and relative operands are shown as the address they go to.
 *
 * @param[in]  address  Where it is
 * @param[in]  read     Reads memory (with no side effects)
 * @param      buffer   The text (at least 24 characters)
 *
 * @return     The instruction's length, in bytes.
 */
int CPUDisassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer) {
    uint8_t op = read(address);
    return _Disassemble(address,read,buffer,opcodes[op].name,opcodes[op].mode);
}
