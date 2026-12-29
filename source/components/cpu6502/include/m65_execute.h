// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      m65_execute.h
//      Purpose :   NMOS 6502 emulation core, with the undocumented instructions.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is partly from xemu, by LGB (Gabor Lenart), https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
//      Made from commander-x16's c02_execute.h, for speed, with the instructions of c65-emulator's
//      cpu6510_execute.h, which this replaced. A machine's file includes it, after defining :
//
//          M65_CPU                         Its state, a M65STATE variable
//          M65_NAME(n)                     The functions' names : M65_NAME(Reset), M65_NAME(Execute)
//          M65_READ(address,left)          Read (address is uint16_t)
//          M65_WRITE(address,data,left)    Write
//          M65_FETCH(address)              Read an instruction's byte
//          M65_FETCH16(address)            (Optional) two of them, quicker
//          M65_FETCH_CHIP(address,cycles)  (Optional) M65_FETCH gives $02 for I/O. This is the instruction
//                                          really there, or $02 if it isn't I/O. M65_FETCH gives the rest of it
//          M65_WRITE_RMW(a,old,new,left)   (Optional) INC and so on, which write twice. I/O needs both
//          M65_WRITE_INDEXED(a,b,data,left) (Optional) STA a,X and so on, whose address was b before the index was added.
//                                          They read first, before any carry. I/O needs that
//
//      left is the cycles that will be left, of those asked for, after this instruction : I/O needs
//      the time. While it runs the registers are held in locals, so those must not use M65_CPU's.
//
//      It can be included more than once, in different files, for more than one CPU.
//

#include "cpu6502.h"

#ifndef M65_FETCH16
#define M65_FETCH16(ad)     ((uint32_t)M65_FETCH(ad) | ((uint32_t)M65_FETCH((uint16_t)((ad) + 1)) << 8))
#endif
#ifndef M65_WRITE_RMW
#define M65_WRITE_RMW(ad,o,d,left) M65_WRITE(ad,d,left)
#endif
#ifndef M65_WRITE_INDEXED
#define M65_WRITE_INDEXED(ad,b,d,left) M65_WRITE(ad,d,left)
#endif
#ifndef KEEPINRAM
#define KEEPINRAM(f)        f
#endif

#define UNSTABLE        (0xEE)                                                      // ANE and LXA's constant

#define LEFT            (cycles - (int)opCycles)
#define RD(ad)          ((uint32_t)M65_READ((uint16_t)(ad),LEFT))
#define WR(ad,d)        M65_WRITE((uint16_t)(ad),(uint8_t)(d),LEFT)
#define WRX(ad,d)       M65_WRITE_INDEXED((uint16_t)(ad),(uint16_t)b,(uint8_t)(d),LEFT)
#define FETCH(ad)       ((uint32_t)M65_FETCH((uint16_t)(ad)))
#define FETCH16(ad)     ((uint32_t)M65_FETCH16((uint16_t)(ad)))
#define RD16(ad)        ({ const uint32_t _ad = (ad); const uint32_t _low = RD(_ad); _low | (RD(_ad + 1) << 8); })
#define RD16ZP(z)       (RD(z) | (RD(((z) + 1) & 0xFF) << 8))

/**
 * @brief      Reset : interrupts masked, the PC from the vector at $FFFC.
 */
void M65_NAME(Reset)(void) {
    const int cycles __attribute__((unused)) = 0;const int opCycles __attribute__((unused)) = 0;
    M65_CPU.a = M65_CPU.x = M65_CPU.y = 0;
    M65_CPU.s = 0xFD;
    M65_CPU.p = M65_P_U | M65_P_I;
    M65_CPU.lines &= M65_LINE_BREAK;M65_CPU.held = false;
    M65_CPU.jammed = false;
    M65_CPU.pc = RD16(0xFFFC);
}

