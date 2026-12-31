// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Tests the 4510 core against xemu's 65CE02 core.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Both cores run from the same random memory and registers, one instruction at a
//      time, with IRQ and NMI asserted at random. After each instruction the registers,
//      the cycles, the writes (address, data and order) and any MAP must be the same.
//      Except : eight of our 3.5MHz cycle counts are corrected from xemu's (see
//      cpu_tables.c), so for those the difference must be the correction. Nor is xemu's
//      decimal SBC used : its V is C, which isn't what the C65 specification says. All of
//      that instruction's answers are checked against sums done here.
//
//          harness [tests] [seed]
//

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "cpu_module.h"

#define MAXLOG  (64)

typedef struct {                                                                    // What one core did in an instruction.
    int writes;
    uint32_t write[MAXLOG];                                                         // address << 8 | data
    int maps;
    uint32_t map;                                                                   // a x y z, of the last MAP
} ACTIVITY;

static uint8_t memory[0x10000],xmemory[0x10000];
static ACTIVITY ours,theirs;

static void _Log(ACTIVITY *act,uint16_t address,uint8_t data) {
    if (act->writes < MAXLOG) act->write[act->writes] = (address << 8) | data;
    act->writes++;
}

//
//      Our core.
//
#define CPU_READ(a)             (memory[a])
#define CPU_WRITE(a,d)          { memory[a] = (d);_Log(&ours,(a),(d)); }
#define CPU_WRITE_RMW(a,o,d)    { _Log(&ours,(a),(o));memory[a] = (d);_Log(&ours,(a),(d)); }
#define CPU_CODE(a)             (((a) & 0xFFF) <= 0xFFD ? memory + (a) : NULL)          // (As the C65's.)
#define CPU_MAP(a,x,y,z)        { ours.maps++;ours.map = ((a) << 24) | ((x) << 16) | ((y) << 8) | (z); }
#include "cpu_execute.h"

//
//      xemu's core : its callbacks, and its state.
//
typedef uint8_t Uint8;typedef uint16_t Uint16;
#include "xemu_config.h"
#include "xemu/cpu65.h"
#include "xemu/cpu65_disasm.h"
#include <ctype.h>

Uint8 cpu65_read_callback(Uint16 addr) {
    return xmemory[addr];
}
void cpu65_write_callback(Uint16 addr,Uint8 data) {
    xmemory[addr] = data;_Log(&theirs,addr,data);
}
void cpu65_write_rmw_callback(Uint16 addr,Uint8 old_data,Uint8 new_data) {
    _Log(&theirs,addr,old_data);xmemory[addr] = new_data;_Log(&theirs,addr,new_data);
}
void cpu65_do_aug_callback(void) {                                                  // MAP, as xemu's C65 does it.
    cpu65.cpu_inhibit_interrupts = 1;
    theirs.maps++;theirs.map = (cpu65.a << 24) | (cpu65.x << 16) | (cpu65.y << 8) | cpu65.z;
}
void cpu65_do_nop_callback(void) {                                                  // EOM
    cpu65.cpu_inhibit_interrupts = 0;
}

/**
 * @brief      Show both states.
 */
static void _Show(const char *what) {
    printf("%-8s PC:%04X A:%02X X:%02X Y:%02X Z:%02X B:%02X SP:%02X%02X P:%02X MI:%d\n",what,
           cpu4510.pc,cpu4510.a,cpu4510.x,cpu4510.y,cpu4510.z,cpu4510.b,cpu4510.sph,cpu4510.s,cpu4510.p,cpu4510.mapInhibit);
    printf("%-8s PC:%04X A:%02X X:%02X Y:%02X Z:%02X B:%02X SP:%04X P:%02X MI:%d\n","xemu",
           cpu65.pc,cpu65.a,cpu65.x,cpu65.y,cpu65.z,cpu65.bphi >> 8,cpu65.sphi | cpu65.s,cpu65_get_pf(),cpu65.cpu_inhibit_interrupts);
}

static const int8_t correction[256] = {                                              // Ours - xemu's, at 3.5MHz
    [0x20] = 3,[0x24] = -1,[0x2C] = -1,[0x2E] = 1,[0x34] = -1,[0x3C] = -1,[0x58] = 1,[0x5B] = -2
};

/**
 * @brief      Compare the cores after an instruction.
 *
 * @return     true if they agree.
 */
