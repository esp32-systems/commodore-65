// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_execute.h
//      Purpose :   CSG 4510 CPU emulation core.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      The behaviour follows xemu's 65CE02 emulation (cpu65.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later, and is tested against it
//      (test/harness.c).
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This is the emulator itself. It is included by ONE C file of the application, after
//      defining how memory is read and written, so the accesses are compiled inline :
//
//          #define CPU_READ(address)       ...     (address is uint16_t, gives uint8_t)
//          #define CPU_WRITE(address,data) ...     (address is uint16_t, data is uint8_t)
//          #include "cpu_execute.h"
//
//      Optionally :
//
//      CPU_FETCH(address) reads the bytes of the instructions themselves (the opcodes and
//      operands). It defaults to CPU_READ. If code never runs from I/O, it can be a plain
//      read of memory, which saves the I/O test on every instruction byte.
//
//      CPU_CODE(address) is a pointer to the 3 bytes there, if they are together in plain
//      memory, else NULL (then CPU_FETCH reads them). An instruction is then fetched with one
//      look at the memory mapping, not one for each byte.
//
//      CPU_WRITE_RMW(address,old,new) is the write of a read-modify-write instruction (the
//      shifts and rotates, and INC/DEC absolute), which writes the old value back before the
//      new one. It defaults to CPU_WRITE(address,new) ; only I/O can see the difference.
//
//      CPU_MAP(a,x,y,z) is called by MAP ($5C) with the registers, to set up the memory
//      mapping. Interrupts are then held off until the next EOM (NOP, $EA).
//
//      This defines CPUReset() and CPUExecute(), declared in cpu_module.h, which any file
//      can call. The macros must not use the CPU's state (cpu4510) : while CPUExecute()
//      runs the registers are held in locals. They may call CPUSetIRQ(), CPUNMI() and
//      CPUStopExecution().
//
//      With CPU_TRACK_CYCLES defined, CPU_CYCLES is the cycle count now (cpu4510.totalCycles
//      plus the cycles run so far in this call), for use in CPU_READ and CPU_WRITE : I/O
//      that keeps time by the CPU's clock (e.g. the CIAs' timers). An access sees the count
//      at the end of the instruction it is in.
//
//      With CPU_HAS_6510 defined, the application also has the 6510 core (cpu6510_execute.h, in
//      another file), and CPU_IS_ROM(address) says if code there is in ROM. After CPUSet6510(true)
//      code that isn't in ROM is run by the 6510, for a C64's programs, and the ROM by this,
//      one instruction at a time : the C65's C64 mode ROM has some of the 4510's instructions.
//
//      With CPU_DEBUGGER defined (the library defines it), CPUExecute() goes through the
//      debugger (debugger/cpu_debugger.h). It reads memory for its display with CPU_FETCH,
//      and needs CPU_POINTER(address) : a pointer to the byte CPU_FETCH reads there, for
//      patching in breakpoints. The 4510 has no spare opcode, so a breakpoint is a CLV
//      ($B8), which stops only at the addresses in cpu4510.breakAddress[] ; anywhere else it
//      is a CLV.
//

#pragma once

#include "cpu_module.h"
#include "cpu_module_local.h"

#ifndef CPU_READ
#error "Define CPU_READ(address) before including cpu_execute.h"
#endif
#ifndef CPU_WRITE
#error "Define CPU_WRITE(address,data) before including cpu_execute.h"
#endif
#ifndef CPU_FETCH
#define CPU_FETCH(address)  CPU_READ(address)
#endif
#ifndef CPU_WRITE_RMW
#define CPU_WRITE_RMW(address,old,new)  CPU_WRITE(address,new)
#endif
#ifndef CPU_MAP
#define CPU_MAP(a,x,y,z)    {}
#endif

#ifdef CPU_TRACK_CYCLES
static uint64_t _cpuCycleEnd;                                                       // totalCycles at the end of this call,
static int _cpuCyclesLeft;                                                          // less the cycles still to run.
#define CPU_CYCLES      (_cpuCycleEnd - (uint64_t)(int64_t)_cpuCyclesLeft)
#define _CPU_TRACK(n)   _cpuCyclesLeft = (n)
#else
#define _CPU_TRACK(n)
#endif

//
//      16 bit reads, low byte first (as functions so the order of access is defined)
//
static inline __attribute__((always_inline)) uint32_t _CPURead16(uint16_t addr) {
    uint32_t low = CPU_READ(addr);
    return low | (CPU_READ((uint16_t)(addr+1)) << 8);
}

