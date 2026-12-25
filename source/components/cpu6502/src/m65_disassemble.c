// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      m65_disassemble.c
//      Purpose :   Disassembles one instruction of an NMOS 6502 or 8502, with the undocumented ones.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "cpu6502.h"

static const char names[] =
    "brkorajamslonoporaaslslophporaaslancnoporaaslslobplorajamslonoporaaslsloclcoranopslonoporaaslslo"
    "jsrandjamrlabitandrolrlaplpandrolancbitandrolrlabmiandjamrlanopandrolrlasecandnoprlanopandrolrla"
    "rtieorjamsrenopeorlsrsrephaeorlsralrjmpeorlsrsrebvceorjamsrenopeorlsrsreclieornopsrenopeorlsrsre"
    "rtsadcjamrranopadcrorrraplaadcrorarrjmpadcrorrrabvsadcjamrranopadcrorrraseiadcnoprranopadcrorrra"
    "nopstanopsaxstystastxsaxdeynoptxaanestystastxsaxbccstajamshastystastxsaxtyastatxstasshystashxsha"
    "ldyldaldxlaxldyldaldxlaxtayldataxlxaldyldaldxlaxbcsldajamlaxldyldaldxlaxclvldatsxlasldyldaldxlax"
    "cpycmpnopdcpcpycmpdecdcpinycmpdexsbxcpycmpdecdcpbnecmpjamdcpnopcmpdecdcpcldcmpnopdcpnopcmpdecdcp"
    "cpxsbcnopisccpxsbcinciscinxsbcnopsbccpxsbcinciscbeqsbcjamiscnopsbcinciscsedsbcnopiscnopsbcincisc";
//
//      - none, # immediate, z x w zero page (,X ,Y), a X y absolute (,X ,Y), ( (n,X), ) (n),Y, i (nn), r branch
//
static const char modes[] =
    "-(-(zzzz-#-#aaaar)-)xxxx-y-yXXXX"
    "a(-(zzzz-#-#aaaar)-)xxxx-y-yXXXX"
    "-(-(zzzz-#-#aaaar)-)xxxx-y-yXXXX"
    "-(-(zzzz-#-#iaaar)-)xxxx-y-yXXXX"
    "#(#(zzzz-#-#aaaar)-)xxww-y-yXXyy"
    "#(#(zzzz-#-#aaaar)-)xxww-y-yXXyy"
    "#(#(zzzz-#-#aaaar)-)xxxx-y-yXXXX"
    "#(#(zzzz-#-#aaaar)-)xxxx-y-yXXXX";

int M65Disassemble(uint16_t address,uint8_t (*read)(uint16_t a),char *buffer) {
    const uint8_t op = read(address),low = read(address + 1);
    const int word = low | (read(address + 2) << 8);
    static const struct { char mode;const char *text;int size; } formats[] = {
        { '-',"",1 },{ '#'," #$%02X",2 },{ 'z'," $%02X",2 },{ 'x'," $%02X,X",2 },{ 'w'," $%02X,Y",2 },{ '('," ($%02X,X)",2 },
        { ')'," ($%02X),Y",2 },{ 'a'," $%04X",3 },{ 'X'," $%04X,X",3 },{ 'y'," $%04X,Y",3 },{ 'i'," ($%04X)",3 },{ 'r'," $%04X",2 }
    };
    int n = 0;
    while (formats[n].mode != modes[op]) n++;
    memcpy(buffer,names + op * 3,3);
    const int value = (modes[op] == 'r') ? (uint16_t)(address + 2 + (int8_t)low) : (formats[n].size == 3) ? word : low;
    sprintf(buffer + 3,formats[n].text,value);
    return formats[n].size;
}
