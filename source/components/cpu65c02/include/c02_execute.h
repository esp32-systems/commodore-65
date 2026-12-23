// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c02_execute.h
//      Purpose :   WDC 65C02 CPU emulation core (with the Rockwell bit instructions, WAI
//                  and STP), as in the Commander X16.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Decimal mode follows MAME's m65c02 (N and Z from the result, as the 65C02).
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Like the 4510's cpu_execute.h, this is included by ONE C file of the application,
//      after defining how memory is read and written, so the accesses are compiled inline :
//
//          #define C02_READ(address)       ...     (address is uint16_t, gives uint8_t)
//          #define C02_WRITE(address,data) ...     (address is uint16_t, data is uint8_t)
//          #include "c02_execute.h"
//
//      Optionally C02_FETCH(address), for the instruction bytes (defaults to C02_READ).
//
//      This defines C02Reset() and C02Execute(). The macros must not use c02 : while
//      C02Execute() runs the registers are held in locals.
//

#pragma once

#include "cpu65c02.h"

#ifndef C02_READ
#error "Define C02_READ(address) before including c02_execute.h"
#endif
#ifndef C02_WRITE
#error "Define C02_WRITE(address,data) before including c02_execute.h"
#endif
#ifndef C02_FETCH
#define C02_FETCH(address)  C02_READ(address)
#endif
#ifndef KEEPINRAM
#define KEEPINRAM(f)        f
#endif

static inline __attribute__((always_inline)) uint32_t _C02Read16(uint16_t addr) {
    uint32_t low = C02_READ(addr);
    return low | (C02_READ((uint16_t)(addr+1)) << 8);
}

static inline __attribute__((always_inline)) uint32_t _C02Fetch16(uint16_t addr) {
    uint32_t low = C02_FETCH(addr);
    return low | (C02_FETCH((uint16_t)(addr+1)) << 8);
}

/**
 * @brief      Reset : interrupts masked, decimal off, the PC from the vector at $FFFC.
 */
void C02Reset(void) {
    c02.a = c02.x = c02.y = 0;
    c02.s = 0xFD;
    c02.p = C02_P_U | C02_P_I;
    c02.lines = 0;
    c02.waiting = c02.stopped = false;
    c02.totalCycles = 0;
    c02.pc = _C02Read16(0xFFFC);
}

#define RD(ad)          ((uint32_t)C02_READ((uint16_t)(ad)))
#define WR(ad,d)        C02_WRITE((uint16_t)(ad),(uint8_t)(d))
#define RD16(ad)        _C02Read16((uint16_t)(ad))
#define FETCH(ad)       ((uint32_t)C02_FETCH((uint16_t)(ad)))
#define FETCH16(ad)     _C02Fetch16((uint16_t)(ad))

//
//      Flags held separately : N is bit 7 of fN, Z is set if fZ is zero, the others 0 or 1.
//
#define GETP()          ((fN & 0x80) | (fV << 6) | C02_P_U | (fD << 3) | (fI << 2) | ((fZ == 0) << 1) | fC)
#define SETP(n)         { uint32_t _p = (n); fN = _p; fV = (_p >> 6) & 1; fD = (_p >> 3) & 1; \
                          fI = (_p >> 2) & 1; fZ = !(_p & C02_P_Z); fC = _p & 1; }
#define NZ(n)           { fN = fZ = (n); }