//
//      A masked IRQ is taken out of lines, so that waiting for one costs nothing, and put back by
//      whatever might unmask it. CLI and PLP let one more instruction run first, RTI doesn't.
//
#define UNHOLD(also)    { if (__builtin_expect(M65_CPU.held,0)) { M65_CPU.held = false;M65_CPU.lines |= M65_LINE_IRQ | (also); } }
//
//      Flags held separately : N is bit 7 of fN, Z is set if fZ is zero, the others 0 or 1.
//
#define GETP()          ((fN & 0x80) | (fV << 6) | M65_P_U | (fD << 3) | (fI << 2) | ((fZ == 0) << 1) | fC)
#define SETP(n)         { uint32_t _p = (n); fN = _p; fV = (_p >> 6) & 1; fD = (_p >> 3) & 1; \
                          fI = (_p >> 2) & 1; fZ = !(_p & M65_P_Z); fC = _p & 1; }
#define NZ(n)           { fN = fZ = (n); }
//
//      Addressing modes : set ea, step the PC. The indexed reads add a cycle if they cross a page. b is
//      the address before the index, for the unstable stores.
//
#define PAGE            opCycles += ((b ^ ea) >> 8) & 1
#define EA_ZP           { ea = FETCH(pc);pc++; }
#define EA_ZPX          { ea = (FETCH(pc) + x) & 0xFF;pc++; }
#define EA_ZPY          { ea = (FETCH(pc) + y) & 0xFF;pc++; }
#define EA_ABS          { ea = FETCH16(pc);pc += 2; }
#define EA_ABSXW        { b = FETCH16(pc);pc += 2;ea = (b + x) & 0xFFFF; }
#define EA_ABSYW        { b = FETCH16(pc);pc += 2;ea = (b + y) & 0xFFFF; }
#define EA_ABSX         { EA_ABSXW;PAGE; }
#define EA_ABSY         { EA_ABSYW;PAGE; }
#define EA_ZPXI         { uint32_t _z = (FETCH(pc) + x) & 0xFF;pc++;ea = RD16ZP(_z); }
#define EA_ZPIYW        { uint32_t _z = FETCH(pc);pc++;b = RD16ZP(_z);ea = (b + y) & 0xFFFF; }
#define EA_ZPIY         { EA_ZPIYW;PAGE; }

#define PUSH(n)         { WR(0x100 | s,(n));s = (s - 1) & 0xFF; }
#define POP(r)          { s = (s + 1) & 0xFF;r = RD(0x100 | s); }
#define PUSHW(n)        { uint32_t _w = (n);PUSH(_w >> 8);PUSH(_w & 0xFF); }
#define POPW(r)         { uint32_t _l,_h;POP(_l);POP(_h);r = _l | (_h << 8); }

