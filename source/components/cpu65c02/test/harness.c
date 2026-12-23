// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Runs Klaus Dormann's 6502 functional test and 65C02 extended opcodes
//                  test on the 65C02 core, in flat memory and in the X16's memory map :
//                  each must end on its success trap. Prints the emulated speed.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cpu65c02.h"
#include "x16_memory.h"

static uint8_t image[0x10000];

typedef struct {
    const char *file;
    uint16_t success;                                                               // Its "jmp *" when passed
} TEST;

static const TEST tests[] = {
    { "6502_functional_test.bin",0x3469 },
    { "65C02_extended_opcodes_test.bin",0x24F1 },
};

static double Now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static bool Run(const char *dir,const TEST *t,bool x16) {
    char path[512];
    snprintf(path,sizeof(path),"%s/%s",dir,t->file);
    FILE *f = fopen(path,"rb");
    if (f == NULL) { printf("Can't open %s\n",path);return false; }
    size_t n = fread(image,1,sizeof(image),f);
    fclose(f);
    if (n != sizeof(image)) { printf("%s is not 64K\n",path);return false; }
    double t0 = Now();
    uint16_t pc = DormannRun(image,x16);
    double s = Now() - t0;
    bool ok = pc == t->success;
    printf("%-34s %-5s %s at $%04X : %10llu cycles, %.3fs, %.1f MHz\n",t->file,x16 ? "X16" : "flat",
                ok ? "passed" : "FAILED",pc,(unsigned long long)c02.totalCycles,s,c02.totalCycles / s / 1e6);
    return ok;
}

int main(int argc,char *argv[]) {
    if (argc != 2) { printf("harness <directory of the test binaries>\n");return 1; }
    bool ok = true;
    for (int i = 0;i < 2;i++) {
        ok &= Run(argv[1],&tests[i],false);
        ok &= Run(argv[1],&tests[i],true);
    }
    printf(ok ? "All passed.\n" : "FAILED.\n");
    return ok ? 0 : 1;
}
