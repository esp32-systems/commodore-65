// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu6510_execute.h
//      Purpose :   MOS 6510 (the C64's NMOS 6502) CPU core, with the undocumented instructions.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      For C64 programs, in RAM, that use the 6502's undocumented instructions : the 4510 has
//      others in their place. It shares the 4510's state (cpu4510), so it can take over from it,
//      and it from this, between any two instructions : cpu_execute.h does that (CPU_HAS_6510).
//      Z, B, the stack's high byte and E are left alone ; it uses page 0 and page 1, as a 6510.
//
//      It is written to be small, not fast. Like cpu_execute.h it is included by ONE C file of
//      the application, but not the same one : that is in internal RAM on the board, and this
//      is not worth it. First, define :
//
//          #define CPU6510_READ(address)           ...     data and I/O
//          #define CPU6510_FETCH(address)          ...     the instructions' bytes
//          #define CPU6510_WRITE(address,data)     ...
//          #define CPU6510_WRITE_RMW(address,old,new)  ... writes old, then new
//          #define CPU6510_JAM(address)            ...     (optional) an instruction stopped it
//
//      The unstable instructions depend on the chip and its temperature : these are what is
//      usual. ANE and LXA use $EE. Tested by test/harness6510.c, against SingleStepTests.
//

#pragma once

#include "cpu_module.h"
#include "cpu_module_local.h"

#ifndef CPU6510_JAM
#define CPU6510_JAM(address)    {}
#endif

#define UNSTABLE        (0xEE)                                                      // ANE and LXA's constant

//
//      The 6510's cycles : one more for a branch taken, and for crossing a page (reads and
//      branches). At 3.5MHz the documented ones are the 4510's.
//
static const uint8_t cycles6510[256] = {
    7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6,
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
    6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6,
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
    6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6,
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
    6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6,
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
    2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,
    2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,
    2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,
    2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
    2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
    2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,
    2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
};

#define RD(ad)          ((uint32_t)CPU6510_READ((uint16_t)(ad)))
#define WR(ad,d)        CPU6510_WRITE((uint16_t)(ad),(uint8_t)(d))
#define FETCH()         ((uint32_t)CPU6510_FETCH(pc++))

#define GETP()          ((fN & 0x80) | (fV << 6) | (fD << 3) | (fI << 2) | ((fZ == 0) << 1) | fC)
#define SETP(n)         { uint32_t _p = (n);fN = _p;fV = (_p >> 6) & 1;fD = (_p >> 3) & 1; \
                          fI = (_p >> 2) & 1;fZ = !(_p & CPU_P_Z);fC = _p & 1; }
#define NZ(n)           { fN = fZ = (n); }                                          // N is bit 7 of fN, Z if fZ is 0.

#define PUSH(n)         { WR(0x100 | s,n);s = (s - 1) & 0xFF; }
#define POP()           (s = (s + 1) & 0xFF,RD(0x100 | s))

//
//      Addressing modes. The indexed ones keep the address before the index was added, for
//      the page crossing (CROSS, for the instructions that read) and the unstable stores.
//
#define EA_ZP           { ea = FETCH(); }
#define EA_ZPX          { ea = (FETCH() + x) & 0xFF; }
#define EA_ZPY          { ea = (FETCH() + y) & 0xFF; }
#define EA_ABS          { ea = FETCH();ea |= FETCH() << 8; }
#define EA_INDEX(r)     { base = ea;ea = (ea + (r)) & 0xFFFF; }
#define EA_ABSX         { EA_ABS;EA_INDEX(x); }
#define EA_ABSY         { EA_ABS;EA_INDEX(y); }
#define EA_ZPXI         { uint32_t _z = (FETCH() + x) & 0xFF;ea = RD(_z);ea |= RD((_z + 1) & 0xFF) << 8; }
#define EA_ZPIY         { uint32_t _z = FETCH();ea = RD(_z);ea |= RD((_z + 1) & 0xFF) << 8;EA_INDEX(y); }
#define CROSS           { if (slow && ((base ^ ea) & 0xFF00)) opCycles++; }

#define BRANCH(cond) {                                                                                      \
    m = FETCH();                                                                                            \
    if (cond) {                                                                                             \
        uint16_t _t = pc + (int8_t)m;                                                                       \
        opCycles += ((_t ^ pc) & 0xFF00) ? 2 : 1;                                                           \
        pc = _t;                                                                                            \
    }                                                                                                       \
}