#define BRANCH(cond) {                                                                                      \
    if (cond) {                                                                                             \
        uint32_t _t = (pc + 1 + (int8_t)FETCH(pc)) & 0xFFFF;                                                \
        opCycles += 1 + ((((pc + 1) ^ _t) >> 8) & 1);                                                       \
        pc = _t;                                                                                            \
    } else pc++;                                                                                            \
}
//
//      Arithmetic, on m. In decimal mode ADC's N and V are from part way through and its Z is binary's,
//      as all of SBC's flags are.
//
#define ADC {                                                                                               \
    uint32_t _t = a + m + fC;                                                                               \
    if (__builtin_expect(fD,0)) {                                                                           \
        fZ = _t & 0xFF;                                                                                     \
        uint32_t _l = (a & 0x0F) + (m & 0x0F) + fC;                                                         \
        if (_l > 9) _l = ((_l + 6) & 0x0F) + 0x10;                                                          \
        _t = (a & 0xF0) + (m & 0xF0) + _l;                                                                  \
        fN = _t;fV = ((~(a ^ m) & (a ^ _t)) >> 7) & 1;                                                      \
        if (_t >= 0xA0) _t += 0x60;                                                                         \
        fC = _t > 0xFF;                                                                                     \
        a = _t & 0xFF;                                                                                      \
    } else {                                                                                                \
        fC = _t >> 8;                                                                                       \
        fV = (((a ^ _t) & (m ^ _t)) >> 7) & 1;                                                              \
        a = _t & 0xFF;NZ(a);                                                                                \
    }                                                                                                       \
}
#define SBC {                                                                                               \
    const uint32_t _b = fC ^ 1;const uint32_t _t = a - m - _b;const uint32_t _a = a;                                                \
    fV = (((a ^ m) & (a ^ _t)) >> 7) & 1;                                                                   \
    fC = _t < 0x100;                                                                                        \
    a = _t & 0xFF;NZ(a);                                                                                    \
    if (__builtin_expect(fD,0)) {                                                                           \
        int _l = (int)(_a & 0x0F) - (int)(m & 0x0F) - (int)_b;                                              \
        int _h = (int)(_a & 0xF0) - (int)(m & 0xF0);                                                        \
        if (_l < 0) _l = ((_l - 6) & 0x0F) - 0x10;                                                          \
        _h += _l;                                                                                           \
        if (_h < 0) _h -= 0x60;                                                                             \
        a = _h & 0xFF;                                                                                      \
    }                                                                                                       \
}
#define ORA             { a |= m;NZ(a); }
#define AND             { a &= m;NZ(a); }
#define EOR             { a ^= m;NZ(a); }
#define LDA             { a = m;NZ(a); }
#define LAX             { a = x = m;NZ(a); }
#define CMP(r)          { uint32_t _t = (r) - m;fC = _t < 0x100;NZ(_t & 0xFF); }
#define BIT             { fV = (m >> 6) & 1;fN = m;fZ = a & m; }
#define ASL             { fC = m >> 7;m = (m << 1) & 0xFF;NZ(m); }
#define ROL             { m = (m << 1) | fC;fC = m >> 8;m &= 0xFF;NZ(m); }
#define LSR             { fC = m & 1;m >>= 1;NZ(m); }
#define ROR             { m |= fC << 8;fC = m & 1;m >>= 1;NZ(m); }
#define INC             { m = (m + 1) & 0xFF;NZ(m); }
#define DEC             { m = (m - 1) & 0xFF;NZ(m); }

#define READ(mode,OP)   { mode;m = RD(ea);OP; }
#define IMM(OP)         { m = FETCH(pc);pc++;OP; }
#define MODIFY(mode,OP) { mode;m = RD(ea);o = m;OP;M65_WRITE_RMW((uint16_t)ea,(uint8_t)o,(uint8_t)m,LEFT); }

#define ALU_GROUP(n,OP)                                                                                     \
    case n+0x01: READ(EA_ZPXI,OP);break;                                                                    \
    case n+0x05: READ(EA_ZP,OP);break;                                                                      \
    case n+0x09: IMM(OP);break;                                                                             \
    case n+0x0D: READ(EA_ABS,OP);break;                                                                     \
    case n+0x11: READ(EA_ZPIY,OP);break;                                                                    \
    case n+0x15: READ(EA_ZPX,OP);break;                                                                     \
    case n+0x19: READ(EA_ABSY,OP);break;                                                                    \
    case n+0x1D: READ(EA_ABSX,OP);break;

#define MODIFY_GROUP(n,OP)                                                                                  \
    case n+0x06: MODIFY(EA_ZP,OP);break;                                                                    \
    case n+0x0E: MODIFY(EA_ABS,OP);break;                                                                   \
    case n+0x16: MODIFY(EA_ZPX,OP);break;                                                                   \
    case n+0x1E: MODIFY(EA_ABSXW,OP);break;
//
//      Undocumented : a shift (or INC or DEC), then an operation on A.
//
#define BOTH_GROUP(n,OP,THEN)                                                                               \
    case n+0x03: MODIFY(EA_ZPXI,OP);THEN;break;                                                             \
    case n+0x07: MODIFY(EA_ZP,OP);THEN;break;                                                               \
    case n+0x0F: MODIFY(EA_ABS,OP);THEN;break;                                                              \
    case n+0x13: MODIFY(EA_ZPIYW,OP);THEN;break;                                                            \
    case n+0x17: MODIFY(EA_ZPX,OP);THEN;break;                                                              \
    case n+0x1B: MODIFY(EA_ABSYW,OP);THEN;break;                                                            \
    case n+0x1F: MODIFY(EA_ABSXW,OP);THEN;break;