static inline __attribute__((always_inline)) uint32_t _CPUFetch16(uint16_t addr) {
    uint32_t low = CPU_FETCH(addr);
    return low | (CPU_FETCH((uint16_t)(addr+1)) << 8);
}

/**
 * @brief      Reset the CPU : the registers zero, interrupts masked, an 8 bit stack at
 *             $01FF, the base page zero, the PC from the vector at $FFFC.
 */
void CPUReset(void) {
    cpu4510.a = cpu4510.x = cpu4510.y = cpu4510.z = 0;
    cpu4510.b = 0;
    cpu4510.s = 0xFF;cpu4510.sph = 0x01;
    cpu4510.p = CPU_P_E | CPU_P_I;
    cpu4510.mapInhibit = false;
    cpu4510.map[0] = cpu4510.map[1] = cpu4510.map[2] = cpu4510.map[3] = 0;
    cpu4510.lastCycles = 0;
    cpu4510.lines = 0;
    cpu4510.breakHit = false;
    cpu4510.is6510 = cpu4510.jammed = false;
    cpu4510.totalCycles = cpu4510.frameStart = 0;
    #ifdef CPU_TRACK_CYCLES
    _cpuCycleEnd = 0;_cpuCyclesLeft = 0;
    #endif
    cpu4510.pc = _CPURead16(0xFFFC);
}

//
//      Memory
//
#define RD(ad)          ((uint32_t)CPU_READ((uint16_t)(ad)))
#define WR(ad,d)        CPU_WRITE((uint16_t)(ad),(uint8_t)(d))
#define WRMW(ad,o,d)    CPU_WRITE_RMW((uint16_t)(ad),(uint8_t)(o),(uint8_t)(d))
#define RD16(ad)        _CPURead16((uint16_t)(ad))
#ifdef CPU_CODE                                                                     // Instruction bytes : from where this
#define FETCH(ad)       ((uint32_t)code[(uint16_t)((ad) - start)])                  // one (at start) is, in memory.
#define FETCH16(ad)     (FETCH(ad) | (FETCH((ad) + 1) << 8))
#else
#define FETCH(ad)       ((uint32_t)CPU_FETCH((uint16_t)(ad)))
#define FETCH16(ad)     _CPUFetch16((uint16_t)(ad))
#endif

//
//      Flags are held separately and the P register made when needed. N is bit 7 of fN, Z
//      is set if fZ is zero, the others are 0 or 1. E is held in fE.
//
#define GETP()          ((fN & 0x80) | (fV << 6) | (fE << 5) | (fD << 3) | (fI << 2) | ((fZ == 0) << 1) | fC)
#define SETP(n)         { uint32_t _p = (n); fN = _p; fV = (_p >> 6) & 1; fD = (_p >> 3) & 1; \
                          fI = (_p >> 2) & 1; fZ = !(_p & CPU_P_Z); fC = _p & 1; }      // E is not changed.

#define NZ(n)           { fN = fZ = (n); }                                          // n is 8 bits
#define NZ16(n)         { fZ = (n); fN = (n) >> 8; }                                // n is 16 bits

//
//      Addressing modes : these set ea, and step the PC past the operand.
//
#define EA_ZP           { ea = FETCH(pc) | bp; pc++; }
#define EA_ZPX          { ea = ((FETCH(pc) + x) & 0xFF) | bp; pc++; }
#define EA_ZPY          { ea = ((FETCH(pc) + y) & 0xFF) | bp; pc++; }
#define EA_ABS          { ea = FETCH16(pc); pc += 2; }
#define EA_ABSX         { ea = (FETCH16(pc) + x) & 0xFFFF; pc += 2; }
#define EA_ABSY         { ea = (FETCH16(pc) + y) & 0xFFFF; pc += 2; }
#define EA_ZPXI         { uint32_t _z = (FETCH(pc) + x) & 0xFF; pc++;                                       \
                          ea = RD(_z | bp); ea |= RD(((_z + 1) & 0xFF) | bp) << 8; }
#define EA_ZPIND(r)     { uint32_t _z = FETCH(pc); pc++;                                                    \
                          ea = RD(_z | bp); ea = ((ea | (RD(((_z + 1) & 0xFF) | bp) << 8)) + (r)) & 0xFFFF; }
#define EA_SPIY         { uint32_t _t = s + FETCH(pc); pc++;                                                \
                          if (fE) _t &= 0xFF;                                                               \
                          ea = RD(((sph << 8) + _t) & 0xFFFF); _t++;                                        \
                          if (fE) _t &= 0xFF;                                                               \
                          ea = ((ea | (RD(((sph << 8) + _t) & 0xFFFF) << 8)) + y) & 0xFFFF; }