//
//      The operations, on m. ADC and SBC in decimal mode are the NMOS 6502's : ADC's N and V
//      are from part way through and its Z is binary's, as all of SBC's flags are.
//
#define ORA             { a |= m;NZ(a); }
#define AND             { a &= m;NZ(a); }
#define EOR             { a ^= m;NZ(a); }
#define LDA             { a = m;NZ(a); }
#define CMP(r)          { fC = (r) >= m;NZ(((r) - m) & 0xFF); }

#define ADC {                                                                                               \
    uint32_t _t = a + m + fC;                                                                               \
    fZ = _t & 0xFF;                                                                                         \
    if (fD) {                                                                                               \
        uint32_t _l = (a & 0x0F) + (m & 0x0F) + fC;                                                         \
        if (_l > 9) _l = ((_l + 6) & 0x0F) + 0x10;                                                          \
        _t = (a & 0xF0) + (m & 0xF0) + _l;                                                                  \
    }                                                                                                       \
    fN = _t;fV = ((~(a ^ m) & (a ^ _t)) >> 7) & 1;                                                          \
    if (fD && _t >= 0xA0) _t += 0x60;                                                                       \
    fC = _t > 0xFF;                                                                                         \
    a = _t & 0xFF;                                                                                          \
}

#define SBC {                                                                                               \
    uint32_t _t = a - m - (fC ^ 1);                                                                         \
    int _l = (int)(a & 0x0F) - (int)(m & 0x0F) - (int)(fC ^ 1);                                            \
    int _h = (int)(a & 0xF0) - (int)(m & 0xF0);                                                             \
    fV = (((a ^ m) & (a ^ _t)) >> 7) & 1;                                                                   \
    fC = _t < 0x100;NZ(_t & 0xFF);                                                                          \
    if (fD) {                                                                                               \
        if (_l < 0) _l = ((_l - 6) & 0x0F) - 0x10;                                                          \
        _h += _l;                                                                                           \
        if (_h < 0) _h -= 0x60;                                                                             \
        _t = (uint32_t)_h;                                                                                  \
    }                                                                                                       \
    a = _t & 0xFF;                                                                                          \
}

#define ASL             { fC = m >> 7;m = (m << 1) & 0xFF;NZ(m); }
#define ROL             { m = (m << 1) | fC;fC = m >> 8;m &= 0xFF;NZ(m); }
#define LSR             { fC = m & 1;m >>= 1;NZ(m); }
#define ROR             { m |= fC << 8;fC = m & 1;m >>= 1;NZ(m); }
#define INC             { m = (m + 1) & 0xFF;NZ(m); }
#define DEC             { m = (m - 1) & 0xFF;NZ(m); }

//
//      Groups of instructions with the same addressing modes, by their first opcode. The
//      undocumented ones of the last group do a shift (or INC or DEC), then an operation on A.
//
#define READ(ea_mode,OP)    { ea_mode;m = RD(ea);OP; }
#define MODIFY(ea_mode,OP)  { ea_mode;m = RD(ea);o = m;OP;CPU6510_WRITE_RMW((uint16_t)ea,(uint8_t)o,(uint8_t)m); }

#define ALU_GROUP(n,OP)                                                                                     \
    case n+0x01: READ(EA_ZPXI,OP);break;                                                                    \
    case n+0x05: READ(EA_ZP,OP);break;                                                                      \
    case n+0x09: m = FETCH();OP;break;                                                                      \
    case n+0x0D: READ(EA_ABS,OP);break;                                                                     \
    case n+0x11: READ(EA_ZPIY,OP);CROSS;break;                                                              \
    case n+0x15: READ(EA_ZPX,OP);break;                                                                     \
    case n+0x19: READ(EA_ABSY,OP);CROSS;break;                                                              \
    case n+0x1D: READ(EA_ABSX,OP);CROSS;break;

#define MODIFY_GROUP(n,OP)                                                                                  \
    case n+0x06: MODIFY(EA_ZP,OP);break;                                                                    \
    case n+0x0E: MODIFY(EA_ABS,OP);break;                                                                   \
    case n+0x16: MODIFY(EA_ZPX,OP);break;                                                                   \
    case n+0x1E: MODIFY(EA_ABSX,OP);break;

#define BOTH_GROUP(n,OP,THEN)                                                                               \
    case n+0x03: MODIFY(EA_ZPXI,OP);THEN;break;                                                             \
    case n+0x07: MODIFY(EA_ZP,OP);THEN;break;                                                               \
    case n+0x0F: MODIFY(EA_ABS,OP);THEN;break;                                                              \
    case n+0x13: MODIFY(EA_ZPIY,OP);THEN;break;                                                             \
    case n+0x17: MODIFY(EA_ZPX,OP);THEN;break;                                                              \
    case n+0x1B: MODIFY(EA_ABSY,OP);THEN;break;                                                             \
    case n+0x1F: MODIFY(EA_ABSX,OP);THEN;break;