static bool _Compare(int c1,int c2) {
    bool ok = (cpu4510.pc == cpu65.pc && cpu4510.a == cpu65.a && cpu4510.x == cpu65.x && cpu4510.y == cpu65.y &&
               cpu4510.z == cpu65.z && cpu4510.b == (cpu65.bphi >> 8) && cpu4510.s == cpu65.s &&
               cpu4510.sph == (cpu65.sphi >> 8) && cpu4510.p == cpu65_get_pf() &&
               cpu4510.mapInhibit == (cpu65.cpu_inhibit_interrupts != 0) &&
               ((cpu4510.lines & CPU_LINE_NMI) != 0) == (cpu65.nmiEdge != 0));
    if (c1 != c2) { printf("Cycles %d, xemu %d\n",c1,c2);ok = false; }
    if (ours.writes != theirs.writes || memcmp(ours.write,theirs.write,sizeof(uint32_t) * (ours.writes < MAXLOG ? ours.writes : MAXLOG)) != 0) {
        printf("Writes differ :\n");
        for (int i = 0;i < ours.writes && i < MAXLOG;i++) printf("    %04X:%02X\n",ours.write[i] >> 8,ours.write[i] & 0xFF);
        printf("  xemu :\n");
        for (int i = 0;i < theirs.writes && i < MAXLOG;i++) printf("    %04X:%02X\n",theirs.write[i] >> 8,theirs.write[i] & 0xFF);
        ok = false;
    }
    if (ours.maps != theirs.maps || ours.map != theirs.map) { printf("MAP differs\n");ok = false; }
    return ok;
}

static uint8_t _Read(uint16_t a) { return memory[a]; }
static Uint8 _XRead(const unsigned int a,const unsigned int ofs) { return memory[(a + ofs) & 0xFFFF]; }

/**
 * @brief      Compare the disassembler with xemu's, for every opcode, with random operands.
 *             xemu shows INC DEC NEG ASR of A without the A, which ours has, and $EA as nop,
 *             which ours shows as eom (as the C65 specification does).
 *
 * @return     true if they agree.
 */
static bool _CompareDisassembly(void) {
    for (int n = 0;n < 256 * 64;n++) {
        uint16_t a = rand();
        memory[a] = n & 0xFF;
        for (int i = 1;i < 4;i++) memory[(a+i) & 0xFFFF] = rand();
        char mine[32],theirs[48],arg[32];const char *name;
        int l1 = CPUDisassemble(a,_Read,mine);
        arg[0] = '\0';
        int l2 = cpu65_disasm(_XRead,a,0xFFFF,&name,arg);
        snprintf(theirs,sizeof(theirs),"%s%s%s",name,arg[0] ? " " : "",arg);
        for (char *c = theirs;*c != '\0';c++) *c = tolower(*c);
        char lower[32];
        for (int i = 0;i < 32;i++) lower[i] = tolower(mine[i]);
        int len = strlen(lower);
        if (len > 2 && strcmp(lower+len-2," a") == 0 && strchr(theirs,' ') == NULL) lower[len-2] = '\0';
        if (strcmp(theirs,"nop") == 0) strcpy(theirs,"eom");
        if (l1 != l2 || strcmp(lower,theirs) != 0) {
            printf("Disassembly of $%02X at $%04X : '%s' (%d), xemu '%s' (%d)\n",n & 0xFF,a,mine,l1,theirs,l2);
            return false;
        }
    }
    printf("Disassembler agrees with xemu's.\n");
    return true;
}

/**
 * @brief      Is it an SBC, of any mode ?
 */
static bool _IsSubtract(uint8_t op) {
    return op == 0xF2 || ((op & 0xE3) == 0xE1);
}

/**
 * @brief      Decimal SBC, for every A, operand and carry. The carry and overflow are those of the
 *             binary subtraction, as the C65 specification has them, and N and Z are the answer's.
 *             The answer is worked out as a number if both are decimal, and as a 6502 does if not.
 */
static bool _CheckDecimalSubtract(void) {
    for (int i = 0;i < 0x20000;i++) {
        const int a = i & 0xFF,m = (i >> 8) & 0xFF,borrow = 1 - (i >> 16);
        const int difference = a - m - borrow,wide = (int8_t)a - (int8_t)m - borrow;
        int want;
        if ((a & 15) < 10 && a < 0xA0 && (m & 15) < 10 && m < 0xA0) {
            const int n = ((a >> 4) * 10 + (a & 15) - (m >> 4) * 10 - (m & 15) - borrow + 100) % 100;
            want = n / 10 * 16 + n % 10;
        } else {
            int low = (a & 15) - (m & 15) - borrow,high = (a >> 4) - (m >> 4);
            if (low < 0) { low -= 6;high--; }
            if (high < 0) high -= 6;
            want = (high & 15) << 4 | (low & 15);
        }
        const int flags = (want & CPU_P_N) | (wide < -128 || wide > 127 ? CPU_P_V : 0) | (want == 0 ? CPU_P_Z : 0) |
                          (difference >= 0 ? CPU_P_C : 0),all = CPU_P_N | CPU_P_V | CPU_P_Z | CPU_P_C;
        memory[0x1000] = 0xE9;memory[0x1001] = m;
        cpu4510.pc = 0x1000;cpu4510.a = a;cpu4510.p = CPU_P_D | CPU_P_I | (borrow ? 0 : CPU_P_C);
        cpu4510.lines = 0;cpu4510.lastCycles = 2;cpu4510.mapInhibit = false;
        CPUExecute(1);
        if (cpu4510.a != want || (cpu4510.p & all) != flags) {
            printf("Decimal $%02X - $%02X - %d : A %02X P %02X, not %02X %02X\n",a,m,borrow,cpu4510.a,cpu4510.p & all,want,flags);
            return false;
        }
    }
    printf("Decimal SBC is right for all 131,072 sums.\n");
    return true;
}