//
//      Addressing modes : set ea, step the PC. The indexed reads add a cycle if they cross
//      a page (PAGE).
//
#define PAGE(b,e)       opCycles += (((b) ^ (e)) >> 8) & 1
#define EA_ZP           { ea = FETCH(pc); pc++; }
#define EA_ZPX          { ea = (FETCH(pc) + x) & 0xFF; pc++; }
#define EA_ZPY          { ea = (FETCH(pc) + y) & 0xFF; pc++; }
#define EA_ABS          { ea = FETCH16(pc); pc += 2; }
#define EA_ABSX         { uint32_t _b = FETCH16(pc); pc += 2; ea = (_b + x) & 0xFFFF; PAGE(_b,ea); }
#define EA_ABSY         { uint32_t _b = FETCH16(pc); pc += 2; ea = (_b + y) & 0xFFFF; PAGE(_b,ea); }
#define EA_ABSXW        { ea = (FETCH16(pc) + x) & 0xFFFF; pc += 2; }                // (writes : no extra)
#define EA_ABSYW        { ea = (FETCH16(pc) + y) & 0xFFFF; pc += 2; }
#define EA_ZPXI         { uint32_t _z = (FETCH(pc) + x) & 0xFF; pc++;                                       \
                          ea = RD(_z) | (RD((_z + 1) & 0xFF) << 8); }
#define EA_ZPI          { uint32_t _z = FETCH(pc); pc++;                                                    \
                          ea = RD(_z) | (RD((_z + 1) & 0xFF) << 8); }
#define EA_ZPIY         { uint32_t _z = FETCH(pc); pc++;                                                    \
                          uint32_t _b = RD(_z) | (RD((_z + 1) & 0xFF) << 8);                                \
                          ea = (_b + y) & 0xFFFF; PAGE(_b,ea); }
#define EA_ZPIYW        { uint32_t _z = FETCH(pc); pc++;                                                    \
                          ea = ((RD(_z) | (RD((_z + 1) & 0xFF) << 8)) + y) & 0xFFFF; }

//
//      The stack, page 1.
//
#define PUSH(n)         { WR(0x100 | s,(n)); s = (s - 1) & 0xFF; }
#define POP(r)          { s = (s + 1) & 0xFF; r = RD(0x100 | s); }
#define PUSHW(n)        { uint32_t _w = (n); PUSH(_w >> 8); PUSH(_w & 0xFF); }
#define POPW(r)         { uint32_t _l,_h; POP(_l); POP(_h); r = _l | (_h << 8); }

//
//      Branches : one more cycle if taken, another if to a different page.
//
#define BRANCH(cond) {                                                                                      \
    if (cond) {                                                                                             \
        uint32_t _t = (pc + 1 + (int8_t)FETCH(pc)) & 0xFFFF;                                                \
        opCycles += 1 + ((((pc + 1) ^ _t) >> 8) & 1);                                                       \
        pc = _t;                                                                                            \
    } else {                                                                                                \
        pc++;                                                                                               \
    }                                                                                                       \
}

//
//      Arithmetic. Decimal as MAME's m65c02 : N and Z from the result, one cycle more.
//
#define ADC(n) {                                                                                            \
    uint32_t _m = (n);                                                                                      \
    if (__builtin_expect(fD,0)) {                                                                           \
        uint32_t _al = (a & 15) + (_m & 15) + fC;                                                           \
        if (_al > 9) _al += 6;                                                                              \
        uint32_t _ah = (a >> 4) + (_m >> 4) + (_al > 15);                                                   \
        fV = ((~(a ^ _m) & (a ^ (_ah << 4)) & 0x80) != 0);                                                  \
        if (_ah > 9) _ah += 6;                                                                              \
        fC = _ah > 15;                                                                                      \
        a = ((_ah << 4) | (_al & 15)) & 0xFF;                                                               \
        opCycles++;                                                                                         \
    } else {                                                                                                \
        uint32_t _t = a + _m + fC;                                                                          \
        fC = _t >> 8;                                                                                       \
        fV = (((a ^ _t) & (_m ^ _t)) >> 7) & 1;                                                             \
        a = _t & 0xFF;                                                                                      \
    }                                                                                                       \
    NZ(a);                                                                                                  \
}