//
//      The unstable stores : the value is ANDed with the address's high byte plus one, and
//      if the index crosses a page, that is the high byte it goes to.
//
#define UNSTABLE_STORE(ea_mode,value) {                                                                     \
    ea_mode;m = (value) & ((base >> 8) + 1) & 0xFF;                                                         \
    if ((base ^ ea) & 0xFF00) ea = (ea & 0xFF) | (m << 8);                                                  \
    WR(ea,m);                                                                                               \
}

//
//      ARR : AND, then ROR, with C and V from the adder, which decimal mode adjusts.
//
#define ARR {                                                                                               \
    uint32_t _t = a & FETCH();                                                                              \
    a = (_t >> 1) | (fC << 7);NZ(a);                                                                        \
    if (fD) {                                                                                               \
        fV = ((_t ^ a) >> 6) & 1;                                                                           \
        if ((_t & 0x0F) + (_t & 0x01) > 5) a = (a & 0xF0) | ((a + 6) & 0x0F);                               \
        fC = (_t & 0xF0) + (_t & 0x10) > 0x50;                                                              \
        if (fC) a = (a + 0x60) & 0xFF;                                                                      \
    } else {                                                                                                \
        fC = (a >> 6) & 1;fV = ((a >> 6) ^ (a >> 5)) & 1;                                                   \
    }                                                                                                       \
}

#define INTERRUPT(vector) {                                                                                 \
    PUSH(pc >> 8);PUSH(pc & 0xFF);PUSH(GETP() | CPU_P_E);                                                   \
    fI = 1;                                                                                                 \
    pc = RD(vector) | (RD((vector) + 1) << 8);                                                              \
    cycles -= 7;                                                                                            \
}

/**
 * @brief      Run the 6510, until at least that many cycles have passed, CPUStopExecution() is
 *             called (which is left set, for the caller), a breakpoint, or it gets to code
 *             that isn't for it (CPUIs6510() is false : the ROM).
 *
 * @param[in]  cycles  Cycles to run
 *
 * @return     The cycles run.
 */
