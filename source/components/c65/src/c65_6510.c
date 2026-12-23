// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_6510.c
//      Purpose :   The 6510 core, for programs in C64 mode.
//      Date :      source/components/cpu4510/
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Apart from c65_machine.c, as linker.lf puts that in internal RAM. This stays in flash :
//      at 1MHz it need not be fast.
//

#include "c65_module_local.h"
#include "cpu_module.h"

#define CPU6510_READ(a)             C65ReadCPU(a)
#define CPU6510_FETCH(a)            C65FetchCPU(a)
#define CPU6510_WRITE(a,d)          C65WriteCPU(a,d)
#define CPU6510_WRITE_RMW(a,o,d)    C65WriteCPUTwice(a,o,d)
#define CPU6510_JAM(a)              LOG("6510 : stopped by a JAM at $%04X",a)
#include "cpu6510_execute.h"