//
//      The unstable stores : the value is ANDed with the address's high byte plus one, and if the index
//      crosses a page, that is the high byte it goes to.
//
#define UNSTABLE_STORE(mode,value) {                                                                        \
    mode;m = (value) & ((b >> 8) + 1) & 0xFF;                                                               \
    if ((b ^ ea) & 0xFF00) ea = (ea & 0xFF) | (m << 8);                                                     \
    WR(ea,m);                                                                                               \
}
#define ARR {                                                                                               \
    const uint32_t _t = a & m;                                                                              \
    a = (_t >> 1) | (fC << 7);NZ(a);                                                                        \
    if (fD) {                                                                                               \
        fV = ((_t ^ a) >> 6) & 1;                                                                           \
        if ((_t & 0x0F) + (_t & 0x01) > 5) a = (a & 0xF0) | ((a + 6) & 0x0F);                               \
        fC = (_t & 0xF0) + (_t & 0x10) > 0x50;                                                              \
        if (fC) a = (a + 0x60) & 0xFF;                                                                      \
    } else { fC = (a >> 6) & 1;fV = ((a >> 6) ^ (a >> 5)) & 1; }                                            \
}
#define INTERRUPT(vector) {                                                                                 \
    opCycles = 7;                                                                                           \
    PUSHW(pc);PUSH(GETP());                                                                                 \
    fI = 1;                                                                                                 \
    pc = RD16(vector);                                                                                      \
    cycles -= 7;                                                                                            \
}

/**
 * @brief      Run the CPU, until at least the given number of cycles have passed, or M65Stop() is
 *             called. Interrupt lines are checked before each instruction.
 *
 * @return     The cycles actually run.
 */