int main(int argc,char *argv[]) {
    int tests = (argc > 1) ? atoi(argv[1]) : 20000;
    srand((argc > 2) ? atoi(argv[2]) : 42);
    if (!_CompareDisassembly() || !_CheckDecimalSubtract()) return 1;
    long instructions = 0;
    int opcodeCount[256] = { 0 };

    for (int t = 0;t < tests;t++) {
        for (int i = 0;i < 0x10000;i++) memory[i] = rand() & 0xFF;                  // Same memory,
        memcpy(xmemory,memory,sizeof(memory));
        cpu4510.a = rand();cpu4510.x = rand();cpu4510.y = rand();cpu4510.z = rand(); // registers,
        cpu4510.b = rand();cpu4510.s = rand();cpu4510.sph = rand();
        cpu4510.p = rand() & ~CPU_P_B;cpu4510.pc = rand();
        cpu4510.slow = (rand() & 3) == 0;
        cpu4510.lastCycles = rand() % 3;
        cpu4510.mapInhibit = (rand() & 7) == 0;
        cpu4510.lines = 0;

        cpu65.a = cpu4510.a;cpu65.x = cpu4510.x;cpu65.y = cpu4510.y;cpu65.z = cpu4510.z;
        cpu65.bphi = cpu4510.b << 8;cpu65.s = cpu4510.s;cpu65.sphi = cpu4510.sph << 8;
        cpu65_set_pf(cpu4510.p);cpu65.pf_e = (cpu4510.p & CPU_P_E) != 0;
        cpu65.pc = cpu4510.pc;
        cpu65_set_timing(cpu4510.slow ? 0 : 1);
        cpu65.op_cycles = cpu4510.lastCycles;
        cpu65.cpu_inhibit_interrupts = cpu4510.mapInhibit;
        cpu65.irqLevel = cpu65.nmiEdge = 0;
        cpu65.multi_step_stop_trigger = 0;

        for (int n = 0;n < 40;n++) {                                                // and some instructions.
            if ((rand() & 15) == 0) {                                               // Interrupts, now and then.
                bool irq = rand() & 1;
                CPUSetIRQ(irq);cpu65.irqLevel = irq;
            }
            if ((rand() & 63) == 0) { CPUNMI();cpu65.nmiEdge = 1; }
            uint16_t pc = cpu4510.pc;uint8_t op = memory[pc];
            const bool isDecimal = (cpu4510.p & CPU_P_D) != 0;
            ours.writes = theirs.writes = ours.maps = theirs.maps = 0;
            ours.map = theirs.map = 0;
            int c1 = CPUExecute(1);
            int c2 = cpu65_step(1);
            if (!cpu4510.slow && correction[op] != 0 && c1 - c2 == correction[op]) {      // A corrected count :
                c2 = c1;cpu65.op_cycles = c1;                                       // xemu's next interrupt
            }                                                                       // check uses ours.
            if (isDecimal && _IsSubtract(op) && cpu65.pc == cpu4510.pc) {               // Checked above, so use ours.
                const uint8_t e = cpu65.pf_e;
                cpu65.a = cpu4510.a;cpu65_set_pf(cpu4510.p);cpu65.pf_e = e;
            }
            opcodeCount[op]++;instructions++;
            if (!_Compare(c1,c2)) {
                printf("Test %d, instruction %d : opcode $%02X at $%04X (%02X %02X %02X)\n",t,n,op,pc,
                       memory[pc],memory[(pc+1) & 0xFFFF],memory[(pc+2) & 0xFFFF]);
                _Show("4510");
                return 1;
            }
        }
    }
    int missing = 0;
    for (int i = 0;i < 256;i++) if (opcodeCount[i] == 0) { printf("Opcode $%02X not tested\n",i);missing++; }
    printf("Passed : %d tests, %ld instructions, %d opcodes not tested.\n",tests,instructions,missing);
    return missing != 0;
}