//
//      The stack. With E clear it is 16 bits, so S carries into, and borrows from, SPH.
//
#define PUSH(n)         { WR((sph << 8) | s,(n)); s = (s - 1) & 0xFF;                                       \
                          if (s == 0xFF && !fE) sph = (sph - 1) & 0xFF; }
#define POP(r)          { s = (s + 1) & 0xFF; if (s == 0 && !fE) sph = (sph + 1) & 0xFF;                    \
                          r = RD((sph << 8) | s); }
#define PUSHW(n)        { uint32_t _w = (n); PUSH(_w >> 8); PUSH(_w & 0xFF); }
#define POPW(r)         { uint32_t _l,_h; POP(_l); POP(_h); r = _l | (_h << 8); }

//
//      Branches. The 8 bit ones cost one more if taken (extra) and another if the target
//      is in a different page from the offset byte. The 16 bit ones are relative to the
//      offset's second byte, and cost one more if taken (extra).
//
#define BRANCH(cond,extra) {                                                                                \
    if (cond) {                                                                                             \
        uint32_t _t = (pc + 1 + (int8_t)FETCH(pc)) & 0xFFFF;                                                \
        if ((_t ^ pc) & 0xFF00) opCycles++;                                                                 \
        pc = _t;opCycles += (extra);                                                                        \
    } else {                                                                                                \
        pc++;                                                                                               \
    }                                                                                                       \
}

#define BRANCH16(cond,extra) {                                                                              \
    if (cond) {                                                                                             \
        pc = pc + 1 + (int16_t)FETCH16(pc);opCycles += (extra);                                             \
    } else {                                                                                                \
        pc += 2;                                                                                            \
    }                                                                                                       \
}