__attribute__((optimize("jump-tables","tree-switch-conversion"))) KEEPINRAM(int M65_NAME(Execute)(int cycles)) {
    const int requested = cycles;
    uint32_t a = M65_CPU.a,x = M65_CPU.x,y = M65_CPU.y,s = M65_CPU.s;
    uint32_t pc = M65_CPU.pc;
    uint32_t fN,fZ,fV,fD,fI,fC;
    SETP(M65_CPU.p);
    uint32_t op = 0,ea,b,m,o,opCycles = 0;

    if (M65_CPU.jammed) { M65_CPU.totalCycles += cycles;return cycles; }
    M65_CPU.lines &= ~M65_LINE_STOP;
    UNHOLD(0);                                                                      // (Its flags may have been changed.)
    do {
        if (__builtin_expect(M65_CPU.lines != 0,0)) {
            if (M65_CPU.lines & M65_LINE_SO) { M65_CPU.lines &= ~M65_LINE_SO;fV = 1; }
            if (M65_CPU.lines & M65_LINE_STOP) { M65_CPU.lines &= ~M65_LINE_STOP;break; }
            if ((M65_CPU.lines & M65_LINE_BREAK) && ((int32_t)pc == M65_CPU.breakAddress[0] || (int32_t)pc == M65_CPU.breakAddress[1])) {
                M65_CPU.breakHit = true;break;                                      // The debugger's : before running it.
            }
            if (M65_CPU.lines & M65_LINE_LATE) {
                M65_CPU.lines &= ~M65_LINE_LATE;
                if (!fI) { INTERRUPT(0xFFFE);op = 0;continue; }
            }
            const bool wasClear = (M65_CPU.lines & M65_LINE_SEI) != 0;
            M65_CPU.lines &= ~M65_LINE_SEI;
            if (M65_CPU.lines & M65_LINE_NEW) M65_CPU.lines &= ~M65_LINE_NEW;       // One more instruction first
            else if (M65_CPU.lines & M65_LINE_NMI) {                                // NMI, whatever I is.
                M65_CPU.lines &= ~M65_LINE_NMI;
                INTERRUPT(0xFFFA);op = 0x100;
                continue;
            } else if (M65_CPU.lines & M65_LINE_IRQ) {
                if (!fI || wasClear) { INTERRUPT(0xFFFE);op = 0;continue; }
                M65_CPU.held = true;M65_CPU.lines &= ~M65_LINE_IRQ;
            }
        }
        op = FETCH(pc);pc = (pc + 1) & 0xFFFF;
#ifdef M65_FETCH_CHIP
    fetched:
#endif
        opCycles = m65Cycles[op];

        switch (op) {
            ALU_GROUP(0x00,ORA) ALU_GROUP(0x20,AND) ALU_GROUP(0x40,EOR) ALU_GROUP(0x60,ADC)
            ALU_GROUP(0xA0,LDA) ALU_GROUP(0xC0,CMP(a)) ALU_GROUP(0xE0,SBC)
            MODIFY_GROUP(0x00,ASL) MODIFY_GROUP(0x20,ROL) MODIFY_GROUP(0x40,LSR) MODIFY_GROUP(0x60,ROR)
            MODIFY_GROUP(0xC0,DEC) MODIFY_GROUP(0xE0,INC)
            case 0x0A:  m = a;ASL;a = m;break;
            case 0x2A:  m = a;ROL;a = m;break;
            case 0x4A:  m = a;LSR;a = m;break;
            case 0x6A:  m = a;ROR;a = m;break;

            case 0x81:  EA_ZPXI;WR(ea,a);break;                                     // STA
            case 0x85:  EA_ZP;WR(ea,a);break;
            case 0x8D:  EA_ABS;WR(ea,a);break;
            case 0x91:  EA_ZPIYW;WRX(ea,a);break;
            case 0x95:  EA_ZPX;WR(ea,a);break;
            case 0x99:  EA_ABSYW;WRX(ea,a);break;
            case 0x9D:  EA_ABSXW;WRX(ea,a);break;
            case 0x84:  EA_ZP;WR(ea,y);break;                                       // STY
            case 0x8C:  EA_ABS;WR(ea,y);break;
            case 0x94:  EA_ZPX;WR(ea,y);break;
            case 0x86:  EA_ZP;WR(ea,x);break;                                       // STX
            case 0x8E:  EA_ABS;WR(ea,x);break;
            case 0x96:  EA_ZPY;WR(ea,x);break;

            case 0xA2:  IMM(x = m);NZ(x);break;                                     // LDX
            case 0xA6:  READ(EA_ZP,x = m);NZ(x);break;
            case 0xAE:  READ(EA_ABS,x = m);NZ(x);break;
            case 0xB6:  READ(EA_ZPY,x = m);NZ(x);break;
            case 0xBE:  READ(EA_ABSY,x = m);NZ(x);break;
            case 0xA0:  IMM(y = m);NZ(y);break;                                     // LDY
            case 0xA4:  READ(EA_ZP,y = m);NZ(y);break;
            case 0xAC:  READ(EA_ABS,y = m);NZ(y);break;
            case 0xB4:  READ(EA_ZPX,y = m);NZ(y);break;
            case 0xBC:  READ(EA_ABSX,y = m);NZ(y);break;
            case 0xE0:  IMM(CMP(x));break;                                          // CPX
            case 0xE4:  READ(EA_ZP,CMP(x));break;
            case 0xEC:  READ(EA_ABS,CMP(x));break;
            case 0xC0:  IMM(CMP(y));break;                                          // CPY
            case 0xC4:  READ(EA_ZP,CMP(y));break;
            case 0xCC:  READ(EA_ABS,CMP(y));break;
            case 0x24:  READ(EA_ZP,BIT);break;                                      // BIT
            case 0x2C:  READ(EA_ABS,BIT);break;

            case 0xE8:  x = (x + 1) & 0xFF;NZ(x);break;                             // INX
            case 0xCA:  x = (x - 1) & 0xFF;NZ(x);break;                             // DEX
            case 0xC8:  y = (y + 1) & 0xFF;NZ(y);break;                             // INY
            case 0x88:  y = (y - 1) & 0xFF;NZ(y);break;                             // DEY
            case 0xAA:  x = a;NZ(x);break;                                          // TAX
            case 0x8A:  a = x;NZ(a);break;                                          // TXA
            case 0xA8:  y = a;NZ(y);break;                                          // TAY
            case 0x98:  a = y;NZ(a);break;                                          // TYA
            case 0xBA:  x = s;NZ(x);break;                                          // TSX
            case 0x9A:  s = x;break;                                                // TXS
            case 0x18:  fC = 0;break;                                               // CLC
            case 0x38:  fC = 1;break;                                               // SEC
            case 0x58:  if (!fI) op = 0xEA;fI = 0;UNHOLD(0);if (op == 0x58 && (M65_CPU.lines & M65_LINE_IRQ)) M65_CPU.lines |= M65_LINE_NEW;break; // CLI
            case 0x78:  if (!fI) M65_CPU.lines |= M65_LINE_SEI;fI = 1;break;        // SEI
            case 0xD8:  fD = 0;break;                                               // CLD
            case 0xF8:  fD = 1;break;                                               // SED
            case 0xB8:  fV = 0;break;                                               // CLV
            case 0x48:  PUSH(a);break;                                              // PHA
            case 0x68:  POP(a);NZ(a);break;                                         // PLA
            case 0x08:  PUSH(GETP() | M65_P_B);break;                               // PHP
            case 0x28:  POP(m);if (!fI && (m & M65_P_I)) M65_CPU.lines |= M65_LINE_SEI;if (fI && !(m & M65_P_I)) op = 0x58;SETP(m);UNHOLD(0);
                        if (op == 0x58 && (M65_CPU.lines & M65_LINE_IRQ)) M65_CPU.lines |= M65_LINE_NEW;
                        break;                                                      // PLP

            case 0x4C:  pc = FETCH16(pc);break;                                     // JMP
            case 0x6C:  ea = FETCH16(pc);                                           // JMP () : in one page.
                        pc = RD(ea) | (RD((ea & 0xFF00) | ((ea + 1) & 0xFF)) << 8);break;
            case 0x20:  m = FETCH(pc);pc = (pc + 1) & 0xFFFF;                       // JSR (the high byte is read last)
                        PUSHW(pc);pc = m | (FETCH(pc) << 8);break;
            case 0x60:  POPW(m);pc = m + 1;break;                                   // RTS
            case 0x40:  POP(m);SETP(m);POPW(m);pc = m;UNHOLD(0);break;              // RTI
            case 0x00:  PUSHW(pc + 1);PUSH(GETP() | M65_P_B);                       // BRK
                        fI = 1;pc = RD16(0xFFFE);break;

            case 0x10:  BRANCH((fN & 0x80) == 0);break;                             // BPL
            case 0x30:  BRANCH((fN & 0x80) != 0);break;                             // BMI
            case 0x50:  BRANCH(fV == 0);break;                                      // BVC
            case 0x70:  BRANCH(fV != 0);break;                                      // BVS
            case 0x90:  BRANCH(fC == 0);break;                                      // BCC
            case 0xB0:  BRANCH(fC != 0);break;                                      // BCS
            case 0xD0:  BRANCH(fZ != 0);break;                                      // BNE
            case 0xF0:  BRANCH(fZ == 0);break;                                      // BEQ
            //
            //      The undocumented ones
            //
            BOTH_GROUP(0x00,ASL,ORA)                                                // SLO
            BOTH_GROUP(0x20,ROL,AND)                                                // RLA
            BOTH_GROUP(0x40,LSR,EOR)                                                // SRE
            BOTH_GROUP(0x60,ROR,ADC)                                                // RRA
            BOTH_GROUP(0xC0,DEC,CMP(a))                                             // DCP
            BOTH_GROUP(0xE0,INC,SBC)                                                // ISC
            case 0xA3:  READ(EA_ZPXI,LAX);break;                                    // LAX
            case 0xA7:  READ(EA_ZP,LAX);break;
            case 0xAF:  READ(EA_ABS,LAX);break;
            case 0xB3:  READ(EA_ZPIY,LAX);break;
            case 0xB7:  READ(EA_ZPY,LAX);break;
            case 0xBF:  READ(EA_ABSY,LAX);break;
            case 0x83:  EA_ZPXI;WR(ea,a & x);break;                                 // SAX
            case 0x87:  EA_ZP;WR(ea,a & x);break;
            case 0x8F:  EA_ABS;WR(ea,a & x);break;
            case 0x97:  EA_ZPY;WR(ea,a & x);break;
            case 0x0B:
            case 0x2B:  IMM(AND);fC = a >> 7;break;                                 // ANC
            case 0x4B:  IMM(m &= a);LSR;a = m;break;                                // ALR
            case 0x6B:  IMM(ARR);break;                                             // ARR
            case 0xCB:  IMM(o = a & x);CMP(o);x = (o - m) & 0xFF;break;             // SBX
            case 0xEB:  IMM(SBC);break;                                             // SBC
            case 0xBB:  READ(EA_ABSY,m &= s);a = x = s = m;NZ(m);break;             // LAS
            case 0x8B:  IMM(a = (a | UNSTABLE) & x & m);NZ(a);break;                // ANE
            case 0xAB:  IMM(a = x = (a | UNSTABLE) & m);NZ(a);break;                // LXA
            case 0x93:  UNSTABLE_STORE(EA_ZPIYW,a & x);break;                       // SHA
            case 0x9F:  UNSTABLE_STORE(EA_ABSYW,a & x);break;
            case 0x9B:  s = a & x;UNSTABLE_STORE(EA_ABSYW,s);break;                 // TAS
            case 0x9C:  UNSTABLE_STORE(EA_ABSXW,y);break;                           // SHY
            case 0x9E:  UNSTABLE_STORE(EA_ABSYW,x);break;                           // SHX

            case 0xEA: case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA:
                break;                                                              // NOPs, some of which read
            case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2:
            case 0x04: case 0x44: case 0x64:
            case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4:
                pc++;break;
            case 0x0C:
                READ(EA_ABS,{});break;
            case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC:
                READ(EA_ABSX,{});break;
            default:                                                                // JAM : it stops for good.
#ifdef M65_FETCH_CHIP
                if (op == 0x02 && (op = M65_FETCH_CHIP((uint16_t)(pc - 1),cycles)) != 0x02) goto fetched;
#endif
                pc--;M65_CPU.jammed = true;cycles = opCycles;
                break;
        }
        pc &= 0xFFFF;
        cycles -= opCycles;
    } while (cycles > 0);
    M65_CPU.a = a;M65_CPU.x = x;M65_CPU.y = y;M65_CPU.s = s;
    M65_CPU.pc = pc;
    M65_CPU.last = (op == 0) ? M65_LAST_VECTOR : (op == 0x100) ? M65_LAST_NMI : (op == 0x58) ? M65_LAST_CLI : ((op & 0x1F) == 0x10 && opCycles == 3) ? M65_LAST_BRANCH : 0;
    M65_CPU.p = GETP();
    M65_CPU.totalCycles += requested - cycles;
    return requested - cycles;
}

