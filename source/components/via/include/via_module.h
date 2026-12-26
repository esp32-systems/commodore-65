// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      via_module.h
//      Purpose :   VIA : an emulated WDC 65C22 Versatile Interface Adapter. Timers 1 and 2,
//                  the shift register, ports A and B with their handshake lines, and the
//                  interrupt flags, clocked by the CPU's cycles.
//      Date :      10th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

//
//      Registers (RS3-RS0).
//
#define VIA_ORB             (0x0)                                                   // Port B (IRB read)
#define VIA_ORA             (0x1)                                                   // Port A (IRA read), with handshake
#define VIA_DDRB            (0x2)                                                   // Data direction, 1 = output
#define VIA_DDRA            (0x3)
#define VIA_T1CL            (0x4)                                                   // Timer 1 counter low (read clears T1), latch low (write)
#define VIA_T1CH            (0x5)                                                   // Timer 1 counter high (write starts it)
#define VIA_T1LL            (0x6)                                                   // Timer 1 latch low
#define VIA_T1LH            (0x7)                                                   // Timer 1 latch high (write clears T1)
#define VIA_T2CL            (0x8)                                                   // Timer 2 counter low (read clears T2), latch low (write)
#define VIA_T2CH            (0x9)                                                   // Timer 2 counter high (write starts it)
#define VIA_SR              (0xA)                                                   // Shift register
#define VIA_ACR             (0xB)                                                   // Auxiliary control
#define VIA_PCR             (0xC)                                                   // Peripheral control
#define VIA_IFR             (0xD)                                                   // Interrupt flags
#define VIA_IER             (0xE)                                                   // Interrupt enable
#define VIA_ORA_NH          (0xF)                                                   // Port A, no handshake

//
//      Interrupt flag / enable bits.
//
#define VIA_INT_CA2         (0x01)
#define VIA_INT_CA1         (0x02)
#define VIA_INT_SR          (0x04)
#define VIA_INT_CB2         (0x08)
#define VIA_INT_CB1         (0x10)
#define VIA_INT_T2          (0x20)
#define VIA_INT_T1          (0x40)
#define VIA_INT_ANY         (0x80)

#define VIA_PORT_A          (0)
#define VIA_PORT_B          (1)

#define VIA_CA1             (0)                                                     // Control lines
#define VIA_CA2             (1)
#define VIA_CB1             (2)
#define VIA_CB2             (3)

//
//      A chip. A 1541 has two, so each call is given which.
//
typedef struct {
    uint64_t last;                                                                  // Time synced to.
    uint8_t orA,orB,ddrA,ddrB;                                                      // Output and direction registers.
    uint8_t inA,inB;                                                                // What drives the input pins.
    uint8_t latchA,latchB;                                                          // Input latched on CA1 / CB1 (ACR 0,1).
    uint8_t acr,pcr,ifr,ier,sr;
    uint16_t t1Latch;
    uint32_t t1Until;                                                               // Cycles until timer 1 next times out.
    bool t1Armed,pb7;                                                               // One shot : flag not yet set. PB7 out.
    bool t1Spent;                                                                   // A one shot has set it, so free running won't.
    uint8_t t2LatchLow;
    uint16_t t2Counter;
    bool t2Armed;
    bool t2Reload;                                                                  // 8-bit : low byte $FF, reloads next.
    int srBits;                                                                     // Bits left to shift, 0 stopped.
    uint32_t srWait;                                                                // Cycles until the next bit.
    bool ca1,ca2In,cb1,cb2In;                                                       // Input levels.
    bool ca2Hs,cb2Hs;                                                               // Handshake outputs (CA2,CB2 modes 4,5).
    bool cb2Shift;                                                                  // CB2 driven by the shift register.
} VIA;

//
//      'now' is the time in cycles of the VIA's clock (phi2), counting up : the 65C02's
//      clock. It must never go backwards.
//
APIX void VIAReset(VIA *v,uint64_t now);                                            // Reset (RES low) : all registers 0, timers stopped.
APIX uint8_t VIARead(VIA *v,int reg,uint64_t now);                                  // Read a register (0-15), as a CPU would.
APIX void VIAWrite(VIA *v,int reg,uint8_t data,uint64_t now);                       // Write a register (0-15), as a CPU would.
APIX bool VIAInterrupt(VIA *v,uint64_t now);                                        // true if IRQ is asserted (low).
APIX uint32_t VIACyclesToInterrupt(VIA *v,uint64_t now);                            // Cycles until IRQ may next be asserted, at most 0xFFFFFFFF.
APIX void VIASetPortInputs(VIA *v,int port,uint8_t pins,uint64_t now);              // What is driving a port's input pins (default $FF).
APIX uint8_t VIAGetPortOutputs(VIA *v,int port,uint64_t now);                       // A port's pins : outputs as driven, inputs as given.
APIX void VIASetControlLine(VIA *v,int line,bool level,uint64_t now);               // Drive CA1,CB1, or CA2,CB2 when they are inputs.
APIX bool VIAGetControlLine(VIA *v,int line,uint64_t now);                          // CA2 and CB2 (as outputs, or as given) ; CA1, CB1 as given.