#define SBC(n) {                                                                                            \
    uint32_t _m = (n);                                                                                      \
    if (__builtin_expect(fD,0)) {                                                                           \
        uint32_t _c = fC ^ 1;                                                                               \
        uint32_t _diff = (a - _m - _c) & 0xFFFF;                                                            \
        int32_t _al = (int32_t)(a & 15) - (int32_t)(_m & 15) - (int32_t)_c;                                 \
        if ((int8_t)_al < 0) _al -= 6;                                                                      \
        int32_t _ah = (int32_t)(a >> 4) - (int32_t)(_m >> 4) - ((int8_t)_al < 0);                           \
        if ((int8_t)_ah < 0) _ah -= 6;                                                                      \
        fC = (_diff & 0xFF00) == 0;                                                                         \
        fV = (((a ^ _m) & (a ^ _diff)) >> 7) & 1;                                                           \
        a = (((uint32_t)_ah << 4) | ((uint32_t)_al & 15)) & 0xFF;                                           \
        opCycles++;                                                                                         \
    } else {                                                                                                \
        uint32_t _t = (a - _m - (fC ^ 1)) & 0xFFFF;                                                         \
        fC = (_t < 0x100);                                                                                  \
        fV = (((a ^ _t) & (a ^ _m)) >> 7) & 1;                                                              \
        a = _t & 0xFF;                                                                                      \
    }                                                                                                       \
    NZ(a);                                                                                                  \
}

#define CMP(r,n)        { uint32_t _t = ((r) - (n)) & 0xFFFF; fC = (_t < 0x100); NZ(_t & 0xFF); }
#define BIT(n)          { uint32_t _m = (n); fV = (_m >> 6) & 1; fN = _m; fZ = a & _m; }

#define OP_ASL          { fC = m >> 7; m = (m << 1) & 0xFF; NZ(m); }
#define OP_ROL          { m = (m << 1) | fC; fC = m >> 8; m &= 0xFF; NZ(m); }
#define OP_LSR          { fC = m & 1; m >>= 1; NZ(m); }
#define OP_ROR          { m |= fC << 8; fC = m & 1; m >>= 1; NZ(m); }

#define ALU_GROUP(base,OP)                                                                                  \
    case base+0x01: EA_ZPXI;     m = RD(ea); OP; break;                                                     \
    case base+0x05: EA_ZP;       m = RD(ea); OP; break;                                                     \
    case base+0x09: m = FETCH(pc); pc++;     OP; break;                                                     \
    case base+0x0D: EA_ABS;      m = RD(ea); OP; break;                                                     \
    case base+0x11: EA_ZPIY;     m = RD(ea); OP; break;                                                     \
    case base+0x12: EA_ZPI;      m = RD(ea); OP; break;                                                     \
    case base+0x15: EA_ZPX;      m = RD(ea); OP; break;                                                     \
    case base+0x19: EA_ABSY;     m = RD(ea); OP; break;                                                     \
    case base+0x1D: EA_ABSX;     m = RD(ea); OP; break;

#define SHIFT_GROUP(base,OP)                                                                                \
    case base+0x06: EA_ZP;  m = RD(ea); OP; WR(ea,m); break;                                                \
    case base+0x0A: m = a; OP; a = m; break;                                                                \
    case base+0x0E: EA_ABS; m = RD(ea); OP; WR(ea,m); break;                                                \
    case base+0x16: EA_ZPX; m = RD(ea); OP; WR(ea,m); break;                                                \
    case base+0x1E: EA_ABSX;m = RD(ea); OP; WR(ea,m); break;

#define BIT_GROUP(n)                                                                                        \
    case 0x07+(n)*0x10: EA_ZP; WR(ea,RD(ea) & ~(1 << (n))); break;                  /* RMB */               \
    case 0x87+(n)*0x10: EA_ZP; WR(ea,RD(ea) | (1 << (n))); break;                   /* SMB */               \
    case 0x0F+(n)*0x10: EA_ZP; m = RD(ea); BRANCH((m & (1 << (n))) == 0); break;    /* BBR */               \
    case 0x8F+(n)*0x10: EA_ZP; m = RD(ea); BRANCH((m & (1 << (n))) != 0); break;    /* BBS */

