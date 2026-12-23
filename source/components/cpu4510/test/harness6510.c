// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness6510.c
//      Purpose :   Tests the 6510 core against SingleStepTests' 6502 (every opcode).
//      Date :      source/components/cpu4510/
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each file is one opcode's tests, turned into numbers by fetch6510.py : the registers and
//      memory before and after, the writes in order, and the cycles. JAMs only have to stop.
//
//          harness6510 <directory>
//

#include "cpu_module.h"

static uint8_t memory[0x10000];
static uint32_t writes[16];
static int writeCount;

static void _Write(uint16_t a,uint8_t d) {
    memory[a] = d;
    if (writeCount < 16) writes[writeCount] = (a << 8) | d;
    writeCount++;
}

#define CPU6510_READ(a)             memory[a]
#define CPU6510_FETCH(a)            memory[(uint16_t)(a)]
#define CPU6510_WRITE(a,d)          _Write(a,d)
#define CPU6510_WRITE_RMW(a,o,d)    { _Write(a,o);_Write(a,d); }
#include "cpu6510_execute.h"

bool CPUIs6510(uint16_t address) { return true; }

int main(int argc,char *argv[]) {
    int total = 0,failedOpcodes = 0;
    for (int op = 0;op < 256;op++) {
        char name[512];
        snprintf(name,sizeof(name),"%s/%02x.txt",argv[1],op);
        FILE *f = fopen(name,"r");
        if (f == NULL) { printf("No tests : %s\n",name);return 1; }
        unsigned r[6],e[6],a,d;int n,cycles,tests = 0,failed = 0;
        while (fscanf(f,"%u %u %u %u %u %u",&r[0],&r[1],&r[2],&r[3],&r[4],&r[5]) == 6) {
            memset(&cpu4510,0,sizeof(cpu4510));
            cpu4510.pc = r[0];cpu4510.s = r[1];cpu4510.a = r[2];cpu4510.x = r[3];cpu4510.y = r[4];cpu4510.p = r[5];
            cpu4510.slow = true;
            if (fscanf(f,"%d",&n) != 1) return 1;
            while (n-- > 0) { if (fscanf(f,"%u %u",&a,&d) != 2) return 1;memory[a] = d; }
            writeCount = 0;
            int c = CPU6510Execute(1);
            bool jam = cpu4510.jammed,ok = true;
            for (int i = 0;i < 6;i++) if (fscanf(f,"%u",&e[i]) != 1) return 1;
            if (cpu4510.pc != e[0] || cpu4510.s != e[1] || cpu4510.a != e[2] || cpu4510.x != e[3] || cpu4510.y != e[4] ||
                ((cpu4510.p ^ e[5]) & 0xCF) != 0) ok = false;
            if (fscanf(f,"%d",&n) != 1) return 1;
            while (n-- > 0) { if (fscanf(f,"%u %u",&a,&d) != 2) return 1;if (memory[a] != d) ok = false; }
            if (fscanf(f,"%d",&n) != 1) return 1;
            if (n != writeCount) ok = false;
            for (int i = 0;i < n;i++) { if (fscanf(f,"%u %u",&a,&d) != 2) return 1;if (writes[i] != ((a << 8) | d)) ok = false; }
            if (fscanf(f,"%d",&cycles) != 1) return 1;
            if (c != cycles) ok = false;
            if ((op & 0x1F) == 0x12 || op == 0x02 || op == 0x22 || op == 0x42 || op == 0x62) ok = jam;
            else if (jam) ok = false;
            if (!ok && failed++ == 0) {
                printf("$%02X : PC:%04X S:%02X A:%02X X:%02X Y:%02X P:%02X, %d cycles, should be PC:%04X S:%02X A:%02X X:%02X Y:%02X P:%02X, %d\n",
                       op,cpu4510.pc,cpu4510.s,cpu4510.a,cpu4510.x,cpu4510.y,cpu4510.p & 0xCF,c,e[0],e[1],e[2],e[3],e[4],e[5] & 0xCF,cycles);
            }
            tests++;
        }
        fclose(f);
        if (tests == 0) { printf("$%02X : no tests\n",op);failed = 1; }
        if (failed) { printf("$%02X : %d of %d wrong\n",op,failed,tests);failedOpcodes++; }
        total += tests;
    }
    printf("6510 %s : %d tests, %d opcodes wrong.\n",failedOpcodes ? "FAILED" : "passed",total,failedOpcodes);
    return failedOpcodes != 0;
}
