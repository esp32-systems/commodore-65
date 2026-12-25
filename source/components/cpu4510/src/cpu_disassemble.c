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