#define INTERRUPT(vector) {                                                                                 \
    PUSHW(pc); PUSH(GETP() & ~C02_P_B);                                                                     \
    fI = 1;fD = 0;                                                                                          \
    pc = RD16(vector);                                                                                      \
    cycles -= 7;                                                                                            \
}

//
//      As the 4510's : a jump table, not a tree of compares (ESP-IDF builds with
//      -fno-jump-tables).
//
#define _C02_JUMPTABLE  __attribute__((optimize("jump-tables","tree-switch-conversion")))

/**
 * @brief      Run the CPU, until at least the given number of cycles have passed, or
 *             C02StopExecution() is called. Interrupt lines are checked before each
 *             instruction.
 *
 * @return     The cycles actually run.
 */
_C02_JUMPTABLE KEEPINRAM(int C02Execute(int cycles)) {
    int requested = cycles;
    uint32_t a = c02.a,x = c02.x,y = c02.y,s = c02.s;
    uint32_t pc = c02.pc;
    uint32_t fN,fZ,fV,fD,fI,fC;
    SETP(c02.p);
    uint32_t op,ea,m,opCycles;

    if (c02.stopped) { c02.totalCycles += cycles;return cycles; }                   // STP : nothing until a reset.
    c02.lines &= ~C02_LINE_STOP;
    do {
        if (__builtin_expect(c02.lines != 0,0)) {
            if (c02.lines & C02_LINE_STOP) { c02.lines &= ~C02_LINE_STOP;break; }
            if (c02.lines & C02_LINE_NMI) {                                         // NMI, whatever I is.
                c02.lines &= ~C02_LINE_NMI;c02.waiting = false;
                INTERRUPT(0xFFFA);
                continue;
            }
            if (c02.lines & C02_LINE_IRQ) {
                c02.waiting = false;                                                // (WAI ends, even if masked)
                if (!fI) { INTERRUPT(0xFFFE);continue; }
            }
        }
        if (__builtin_expect(c02.waiting,0)) { cycles = 0;break; }                  // WAI : the time passes.

        op = FETCH(pc);pc = (pc + 1) & 0xFFFF;
        opCycles = c02Cycles[op];

        switch (op) {
            ALU_GROUP(0x00,{ a |= m; NZ(a); })                                     // ORA
            ALU_GROUP(0x20,{ a &= m; NZ(a); })                                     // AND
            ALU_GROUP(0x40,{ a ^= m; NZ(a); })                                     // EOR
            ALU_GROUP(0x60,ADC(m))                                                 // ADC
            ALU_GROUP(0xA0,{ a = m; NZ(a); })                                      // LDA
            ALU_GROUP(0xC0,CMP(a,m))                                               // CMP
            ALU_GROUP(0xE0,SBC(m))                                                 // SBC

            SHIFT_GROUP(0x00,OP_ASL)                                                // ASL
            SHIFT_GROUP(0x20,OP_ROL)                                                // ROL
            SHIFT_GROUP(0x40,OP_LSR)                                                // LSR
            SHIFT_GROUP(0x60,OP_ROR)                                                // ROR

            BIT_GROUP(0) BIT_GROUP(1) BIT_GROUP(2) BIT_GROUP(3)                     // RMB SMB BBR BBS
            BIT_GROUP(4) BIT_GROUP(5) BIT_GROUP(6) BIT_GROUP(7)

            case 0x81:  EA_ZPXI;WR(ea,a);break;                                     // STA
            case 0x85:  EA_ZP;WR(ea,a);break;
            case 0x8D:  EA_ABS;WR(ea,a);break;
            case 0x91:  EA_ZPIYW;WR(ea,a);break;
            case 0x92:  EA_ZPI;WR(ea,a);break;
            case 0x95:  EA_ZPX;WR(ea,a);break;
            case 0x99:  EA_ABSYW;WR(ea,a);break;
            case 0x9D:  EA_ABSXW;WR(ea,a);break;
            case 0x84:  EA_ZP;WR(ea,y);break;                                       // STY
            case 0x8C:  EA_ABS;WR(ea,y);break;
            case 0x94:  EA_ZPX;WR(ea,y);break;
            case 0x86:  EA_ZP;WR(ea,x);break;                                       // STX
            case 0x8E:  EA_ABS;WR(ea,x);break;
            case 0x96:  EA_ZPY;WR(ea,x);break;
            case 0x64:  EA_ZP;WR(ea,0);break;                                       // STZ
            case 0x74:  EA_ZPX;WR(ea,0);break;
            case 0x9C:  EA_ABS;WR(ea,0);break;
            case 0x9E:  EA_ABSXW;WR(ea,0);break;

            case 0xA2:  x = FETCH(pc);pc++;NZ(x);break;                             // LDX
            case 0xA6:  EA_ZP;x = RD(ea);NZ(x);break;
            case 0xAE:  EA_ABS;x = RD(ea);NZ(x);break;
            case 0xB6:  EA_ZPY;x = RD(ea);NZ(x);break;
            case 0xBE:  EA_ABSY;x = RD(ea);NZ(x);break;
            case 0xA0:  y = FETCH(pc);pc++;NZ(y);break;                             // LDY
            case 0xA4:  EA_ZP;y = RD(ea);NZ(y);break;
            case 0xAC:  EA_ABS;y = RD(ea);NZ(y);break;
            case 0xB4:  EA_ZPX;y = RD(ea);NZ(y);break;
            case 0xBC:  EA_ABSX;y = RD(ea);NZ(y);break;

            case 0xE0:  m = FETCH(pc);pc++;CMP(x,m);break;                          // CPX
            case 0xE4:  EA_ZP;CMP(x,RD(ea));break;
            case 0xEC:  EA_ABS;CMP(x,RD(ea));break;
            case 0xC0:  m = FETCH(pc);pc++;CMP(y,m);break;                          // CPY
            case 0xC4:  EA_ZP;CMP(y,RD(ea));break;
            case 0xCC:  EA_ABS;CMP(y,RD(ea));break;

            case 0x24:  EA_ZP;BIT(RD(ea));break;                                    // BIT
            case 0x2C:  EA_ABS;BIT(RD(ea));break;
            case 0x34:  EA_ZPX;BIT(RD(ea));break;
            case 0x3C:  EA_ABSX;BIT(RD(ea));break;
            case 0x89:  m = FETCH(pc);pc++;fZ = a & m;break;                        // BIT # : Z only
            case 0x04:  EA_ZP;m = RD(ea);fZ = m & a;WR(ea,m | a);break;             // TSB
            case 0x0C:  EA_ABS;m = RD(ea);fZ = m & a;WR(ea,m | a);break;
            case 0x14:  EA_ZP;m = RD(ea);fZ = m & a;WR(ea,m & ~a);break;            // TRB
            case 0x1C:  EA_ABS;m = RD(ea);fZ = m & a;WR(ea,m & ~a);break;

            case 0xE6:  EA_ZP;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;         // INC
            case 0xF6:  EA_ZPX;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xEE:  EA_ABS;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xFE:  EA_ABSXW;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xC6:  EA_ZP;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;         // DEC
            case 0xD6:  EA_ZPX;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xCE:  EA_ABS;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xDE:  EA_ABSXW;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;

            case 0x1A:  a = (a + 1) & 0xFF;NZ(a);break;                             // INC A
            case 0x3A:  a = (a - 1) & 0xFF;NZ(a);break;                             // DEC A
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
            case 0x58:  fI = 0;break;                                               // CLI
            case 0x78:  fI = 1;break;                                               // SEI
            case 0xD8:  fD = 0;break;                                               // CLD
            case 0xF8:  fD = 1;break;                                               // SED
            case 0xB8:  fV = 0;break;                                               // CLV

            case 0x48:  PUSH(a);break;                                              // PHA
            case 0xDA:  PUSH(x);break;                                              // PHX
            case 0x5A:  PUSH(y);break;                                              // PHY
            case 0x08:  PUSH(GETP() | C02_P_B);break;                               // PHP
            case 0x68:  POP(a);NZ(a);break;                                         // PLA
            case 0xFA:  POP(x);NZ(x);break;                                         // PLX
            case 0x7A:  POP(y);NZ(y);break;                                         // PLY
            case 0x28:  POP(m);SETP(m);break;                                       // PLP

            case 0x4C:  pc = FETCH16(pc);break;                                     // JMP nnnn
            case 0x6C:  pc = RD16(FETCH16(pc));break;                               // JMP (nnnn)
            case 0x7C:  pc = RD16((FETCH16(pc) + x) & 0xFFFF);break;                // JMP (nnnn,X)
            case 0x20:  PUSHW(pc + 1);pc = FETCH16(pc);break;                       // JSR
            case 0x60:  POPW(m);pc = (m + 1) & 0xFFFF;break;                        // RTS
            case 0x40:  POP(m);SETP(m);POPW(m);pc = m;break;                        // RTI
            case 0x00:                                                              // BRK
                PUSHW(pc + 1);PUSH(GETP() | C02_P_B);
                fD = 0;fI = 1;
                pc = RD16(0xFFFE);
                break;

            case 0x10:  BRANCH((fN & 0x80) == 0);break;                             // BPL
            case 0x30:  BRANCH((fN & 0x80) != 0);break;                             // BMI
            case 0x50:  BRANCH(fV == 0);break;                                      // BVC
            case 0x70:  BRANCH(fV != 0);break;                                      // BVS
            case 0x90:  BRANCH(fC == 0);break;                                      // BCC
            case 0xB0:  BRANCH(fC != 0);break;                                      // BCS
            case 0xD0:  BRANCH(fZ != 0);break;                                      // BNE
            case 0xF0:  BRANCH(fZ == 0);break;                                      // BEQ
            case 0x80:  {                                                           // BRA (3 base : the page)
                uint32_t _t = (pc + 1 + (int8_t)FETCH(pc)) & 0xFFFF;
                opCycles += (((pc + 1) ^ _t) >> 8) & 1;pc = _t;
                break;
            }

            case 0xCB:  c02.waiting = true;break;                                   // WAI
            case 0xDB:  c02.stopped = true;cycles = 0;goto stop;                    // STP

            //
            //      The others are NOPs : 1 byte (x3, xB), 2 (x2, 44, 54 D4 F4), 3 (5C DC FC).
            //      The 2 and 3 byte ones read their operand (unseen but for I/O).
            //
            case 0x02: case 0x22: case 0x42: case 0x62: case 0x82: case 0xC2: case 0xE2:
            case 0x44: case 0x54: case 0xD4: case 0xF4:
                pc++;break;
            case 0x5C: case 0xDC: case 0xFC:
                pc += 2;break;
            default:
                break;
        }
        pc &= 0xFFFF;
        cycles -= opCycles;
    } while (cycles > 0);
stop:
    c02.a = a;c02.x = x;c02.y = y;c02.s = s;
    c02.pc = pc;
    c02.p = GETP();
    c02.totalCycles += requested - cycles;
    return requested - cycles;
}

#undef RD
#undef WR
#undef RD16
#undef FETCH
#undef FETCH16
#undef GETP
#undef SETP
#undef NZ
#undef PAGE
#undef EA_ZP
#undef EA_ZPX
#undef EA_ZPY
#undef EA_ABS
#undef EA_ABSX
#undef EA_ABSY
#undef EA_ABSXW
#undef EA_ABSYW
#undef EA_ZPXI
#undef EA_ZPI
#undef EA_ZPIY
#undef EA_ZPIYW
#undef PUSH
#undef POP
#undef PUSHW
#undef POPW
#undef BRANCH
#undef ADC
#undef SBC
#undef CMP
#undef BIT
#undef OP_ASL
#undef OP_ROL
#undef OP_LSR
#undef OP_ROR
#undef ALU_GROUP
#undef SHIFT_GROUP
#undef BIT_GROUP
#undef INTERRUPT
#undef _C02_JUMPTABLE