__attribute__((optimize("jump-tables","tree-switch-conversion"))) int CPU6510Execute(int cycles) {
    int requested = cycles;
    uint32_t a = cpu4510.a,x = cpu4510.x,y = cpu4510.y,s = cpu4510.s;
    uint16_t pc = cpu4510.pc;
    uint32_t fN,fZ,fV,fD,fI,fC;
    SETP(cpu4510.p);
    const bool slow = cpu4510.slow;
    uint32_t op,ea,m,o,base,opCycles = 0;

    do {
        if (cpu4510.jammed) { cycles = 0;break; }                                   // Only a reset gets it out.
        if (cpu4510.lines != 0 && !cpu4510.mapInhibit) {
            if (cpu4510.lines & CPU_LINE_STOP) break;
            if (cpu4510.lines & ~cpu4510.linesSeen) {                               // Just asserted : one more instruction,
                cpu4510.linesSeen = cpu4510.lines;                                  // as it is too late to stop it. Turrican
                goto execute;                                                       // waits for $D012 to be a line that has
            }                                                                       // an interrupt, so must see it first.
            if (cpu4510.lines & CPU_LINE_NMI) {
                cpu4510.lines &= ~CPU_LINE_NMI;
                INTERRUPT(0xFFFA);
                continue;
            }
            if (!fI) { INTERRUPT(0xFFFE);continue; }
        }
execute:
        cpu4510.linesSeen &= cpu4510.lines;
        op = FETCH();
        opCycles = cycles6510[op];
        if (!slow && !CPU6510_UNDOCUMENTED(op)) opCycles = cpuCyclesFast[op];

        switch (op) {
            ALU_GROUP(0x00,ORA) ALU_GROUP(0x20,AND) ALU_GROUP(0x40,EOR) ALU_GROUP(0x60,ADC)
            ALU_GROUP(0xA0,LDA) ALU_GROUP(0xC0,CMP(a)) ALU_GROUP(0xE0,SBC)
            MODIFY_GROUP(0x00,ASL) MODIFY_GROUP(0x20,ROL) MODIFY_GROUP(0x40,LSR) MODIFY_GROUP(0x60,ROR)
            MODIFY_GROUP(0xC0,DEC) MODIFY_GROUP(0xE0,INC)
            case 0x0A:  m = a;ASL;a = m;break;
            case 0x2A:  m = a;ROL;a = m;break;
            case 0x4A:  m = a;LSR;a = m;break;
            case 0x6A:  m = a;ROR;a = m;break;
            //
            //      Stores
            //
            case 0x81:  EA_ZPXI;WR(ea,a);break;                                     // STA
            case 0x85:  EA_ZP;WR(ea,a);break;
            case 0x8D:  EA_ABS;WR(ea,a);break;
            case 0x91:  EA_ZPIY;WR(ea,a);break;
            case 0x95:  EA_ZPX;WR(ea,a);break;
            case 0x99:  EA_ABSY;WR(ea,a);break;
            case 0x9D:  EA_ABSX;WR(ea,a);break;
            case 0x84:  EA_ZP;WR(ea,y);break;                                       // STY
            case 0x8C:  EA_ABS;WR(ea,y);break;
            case 0x94:  EA_ZPX;WR(ea,y);break;
            case 0x86:  EA_ZP;WR(ea,x);break;                                       // STX
            case 0x8E:  EA_ABS;WR(ea,x);break;
            case 0x96:  EA_ZPY;WR(ea,x);break;
            //
            //      Loads and compares of X and Y, and BIT
            //
            case 0xA2:  x = FETCH();NZ(x);break;                                    // LDX
            case 0xA6:  READ(EA_ZP,x = m);NZ(x);break;
            case 0xAE:  READ(EA_ABS,x = m);NZ(x);break;
            case 0xB6:  READ(EA_ZPY,x = m);NZ(x);break;
            case 0xBE:  READ(EA_ABSY,x = m);NZ(x);CROSS;break;
            case 0xA0:  y = FETCH();NZ(y);break;                                    // LDY
            case 0xA4:  READ(EA_ZP,y = m);NZ(y);break;
            case 0xAC:  READ(EA_ABS,y = m);NZ(y);break;
            case 0xB4:  READ(EA_ZPX,y = m);NZ(y);break;
            case 0xBC:  READ(EA_ABSX,y = m);NZ(y);CROSS;break;
            case 0xE0:  m = FETCH();CMP(x);break;                                   // CPX
            case 0xE4:  READ(EA_ZP,CMP(x));break;
            case 0xEC:  READ(EA_ABS,CMP(x));break;
            case 0xC0:  m = FETCH();CMP(y);break;                                   // CPY
            case 0xC4:  READ(EA_ZP,CMP(y));break;
            case 0xCC:  READ(EA_ABS,CMP(y));break;
            case 0x24:  READ(EA_ZP,fN = m);fV = (m >> 6) & 1;fZ = a & m;break;      // BIT
            case 0x2C:  READ(EA_ABS,fN = m);fV = (m >> 6) & 1;fZ = a & m;break;
            //
            //      Registers, flags and the stack
            //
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
            case 0xB8:                                                              // CLV, or a breakpoint
                #ifdef CPU_DEBUGGER
                if (cpu4510.breakEnabled && ((uint16_t)(pc - 1) == cpu4510.breakAddress[0] ||
                                             (uint16_t)(pc - 1) == cpu4510.breakAddress[1])) {
                    pc--;
                    cpu4510.breakHit = true;
                    goto stopped;
                }
                #endif
                fV = 0;
                break;
            case 0x48:  PUSH(a);break;                                              // PHA
            case 0x68:  a = POP();NZ(a);break;                                      // PLA
            case 0x08:  PUSH(GETP() | CPU_P_E | CPU_P_B);break;                     // PHP
            case 0x28:  m = POP();SETP(m);break;                                    // PLP
            //
            //      Jumps and branches
            //
            case 0x4C:  EA_ABS;pc = ea;break;                                       // JMP
            case 0x6C:                                                              // JMP () : in one page.
                EA_ABS;
                pc = RD(ea) | (RD((ea & 0xFF00) | ((ea + 1) & 0xFF)) << 8);
                break;
            case 0x20:                                                              // JSR
                m = FETCH();
                PUSH(pc >> 8);PUSH(pc & 0xFF);
                pc = m | (CPU6510_FETCH(pc) << 8);
                break;
            case 0x60:  m = POP();m |= POP() << 8;pc = m + 1;break;                 // RTS
            case 0x40:  m = POP();SETP(m);m = POP();m |= POP() << 8;pc = m;break;   // RTI
            case 0x00:                                                              // BRK
                pc++;
                PUSH(pc >> 8);PUSH(pc & 0xFF);PUSH(GETP() | CPU_P_E | CPU_P_B);
                fI = 1;
                pc = RD(0xFFFE) | (RD(0xFFFF) << 8);
                break;
            case 0x10:  BRANCH(!(fN & 0x80));break;                                 // BPL
            case 0x30:  BRANCH(fN & 0x80);break;                                    // BMI
            case 0x50:  BRANCH(!fV);break;                                          // BVC
            case 0x70:  BRANCH(fV);break;                                           // BVS
            case 0x90:  BRANCH(!fC);break;                                          // BCC
            case 0xB0:  BRANCH(fC);break;                                           // BCS
            case 0xD0:  BRANCH(fZ != 0);break;                                      // BNE
            case 0xF0:  BRANCH(fZ == 0);break;                                      // BEQ
            //
            //      The undocumented ones : two operations at once
            //
            BOTH_GROUP(0x00,ASL,ORA)                                                // SLO
            BOTH_GROUP(0x20,ROL,AND)                                                // RLA
            BOTH_GROUP(0x40,LSR,EOR)                                                // SRE
            BOTH_GROUP(0x60,ROR,ADC)                                                // RRA
            BOTH_GROUP(0xC0,DEC,CMP(a))                                             // DCP
            BOTH_GROUP(0xE0,INC,SBC)                                                // ISC
            case 0xA3:  READ(EA_ZPXI,LDA);x = a;break;                              // LAX
            case 0xA7:  READ(EA_ZP,LDA);x = a;break;
            case 0xAF:  READ(EA_ABS,LDA);x = a;break;
            case 0xB3:  READ(EA_ZPIY,LDA);x = a;CROSS;break;
            case 0xB7:  READ(EA_ZPY,LDA);x = a;break;
            case 0xBF:  READ(EA_ABSY,LDA);x = a;CROSS;break;
            case 0x83:  EA_ZPXI;WR(ea,a & x);break;                                 // SAX
            case 0x87:  EA_ZP;WR(ea,a & x);break;
            case 0x8F:  EA_ABS;WR(ea,a & x);break;
            case 0x97:  EA_ZPY;WR(ea,a & x);break;
            case 0x0B:
            case 0x2B:  m = FETCH();AND;fC = a >> 7;break;                          // ANC
            case 0x4B:  m = a & FETCH();LSR;a = m;break;                            // ALR
            case 0x6B:  ARR;break;                                                  // ARR
            case 0xCB:  m = FETCH();o = a & x;CMP(o);x = (o - m) & 0xFF;break;      // SBX
            case 0xEB:  m = FETCH();SBC;break;                                      // SBC
            case 0xBB:  READ(EA_ABSY,m &= s);a = x = s = m;NZ(m);CROSS;break;       // LAS
            //
            //      The unstable ones
            //
            case 0x8B:  a = (a | UNSTABLE) & x & FETCH();NZ(a);break;               // ANE
            case 0xAB:  a = x = (a | UNSTABLE) & FETCH();NZ(a);break;               // LXA
            case 0x93:  UNSTABLE_STORE(EA_ZPIY,a & x);break;                        // SHA
            case 0x9F:  UNSTABLE_STORE(EA_ABSY,a & x);break;
            case 0x9B:  s = a & x;UNSTABLE_STORE(EA_ABSY,s);break;                  // TAS
            case 0x9C:  UNSTABLE_STORE(EA_ABSX,y);break;                            // SHY
            case 0x9E:  UNSTABLE_STORE(EA_ABSY,x);break;                            // SHX
            //
            //      NOPs, which may read
            //
            case 0xEA:  cpu4510.mapInhibit = false;break;                           // (EOM, if the 4510 did a MAP.)
            case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA:
                break;
            case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2:
                pc++;
                break;
            case 0x04: case 0x44: case 0x64:
                READ(EA_ZP,{});break;
            case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4:
                READ(EA_ZPX,{});break;
            case 0x0C:
                READ(EA_ABS,{});break;
            case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC:
                READ(EA_ABSX,{});CROSS;break;
            default:                                                                // JAM : $x2, it stops for good.
                pc--;
                cpu4510.jammed = true;
                CPU6510_JAM(pc);
                break;
        }
        cycles -= opCycles;
    } while (cycles > 0 && CPUIs6510(pc));
    #ifdef CPU_DEBUGGER
stopped:
    #endif
    cpu4510.a = a;cpu4510.x = x;cpu4510.y = y;cpu4510.s = s;
    cpu4510.pc = pc;
    cpu4510.p = GETP() | (cpu4510.p & CPU_P_E);
    cpu4510.lastCycles = 2;                                                         // (The 4510 may be interrupted now.)
    cpu4510.totalCycles += requested - cycles;
    return requested - cycles;
}