//
//      Arithmetic, as xemu's (which follows VICE's 65C02 decimal mode).
//
#define ADC(n) {                                                                                            \
    uint32_t _m = (n);                                                                                      \
    if (fD) {                                                                                               \
        uint32_t _lo = (a & 0x0F) + (_m & 0x0F) + fC,_hi = (a & 0xF0) + (_m & 0xF0);                        \
        if (_lo > 9) { _hi += 0x10;_lo += 6; }                                                              \
        fV = ((~(a ^ _m) & (a ^ _lo) & 0x80) != 0);                                                         \
        if (_hi > 0x90) _hi += 0x60;                                                                        \
        fC = ((_hi & 0xFF00) != 0);                                                                         \
        a = (_lo & 0x0F) + (_hi & 0xF0);                                                                    \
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
    if (fD) {                                                                                               \
        uint32_t _t = (a - (_m & 0x0F) - (fC ^ 1)) & 0xFFFF;                                                \
        if ((_t & 0x0F) > (a & 0x0F)) _t = (_t - 6) & 0xFFFF;                                               \
        _t = (_t - (_m & 0xF0)) & 0xFFFF;                                                                   \
        if ((_t & 0xF0) > (a & 0xF0)) _t = (_t - 0x60) & 0xFFFF;                                            \
        fV = fC = (_t <= a);                                                                                \
        a = _t & 0xFF;                                                                                      \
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

//
//      The shifts, on m.
//
#define OP_ASL          { fC = m >> 7; m = (m << 1) & 0xFF; NZ(m); }
#define OP_ROL          { m = (m << 1) | fC; fC = m >> 8; m &= 0xFF; NZ(m); }
#define OP_LSR          { fC = m & 1; m >>= 1; NZ(m); }
#define OP_ROR          { m |= fC << 8; fC = m & 1; m >>= 1; NZ(m); }
#define OP_ASR          { fC = m & 1; m = (m >> 1) | (m & 0x80); NZ(m); }

//
//      The groups of instructions that share addressing modes, by their first opcode.
//
#define ALU_GROUP(base,OP)                                                                                  \
    case base+0x01: EA_ZPXI;     m = RD(ea); OP; break;                                                     \
    case base+0x05: EA_ZP;       m = RD(ea); OP; break;                                                     \
    case base+0x09: m = FETCH(pc); pc++;     OP; break;                                                     \
    case base+0x0D: EA_ABS;      m = RD(ea); OP; break;                                                     \
    case base+0x11: EA_ZPIND(y); m = RD(ea); OP; break;                                                     \
    case base+0x12: EA_ZPIND(z); m = RD(ea); OP; break;                                                     \
    case base+0x15: EA_ZPX;      m = RD(ea); OP; break;                                                     \
    case base+0x19: EA_ABSY;     m = RD(ea); OP; break;                                                     \
    case base+0x1D: EA_ABSX;     m = RD(ea); OP; break;

#define SHIFT_GROUP(base,OP)                                                                                \
    case base+0x06: EA_ZP;  m = RD(ea); o = m; OP; WRMW(ea,o,m); break;                                     \
    case base+0x0A: m = a; OP; a = m; break;                                                                \
    case base+0x0E: EA_ABS; m = RD(ea); o = m; OP; WRMW(ea,o,m); break;                                     \
    case base+0x16: EA_ZPX; m = RD(ea); o = m; OP; WRMW(ea,o,m); break;                                     \
    case base+0x1E: EA_ABSX;m = RD(ea); o = m; OP; WRMW(ea,o,m); break;

#define BIT_GROUP(n)                                                                                        \
    case 0x07+(n)*0x10: EA_ZP; WR(ea,RD(ea) & ~(1 << (n))); break;                  /* RMB */               \
    case 0x87+(n)*0x10: EA_ZP; WR(ea,RD(ea) | (1 << (n))); break;                   /* SMB */               \
    case 0x0F+(n)*0x10: EA_ZP; m = RD(ea); BRANCH((m & (1 << (n))) == 0,1); break;  /* BBR */               \
    case 0x8F+(n)*0x10: EA_ZP; m = RD(ea); BRANCH((m & (1 << (n))) != 0,1); break;  /* BBS */

#define INTERRUPT(vector) {                                                                                 \
    PUSHW(pc); PUSH(GETP());                                                                                \
    fI = 1;fD = 0;                                                                                          \
    pc = RD16(vector);                                                                                      \
    cycles -= 7;                                                                                            \
}

/**
 * @brief      Run the CPU. Instructions are run until at least the given number of cycles
 *             have passed, or CPUStopExecution() is called. Interrupt lines are checked
 *             before each instruction (not after a 1 cycle one, nor between MAP and EOM).
 *
 * @param[in]  cycles  Cycles to run.
 *
 * @return     The cycles actually run, which may be a few more than asked for.
 */
//
//      ESP-IDF compiles with -fno-jump-tables, so a switch is a tree of compares, about 8
//      for each instruction : this makes it a jump table again, which is half as fast again
//      on the board (15MHz to 23MHz, emulated, in testcpu). The table is in flash, so the
//      CPU can't run while the flash cache is off (writing the flash). (Unless it is put in
//      internal RAM, as the C65's is by linker.lf.)
//
//      Jumping from each opcode's code straight to the next's (computed gotos) was tried, and
//      is slower on the board : it doubles the size, and the instruction cache is small.
//
#define _CPU_JUMPTABLE  __attribute__((optimize("jump-tables","tree-switch-conversion")))

#ifdef CPU_DEBUGGER                                                                 // With the debugger : the run loop is
#include "cpu_debugger.h"                                                           // CPUExecuteInstructions(), and
#ifndef CPU_POINTER                                                                 // CPUExecute() (at the end) goes through
#error "Define CPU_POINTER(address) (where CPU_FETCH reads it) for the debugger"   // the debugger.
#endif
#define _CPU_RUN        CPUExecuteInstructions
#else
#define _CPU_RUN        CPUExecute
#endif

#ifdef CPU_HAS_6510
#define _CPU_RUN4510    _CPU4510Execute                                             // (_CPU_RUN picks between them, below.)
#else
#define _CPU_RUN4510    _CPU_RUN
#endif
#ifdef CPU_HAS_6510
static
#endif
_CPU_JUMPTABLE KEEPINRAM(int _CPU_RUN4510(int cycles)) {
    int requested = cycles;
    uint32_t a = cpu4510.a,x = cpu4510.x,y = cpu4510.y,z = cpu4510.z;              // Registers into locals.
    uint32_t s = cpu4510.s,sph = cpu4510.sph,bp = cpu4510.b << 8;
    uint16_t pc = cpu4510.pc;
    uint32_t fN,fZ,fV,fD,fI,fC;
    uint32_t fE = (cpu4510.p >> 5) & 1;
    SETP(cpu4510.p);
    uint32_t lastCycles = cpu4510.lastCycles;
    bool inhibit = cpu4510.mapInhibit;
    const uint8_t *cycleTable = cpu4510.slow ? cpuCyclesSlow : cpuCyclesFast;
    uint32_t op,ea,m,o,opCycles;
    #ifdef CPU_CODE
    uint8_t codeBytes[3];
    #endif
    _CPU_TRACK(cycles);
    #ifdef CPU_TRACK_CYCLES
    _cpuCycleEnd = cpu4510.totalCycles + cycles;
    #endif

    cpu4510.lines &= ~CPU_LINE_STOP;                                                // (A stop asked for before : as it was.)
    do {
        if (__builtin_expect(cpu4510.lines != 0,0)) {
            if (cpu4510.lines & CPU_LINE_STOP) {                                    // Stop asked for, by the last instruction.
                cpu4510.lines &= ~CPU_LINE_STOP;
                break;
            }
            if (lastCycles == 1 || inhibit) goto execute;                           // No interrupt after these.
            if (cpu4510.lines & CPU_LINE_NMI) {                                     // NMI, whatever I is.
                cpu4510.lines &= ~CPU_LINE_NMI;
                INTERRUPT(0xFFFA);
                _CPU_TRACK(cycles);
                continue;
            }
            if (!fI) {                                                              // IRQ, if not masked.
                INTERRUPT(0xFFFE);
                _CPU_TRACK(cycles);
                continue;
            }
        }

execute:
        ;
        #ifdef CPU_CODE
        const uint16_t start = pc;
        const uint8_t *code = CPU_CODE(start);
        if (__builtin_expect(code == NULL,0)) {                                     // I/O, or the end of a block.
            codeBytes[0] = CPU_FETCH(start);
            codeBytes[1] = CPU_FETCH((uint16_t)(start + 1));
            codeBytes[2] = CPU_FETCH((uint16_t)(start + 2));
            code = codeBytes;
        }
        #endif
        op = FETCH(pc);pc++;
        opCycles = cycleTable[op];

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

            //
            //      STA
            //
            case 0x81:  EA_ZPXI;WR(ea,a);break;
            case 0x82:  EA_SPIY;WR(ea,a);break;                                     // STA (d,SP),Y
            case 0x85:  EA_ZP;WR(ea,a);break;
            case 0x8D:  EA_ABS;WR(ea,a);break;
            case 0x91:  EA_ZPIND(y);WR(ea,a);break;
            case 0x92:  EA_ZPIND(z);WR(ea,a);break;
            case 0x95:  EA_ZPX;WR(ea,a);break;
            case 0x99:  EA_ABSY;WR(ea,a);break;
            case 0x9D:  EA_ABSX;WR(ea,a);break;
            //
            //      Stores of X Y Z
            //
            case 0x84:  EA_ZP;WR(ea,y);break;                                       // STY
            case 0x8C:  EA_ABS;WR(ea,y);break;
            case 0x94:  EA_ZPX;WR(ea,y);break;
            case 0x8B:  EA_ABSX;WR(ea,y);break;
            case 0x86:  EA_ZP;WR(ea,x);break;                                       // STX
            case 0x8E:  EA_ABS;WR(ea,x);break;
            case 0x96:  EA_ZPY;WR(ea,x);break;
            case 0x9B:  EA_ABSY;WR(ea,x);break;
            case 0x64:  EA_ZP;WR(ea,z);break;                                       // STZ (stores Z)
            case 0x74:  EA_ZPX;WR(ea,z);break;
            case 0x9C:  EA_ABS;WR(ea,z);break;
            case 0x9E:  EA_ABSX;WR(ea,z);break;
            //
            //      Loads of X Y Z
            //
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
            case 0xA3:  z = FETCH(pc);pc++;NZ(z);break;                             // LDZ
            case 0xAB:  EA_ABS;z = RD(ea);NZ(z);break;
            case 0xBB:  EA_ABSX;z = RD(ea);NZ(z);break;
            case 0xE2:  EA_SPIY;a = RD(ea);NZ(a);break;                             // LDA (d,SP),Y
            //
            //      Compares of X Y Z
            //
            case 0xE0:  m = FETCH(pc);pc++;CMP(x,m);break;                          // CPX
            case 0xE4:  EA_ZP;CMP(x,RD(ea));break;
            case 0xEC:  EA_ABS;CMP(x,RD(ea));break;
            case 0xC0:  m = FETCH(pc);pc++;CMP(y,m);break;                          // CPY
            case 0xC4:  EA_ZP;CMP(y,RD(ea));break;
            case 0xCC:  EA_ABS;CMP(y,RD(ea));break;
            case 0xC2:  m = FETCH(pc);pc++;CMP(z,m);break;                          // CPZ
            case 0xD4:  EA_ZP;CMP(z,RD(ea));break;
            case 0xDC:  EA_ABS;CMP(z,RD(ea));break;
            //
            //      BIT TSB TRB
            //
            case 0x24:  EA_ZP;BIT(RD(ea));break;
            case 0x2C:  EA_ABS;BIT(RD(ea));break;
            case 0x34:  EA_ZPX;BIT(RD(ea));break;
            case 0x3C:  EA_ABSX;BIT(RD(ea));break;
            case 0x89:  m = FETCH(pc);pc++;BIT(m);break;
            case 0x04:  EA_ZP;m = RD(ea);fZ = m & a;WR(ea,m | a);break;             // TSB
            case 0x0C:  EA_ABS;m = RD(ea);fZ = m & a;WR(ea,m | a);break;
            case 0x14:  EA_ZP;m = RD(ea);fZ = m & a;WR(ea,m & ~a);break;            // TRB
            case 0x1C:  EA_ABS;m = RD(ea);fZ = m & a;WR(ea,m & ~a);break;
            //
            //      ASR
            //
            case 0x43:  m = a;OP_ASR;a = m;break;
            case 0x44:  EA_ZP;m = RD(ea);o = m;OP_ASR;WRMW(ea,o,m);break;
            case 0x54:  EA_ZPX;m = RD(ea);o = m;OP_ASR;WRMW(ea,o,m);break;
            //
            //      INC DEC (only the absolute ones write twice, as xemu)
            //
            case 0xE6:  EA_ZP;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xF6:  EA_ZPX;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xEE:  EA_ABS;o = RD(ea);m = (o + 1) & 0xFF;NZ(m);WRMW(ea,o,m);break;
            case 0xFE:  EA_ABSX;m = (RD(ea) + 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xC6:  EA_ZP;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xD6:  EA_ZPX;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;
            case 0xCE:  EA_ABS;o = RD(ea);m = (o - 1) & 0xFF;NZ(m);WRMW(ea,o,m);break;
            case 0xDE:  EA_ABSX;m = (RD(ea) - 1) & 0xFF;NZ(m);WR(ea,m);break;
            //
            //      Word instructions : DEW INW (base page, the high byte in the same page),
            //      ASW ROW (absolute).
            //
            case 0xC3:
            case 0xE3:
                EA_ZP;
                o = (ea & 0xFF00) | ((ea + 1) & 0xFF);
                m = RD(ea);m |= RD(o) << 8;
                m = (m + ((op == 0xE3) ? 1 : 0xFFFF)) & 0xFFFF;
                NZ16(m);
                WR(ea,m & 0xFF);WR(o,m >> 8);
                break;
            case 0xCB:
                EA_ABS;
                m = RD(ea);m |= RD(ea + 1) << 8;
                fC = m >> 15;m = (m << 1) & 0xFFFF;
                NZ16(m);
                WR(ea,m & 0xFF);WR(ea + 1,m >> 8);
                break;
            case 0xEB:
                EA_ABS;
                m = RD(ea);m |= RD(ea + 1) << 8;
                m = (m << 1) | fC;fC = m >> 16;m &= 0xFFFF;
                NZ16(m);
                WR(ea,m & 0xFF);WR(ea + 1,m >> 8);
                break;
            //
            //      Register instructions
            //
            case 0x1A:  a = (a + 1) & 0xFF;NZ(a);break;                             // INA
            case 0x3A:  a = (a - 1) & 0xFF;NZ(a);break;                             // DEA
            case 0xE8:  x = (x + 1) & 0xFF;NZ(x);break;                             // INX
            case 0xCA:  x = (x - 1) & 0xFF;NZ(x);break;                             // DEX
            case 0xC8:  y = (y + 1) & 0xFF;NZ(y);break;                             // INY
            case 0x88:  y = (y - 1) & 0xFF;NZ(y);break;                             // DEY
            case 0x1B:  z = (z + 1) & 0xFF;NZ(z);break;                             // INZ
            case 0x3B:  z = (z - 1) & 0xFF;NZ(z);break;                             // DEZ
            case 0x42:  a = (0 - a) & 0xFF;NZ(a);break;                             // NEG
            case 0xAA:  x = a;NZ(x);break;                                          // TAX
            case 0x8A:  a = x;NZ(a);break;                                          // TXA
            case 0xA8:  y = a;NZ(y);break;                                          // TAY
            case 0x98:  a = y;NZ(a);break;                                          // TYA
            case 0x4B:  z = a;NZ(z);break;                                          // TAZ
            case 0x6B:  a = z;NZ(a);break;                                          // TZA
            case 0xBA:  x = s;NZ(x);break;                                          // TSX
            case 0x9A:  s = x;break;                                                // TXS
            case 0x0B:  y = sph;NZ(y);break;                                        // TSY
            case 0x2B:  sph = y;break;                                              // TYS
            case 0x5B:  bp = a << 8;break;                                          // TAB
            case 0x7B:  a = bp >> 8;NZ(a);break;                                    // TBA
            //
            //      Flags
            //
            case 0x18:  fC = 0;break;                                               // CLC
            case 0x38:  fC = 1;break;                                               // SEC
            case 0x58:  fI = 0;break;                                               // CLI
            case 0x78:  fI = 1;break;                                               // SEI
            case 0xD8:  fD = 0;break;                                               // CLD
            case 0xF8:  fD = 1;break;                                               // SED
            case 0x02:  fE = 0;break;                                               // CLE
            case 0x03:  fE = 1;break;                                               // SEE
            case 0xB8:                                                              // CLV, or a breakpoint.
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
            //
            //      Stack
            //
            case 0x48:  PUSH(a);break;                                              // PHA
            case 0xDA:  PUSH(x);break;                                              // PHX
            case 0x5A:  PUSH(y);break;                                              // PHY
            case 0xDB:  PUSH(z);break;                                              // PHZ
            case 0x08:  PUSH(GETP() | CPU_P_B);break;                               // PHP
            case 0x68:  POP(a);NZ(a);break;                                         // PLA
            case 0xFA:  POP(x);NZ(x);break;                                         // PLX
            case 0x7A:  POP(y);NZ(y);break;                                         // PLY
            case 0xFB:  POP(z);NZ(z);break;                                         // PLZ
            case 0x28:  POP(m);SETP(m);break;                                       // PLP
            case 0xF4:                                                              // PHW #nnnn (low byte first)
                m = FETCH16(pc);pc += 2;
                PUSH(m & 0xFF);PUSH(m >> 8);
                break;
            case 0xFC:                                                              // PHW nnnn
                m = RD16(FETCH16(pc));pc += 2;
                PUSH(m & 0xFF);PUSH(m >> 8);
                break;
            //
            //      Jumps, calls and returns
            //
            case 0x4C:  pc = FETCH16(pc);break;                                     // JMP nnnn
            case 0x6C:  pc = RD16(FETCH16(pc));break;                               // JMP (nnnn)
            case 0x7C:  pc = RD16(FETCH16(pc) + x);break;                           // JMP (nnnn,X)
            case 0x20:  PUSHW(pc + 1);pc = FETCH16(pc);break;                       // JSR nnnn
            case 0x22:  PUSHW(pc + 1);pc = RD16(FETCH16(pc));break;                 // JSR (nnnn)
            case 0x23:  PUSHW(pc + 1);pc = RD16(FETCH16(pc) + x);break;             // JSR (nnnn,X)
            case 0x63:  PUSHW(pc + 1);BRANCH16(1,0);break;                          // BSR
            case 0x60:  POPW(m);pc = m + 1;break;                                   // RTS
            case 0x62:                                                              // RTS #nn : and drop nn bytes
                o = FETCH(pc);
                POPW(m);pc = m + 1;
                if (s + o > 0xFF && !fE) sph = (sph + 1) & 0xFF;
                s = (s + o) & 0xFF;
                break;
            case 0x40:  POP(m);SETP(m);POPW(m);pc = m;break;                        // RTI
            case 0x00:                                                              // BRK
                PUSHW(pc + 1);PUSH(GETP() | CPU_P_B);
                fD = 0;fI = 1;
                pc = RD16(0xFFFE);
                break;
            //
            //      Branches
            //
            case 0x10:  BRANCH((fN & 0x80) == 0,1);break;                           // BPL
            case 0x30:  BRANCH((fN & 0x80) != 0,1);break;                           // BMI
            case 0x50:  BRANCH(fV == 0,1);break;                                    // BVC
            case 0x70:  BRANCH(fV != 0,1);break;                                    // BVS
            case 0x90:  BRANCH(fC == 0,1);break;                                    // BCC
            case 0xB0:  BRANCH(fC != 0,1);break;                                    // BCS
            case 0xD0:  BRANCH(fZ != 0,1);break;                                    // BNE
            case 0xF0:  BRANCH(fZ == 0,1);break;                                    // BEQ
            case 0x80:  BRANCH(1,0);break;                                          // BRA
            case 0x13:  BRANCH16((fN & 0x80) == 0,1);break;                         // 16 bit versions
            case 0x33:  BRANCH16((fN & 0x80) != 0,1);break;
            case 0x53:  BRANCH16(fV == 0,1);break;
            case 0x73:  BRANCH16(fV != 0,1);break;
            case 0x93:  BRANCH16(fC == 0,1);break;
            case 0xB3:  BRANCH16(fC != 0,1);break;
            case 0xD3:  BRANCH16(fZ != 0,1);break;
            case 0xF3:  BRANCH16(fZ == 0,1);break;
            case 0x83:  BRANCH16(1,0);break;
            //
            //      MAP and EOM
            //
            case 0x5C:                                                              // MAP : the application maps memory,
                CPU_MAP(a,x,y,z);                                                   // and interrupts wait for EOM.
                cpu4510.map[0] = a;cpu4510.map[1] = x;cpu4510.map[2] = y;cpu4510.map[3] = z;
                inhibit = true;
                break;
            case 0xEA:                                                              // EOM (NOP)
                inhibit = false;
                break;
            default:                                                                // (All 256 are here : no need to
                __builtin_unreachable();                                            // check it is one of them.)
        }
        cycles -= opCycles;lastCycles = opCycles;
        _CPU_TRACK(cycles);
    } while (cycles > 0);
    #ifdef CPU_DEBUGGER
stopped:
    #endif
    cpu4510.a = a;cpu4510.x = x;cpu4510.y = y;cpu4510.z = z;                        // Locals back to the state.
    cpu4510.s = s;cpu4510.sph = sph;cpu4510.b = bp >> 8;
    cpu4510.pc = pc;
    cpu4510.p = GETP();
    cpu4510.lastCycles = lastCycles;
    cpu4510.mapInhibit = inhibit;
    cpu4510.totalCycles += requested - cycles;
    #ifdef CPU_TRACK_CYCLES
    _cpuCycleEnd = cpu4510.totalCycles;_cpuCyclesLeft = 0;                          // Between calls : the total.
    #endif
    return requested - cycles;
}

#undef RD
#undef WR
#undef WRMW
#undef RD16
#undef FETCH
#undef FETCH16
#undef GETP
#undef SETP
#undef NZ
#undef NZ16
#undef EA_ZP
#undef EA_ZPX
#undef EA_ZPY
#undef EA_ABS
#undef EA_ABSX
#undef EA_ABSY
#undef EA_ZPXI
#undef EA_ZPIND
#undef EA_SPIY
#undef PUSH
#undef POP
#undef PUSHW
#undef POPW
#undef BRANCH
#undef BRANCH16
#undef ADC
#undef SBC
#undef CMP
#undef BIT
#undef OP_ASL
#undef OP_ROL
#undef OP_LSR
#undef OP_ROR
#undef OP_ASR
#undef ALU_GROUP
#undef SHIFT_GROUP
#undef BIT_GROUP
#undef INTERRUPT
#undef _CPU_TRACK
#undef _CPU_JUMPTABLE

/**
 * @brief      Is the code at an address for the 6510 ? (Always false without one.)
 */
bool CPUIs6510(uint16_t address) {
    #ifdef CPU_HAS_6510
    return cpu4510.is6510 && !CPU_IS_ROM(address);
    #else
    return false;
    #endif
}

#ifdef CPU_HAS_6510
/**
 * @brief      Run the 4510, or whichever of it and the 6510 the code is for.
 */
KEEPINRAM(int _CPU_RUN(int cycles)) {
    if (__builtin_expect(!cpu4510.is6510,1)) return _CPU4510Execute(cycles);
    int done = 0;
    cpu4510.lines &= ~CPU_LINE_STOP;
    while (done < cycles && cpu4510.is6510) {
        done += CPUIs6510(cpu4510.pc) ? CPU6510Execute(cycles - done) : _CPU4510Execute(1);
        if (cpu4510.breakHit || (cpu4510.lines & CPU_LINE_STOP)) break;             // (The next call clears the stop.)
    }
    return done;
}
#endif

#ifdef CPU_DEBUGGER
/**
 * @brief      Read memory for the debugger's display, with no I/O side effects.
 */
uint8_t CPUPeek(uint16_t address) {
    return CPU_FETCH(address);
}

/**
 * @brief      Where the byte CPU_FETCH reads at an address is, for the debugger to patch
 *             in breakpoints (and put back, wherever the mapping has moved it).
 */
uint8_t *CPUPointer(uint16_t address) {
    return CPU_POINTER(address);
}

/**
 * @brief      Run the CPU, under the debugger (which passes straight through if it is off).
 */
int CPUExecute(int cycles) {
    return DBGExecute(cycles);
}
#endif