#undef M65_FETCH16
#undef M65_WRITE_RMW
#undef M65_WRITE_INDEXED
#undef M65_FETCH_CHIP
#undef UNSTABLE
#undef LEFT
#undef RD
#undef WR
#undef WRX
#undef FETCH
#undef FETCH16
#undef RD16
#undef RD16ZP
#undef UNHOLD
#undef GETP
#undef SETP
#undef NZ
#undef PAGE
#undef EA_ZP
#undef EA_ZPX
#undef EA_ZPY
#undef EA_ABS
#undef EA_ABSXW
#undef EA_ABSYW
#undef EA_ABSX
#undef EA_ABSY
#undef EA_ZPXI
#undef EA_ZPIYW
#undef EA_ZPIY
#undef PUSH
#undef POP
#undef PUSHW
#undef POPW
#undef BRANCH
#undef ADC
#undef SBC
#undef ORA
#undef AND
#undef EOR
#undef LDA
#undef LAX
#undef CMP
#undef BIT
#undef ASL
#undef ROL
#undef LSR
#undef ROR
#undef INC
#undef DEC
#undef READ
#undef IMM
#undef MODIFY
#undef ALU_GROUP
#undef MODIFY_GROUP
#undef BOTH_GROUP
#undef UNSTABLE_STORE
#undef ARR
#undef INTERRUPT
#undef M65_CPU
#undef M65_NAME
#undef M65_READ
#undef M65_WRITE
#undef M65_FETCH
