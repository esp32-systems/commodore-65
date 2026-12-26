// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      via.c
//      Purpose :   An emulated 65C22 (R65C22) VIA, clocked by the CPU's cycles.
//      Date :      10th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The VIA is brought up to date ("synced") only when it is used : each call gives the
//      time in cycles, and the timers and shift register are moved on by the cycles since
//      the last one, in a few sums rather than a cycle at a time.
//
//      Timer 1 : counts down from the value written ; the cycle after 0 it shows $FFFF and
//      sets its flag, then reloads from the latch, so free running it times out every
//      latch + 2 cycles (the first after latch + 1, from the write). One shot, it reloads
//      and carries on counting too, but sets the flag (and PB7) only once per write. Once it
//      has, turning on free running doesn't set it again until the timer is written. (The
//      Oric's ROM needs that, after CLOAD.)
//
//      Timer 2 : one shot, counts down, sets its flag once going past 0, then carries on
//      from $FFFF. Counting pulses (ACR bit 5), it counts falling edges on PB6 and sets
//      its flag once going past 0, so after N+1 pulses. While it clocks the shift register
//      (modes 1, 4, 5) it is two 8-bit counters, as MAME has it : the low byte counts down
//      to 0, shows $FF for a cycle as it borrows from the high byte, then reloads from the
//      low latch ; the flag is set when the high byte borrows past 0.
//
//      The shift register : one bit every 2 cycles (phi2 modes) or every 2 * (T2 latch
//      low + 2) cycles (T2 modes), or on CB1's edges (external clock : in on the rising
//      edge, out on the falling one). Shifting out puts bit 7 on CB2 and rotates it into
//      bit 0. The T2 rate uses the latch, not timer 2 itself, which carries on as usual.
//      Mode 7 (out on CB1) does not stop after 8 bits : it sets the flag every 8. Mode 0
//      (disabled) still shifts in on CB1's rising edge, with no flag.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "via_module.h"

#define T1_FREE()       (v->acr & 0x40)                                             // Timer 1 free running
#define T1_PB7()        (v->acr & 0x80)                                             // Timer 1 drives PB7
#define T2_PULSES()     (v->acr & 0x20)                                             // Timer 2 counts PB6
#define SR_MODE()       ((v->acr >> 2) & 7)
#define T2_8BIT()       (!T2_PULSES() && (SR_MODE() == 1 || SR_MODE() == 4 || SR_MODE() == 5))
#define CA2_MODE()      ((v->pcr >> 1) & 7)
#define CB2_MODE()      ((v->pcr >> 5) & 7)

/**
 * @return     Cycles a bit takes to shift, in the shift register's timed modes.
 */
static uint32_t _SRPeriod(VIA *v) {
    int mode = SR_MODE();
    return (mode == 2 || mode == 6) ? 2 : 2 * ((uint32_t)v->t2LatchLow + 2);
}

/**
 * @return     Cycles until timer 2's flag would be set, counting time (it may already
 *             have been).
 */
static uint64_t _T2ToFlag(VIA *v) {
    if (!T2_8BIT()) return (uint64_t)v->t2Counter + 1;
    uint64_t period = (uint64_t)v->t2LatchLow + 2;
    uint64_t borrow = v->t2Reload ? period : (uint64_t)(v->t2Counter & 0xFF) + 1;   // To the next high byte borrow.
    return borrow + (uint64_t)(v->t2Counter >> 8) * period;
}

/**
 * @brief      Move timer 2 on, counting time, by some cycles.
 *
 * @param[in]  d     The cycles.
 */
static void _T2Advance(VIA *v,uint64_t d) {
    if (!T2_8BIT()) {
        v->t2Counter = (uint16_t)(v->t2Counter - d);
        return;
    }
    uint32_t period = (uint32_t)v->t2LatchLow + 2;
    uint64_t borrow = v->t2Reload ? period : (uint64_t)(v->t2Counter & 0xFF) + 1;
    uint8_t high = v->t2Counter >> 8,low;
    if (d < borrow) {
        low = v->t2Reload ? (uint8_t)(v->t2LatchLow - (d - 1)) : (uint8_t)((v->t2Counter & 0xFF) - d);
        v->t2Reload = false;
    } else {
        uint64_t past = d - borrow;
        uint32_t r = (uint32_t)(past % period);
        high = (uint8_t)(high - (1 + past / period));
        v->t2Reload = (r == 0);
        low = v->t2Reload ? 0xFF : (uint8_t)(v->t2LatchLow - (r - 1));
    }
    v->t2Counter = (uint16_t)((high << 8) | low);
}

/**
 * @brief      Shift one bit, setting the flag when the eighth has gone (not in mode 4,
 *             which carries on rotating).
 */
static void _SRShift(VIA *v) {
    int mode = SR_MODE();
    if (mode >= 4) {                                                                // Out : bit 7 to CB2, rotated round.
        v->cb2Shift = (v->sr & 0x80) != 0;
        v->sr = (uint8_t)((v->sr << 1) | (v->sr >> 7));
    } else {                                                                        // In : CB2 into bit 0.
        v->sr = (uint8_t)((v->sr << 1) | (v->cb2In ? 1 : 0));
    }
    if (mode == 0 || mode == 4) return;                                             // No counting, no flag.
    if (--v->srBits == 0) {
        v->ifr |= VIA_INT_SR;
        if (mode == 7) v->srBits = 8;                                               // Carries on.
    }
}

/**
 * @brief      Start shifting, as reading or writing the shift register does.
 */
static void _SRStart(VIA *v) {
    v->ifr &= ~VIA_INT_SR;
    v->srBits = (SR_MODE() != 0) ? 8 : 0;
    v->srWait = _SRPeriod(v);
}

/**
 * @brief      Move the timers and the shift register on to a time.
 *
 * @param[in]  now   The time, in cycles.
 */
static void _Sync(VIA *v,uint64_t now) {
    if (now <= v->last) return;
    uint64_t d = now - v->last;
    v->last = now;
    //
    //      Timer 1.
    //
    if (d < v->t1Until) {
        v->t1Until -= (uint32_t)d;
    } else {
        uint32_t period = (uint32_t)v->t1Latch + 2;
        uint64_t past = d - v->t1Until;                                             // Cycles since the first time out.
        uint64_t count = 1 + past / period;                                         // Time outs.
        v->t1Until = period - (uint32_t)(past % period);
        if (T1_FREE() && !v->t1Spent) {
            v->ifr |= VIA_INT_T1;
            if (count & 1) v->pb7 = !v->pb7;
        } else if (!T1_FREE()) {
            if (v->t1Armed) { v->ifr |= VIA_INT_T1;v->pb7 = true;v->t1Spent = true; }
            v->t1Armed = false;
        }
    }
    //
    //      Timer 2, unless it counts pulses.
    //
    if (!T2_PULSES()) {
        if (v->t2Armed && d >= _T2ToFlag(v)) {
            v->ifr |= VIA_INT_T2;
            v->t2Armed = false;
        }
        _T2Advance(v,d);
    }
    //
    //      The shift register, in its timed modes.
    //
    int mode = SR_MODE();
    if (mode != 0 && mode != 3 && mode != 7 && (v->srBits > 0 || mode == 4)) {
        uint32_t period = _SRPeriod(v);
        if (d < v->srWait) {
            v->srWait -= (uint32_t)d;
        } else {
            uint64_t past = d - v->srWait;
            uint64_t bits = 1 + past / period;
            v->srWait = period - (uint32_t)(past % period);
            if (mode == 4) bits = (bits - 1) % 8 + 1;                               // Rotating : 8 bits is where it started.
            while (bits-- > 0 && (v->srBits > 0 || mode == 4)) _SRShift(v);
        }
    }
}

/**
 * @return     Timer 1's counter, as read : $FFFF the cycle after it times out.
 */
static uint16_t _T1Counter(VIA *v) {
    if (v->t1Until == (uint32_t)v->t1Latch + 2) return 0xFFFF;
    return (uint16_t)(v->t1Until - 1);
}

/**
 * @brief      Read or write port A (ORA, not ORA_NH) : clears CA1 and CA2 (unless CA2 is
 *             independent), and handshake / pulse output sets CA2 low.
 */
static void _PortAAccess(VIA *v) {
    int mode = CA2_MODE();
    v->ifr &= ~VIA_INT_CA1;
    if (mode != 1 && mode != 3) v->ifr &= ~VIA_INT_CA2;
    if (mode == 4) v->ca2Hs = false;                                                // Low until CA1's active edge.
}

/**
 * @brief      Read or write port B : clears CB1 and CB2 (unless CB2 is independent).
 *
 * @param[in]  write  true on a write, which is what CB2's handshake output follows.
 */
static void _PortBAccess(VIA *v,bool write) {
    int mode = CB2_MODE();
    v->ifr &= ~VIA_INT_CB1;
    if (mode != 1 && mode != 3) v->ifr &= ~VIA_INT_CB2;
    if (write && mode == 4) v->cb2Hs = false;                                       // Low until CB1's active edge.
}

/**
 * @return     Port A's pins.
 */
static uint8_t _PinsA(VIA *v) {
    return (v->orA & v->ddrA) | (v->inA & ~v->ddrA);
}

/**
 * @return     Port B's pins, PB7 from timer 1 when it drives it.
 */
static uint8_t _PinsB(VIA *v) {
    uint8_t pins = (v->orB & v->ddrB) | (v->inB & ~v->ddrB);
    if (T1_PB7()) pins = (pins & 0x7F) | (v->pb7 ? 0x80 : 0);
    return pins;
}

/**
 * @brief      Reset (RES low) : the registers 0, so ports in, interrupts off. Neither timer
 *             is running (flags only once written).
 *
 * @param[in]  now   The time, in cycles.
 */
void VIAReset(VIA *v,uint64_t now) {
    memset(v,0,sizeof(VIA));
    v->last = now;
    v->inA = v->inB = 0xFF;
    v->ca1 = v->ca2In = v->cb1 = v->cb2In = true;
    v->ca2Hs = v->cb2Hs = true;
    v->t1Latch = 0xFFFF;v->t1Until = 0x10000;
    v->t2Counter = 0xFFFF;
    v->pb7 = true;
}

/**
 * @brief      Read a register.
 *
 * @param[in]  reg   Register, 0-15 (RS3-RS0)
 * @param[in]  now   The time, in cycles.
 *
 * @return     The byte read.
 */
uint8_t VIARead(VIA *v,int reg,uint64_t now) {
    _Sync(v,now);
    switch (reg & 15) {
        case VIA_ORB: {
            uint8_t inputs = (v->acr & 0x02) ? v->latchB : _PinsB(v);
            uint8_t value = (v->orB & v->ddrB) | (inputs & ~v->ddrB);
            if (T1_PB7()) value = (value & 0x7F) | (v->pb7 ? 0x80 : 0);
            _PortBAccess(v,false);
            return value;
        }
        case VIA_ORA:
            _PortAAccess(v);
            /* fall through */
        case VIA_ORA_NH:
            return (v->acr & 0x01) ? v->latchA : _PinsA(v);
        case VIA_DDRB:  return v->ddrB;
        case VIA_DDRA:  return v->ddrA;
        case VIA_T1CL:
            v->ifr &= ~VIA_INT_T1;
            return _T1Counter(v) & 0xFF;
        case VIA_T1CH:  return _T1Counter(v) >> 8;
        case VIA_T1LL:  return v->t1Latch & 0xFF;
        case VIA_T1LH:  return v->t1Latch >> 8;
        case VIA_T2CL:
            v->ifr &= ~VIA_INT_T2;
            return v->t2Counter & 0xFF;
        case VIA_T2CH:  return v->t2Counter >> 8;
        case VIA_SR: {
            uint8_t value = v->sr;
            _SRStart(v);
            return value;
        }
        case VIA_ACR:   return v->acr;
        case VIA_PCR:   return v->pcr;
        case VIA_IFR:   return v->ifr | ((v->ifr & v->ier & 0x7F) ? VIA_INT_ANY : 0);
        case VIA_IER:   return v->ier | 0x80;
    }
    return 0xFF;
}

/**
 * @brief      Write a register.
 *
 * @param[in]  reg   Register, 0-15 (RS3-RS0)
 * @param[in]  data  The byte written.
 * @param[in]  now   The time, in cycles.
 */
void VIAWrite(VIA *v,int reg,uint8_t data,uint64_t now) {
    _Sync(v,now);
    switch (reg & 15) {
        case VIA_ORB:
            v->orB = data;
            _PortBAccess(v,true);
            break;
        case VIA_ORA:
            _PortAAccess(v);
            /* fall through */
        case VIA_ORA_NH:
            v->orA = data;
            break;
        case VIA_DDRB:  v->ddrB = data;break;
        case VIA_DDRA:  v->ddrA = data;break;
        case VIA_T1CL:
        case VIA_T1LL:
            v->t1Latch = (v->t1Latch & 0xFF00) | data;
            break;
        case VIA_T1CH:                                                              // Load and start timer 1.
            v->t1Latch = (v->t1Latch & 0x00FF) | (data << 8);
            v->t1Until = (uint32_t)v->t1Latch + 1;
            v->ifr &= ~VIA_INT_T1;
            v->t1Armed = true;v->t1Spent = false;
            if (v->acr & 0x80) v->pb7 = false;
            break;
        case VIA_T1LH:
            v->t1Latch = (v->t1Latch & 0x00FF) | (data << 8);
            v->ifr &= ~VIA_INT_T1;
            break;
        case VIA_T2CL:
            v->t2LatchLow = data;
            break;
        case VIA_T2CH:                                                              // Load and start timer 2.
            v->t2Counter = v->t2LatchLow | (data << 8);
            v->t2Reload = false;
            v->ifr &= ~VIA_INT_T2;
            v->t2Armed = true;
            break;
        case VIA_SR:
            v->sr = data;
            _SRStart(v);
            break;
        case VIA_ACR:
            if ((data & 0x80) && !(v->acr & 0x80)) v->pb7 = !v->t1Armed;            // Low while a one shot is running.
            v->acr = data;
            if (SR_MODE() == 0) v->srBits = 0;
            if (!T2_8BIT()) v->t2Reload = false;
            break;
        case VIA_PCR:
            v->pcr = data;
            break;
        case VIA_IFR:
            v->ifr &= ~(data & 0x7F);
            break;
        case VIA_IER:
            if (data & 0x80) v->ier |= (data & 0x7F);
            else v->ier &= ~(data & 0x7F);
            break;
    }
}

/**
 * @param[in]  now   The time, in cycles.
 *
 * @return     true if IRQ is asserted : a flag set whose interrupt is enabled.
 */
bool VIAInterrupt(VIA *v,uint64_t now) {
    _Sync(v,now);
    return (v->ifr & v->ier & 0x7F) != 0;
}

/**
 * @brief      How long the CPU can run before IRQ may be asserted, by the timers or the
 *             shift register (the control lines are not known ahead).
 *
 * @param[in]  now   The time, in cycles.
 *
 * @return     Cycles, 0 if it is asserted now, 0xFFFFFFFF if nothing is due.
 */
uint32_t VIACyclesToInterrupt(VIA *v,uint64_t now) {
    _Sync(v,now);
    if (v->ifr & v->ier & 0x7F) return 0;
    uint32_t next = 0xFFFFFFFF;
    if ((v->ier & VIA_INT_T1) && (T1_FREE() ? !v->t1Spent : v->t1Armed)) {
        if (v->t1Until < next) next = v->t1Until;
    }
    if ((v->ier & VIA_INT_T2) && v->t2Armed && !T2_PULSES()) {
        uint64_t t2 = _T2ToFlag(v);
        if (t2 < next) next = (uint32_t)t2;
    }
    int mode = SR_MODE();
    if ((v->ier & VIA_INT_SR) && v->srBits > 0 && mode != 3 && mode != 7 && mode != 4) {
        uint32_t sr = v->srWait + (uint32_t)(v->srBits - 1) * _SRPeriod(v);
        if (sr < next) next = sr;
    }
    return next;
}

/**
 * @brief      Set what is driving a port's input pins. On port B, with timer 2 counting
 *             pulses, a falling edge on PB6 counts one.
 *
 * @param[in]  port  VIA_PORT_A or VIA_PORT_B
 * @param[in]  pins  The levels, 1 high. Bits that are outputs are ignored.
 * @param[in]  now   The time, in cycles.
 */
void VIASetPortInputs(VIA *v,int port,uint8_t pins,uint64_t now) {
    _Sync(v,now);
    if (port == VIA_PORT_A) {
        v->inA = pins;
        return;
    }
    bool fall = (v->inB & 0x40) && !(pins & 0x40) && !(v->ddrB & 0x40);
    v->inB = pins;
    if (fall && T2_PULSES()) {
        v->t2Counter--;
        if (v->t2Counter == 0xFFFF && v->t2Armed) {                                 // Past 0.
            v->ifr |= VIA_INT_T2;
            v->t2Armed = false;
        }
    }
}

/**
 * @param[in]  port  VIA_PORT_A or VIA_PORT_B
 * @param[in]  now   The time, in cycles.
 *
 * @return     The port's pins : outputs as the VIA drives them, inputs as set.
 */
uint8_t VIAGetPortOutputs(VIA *v,int port,uint64_t now) {
    _Sync(v,now);
    return (port == VIA_PORT_A) ? _PinsA(v) : _PinsB(v);
}

/**
 * @brief      Drive a control line. CA1 and CB1 set their flags on the edge PCR picks (and
 *             latch the port, end a handshake, or clock the shift register). CA2 and CB2,
 *             when PCR makes them inputs, set their flags on the edge it picks.
 *
 * @param[in]  line   VIA_CA1, VIA_CA2, VIA_CB1 or VIA_CB2
 * @param[in]  level  true high.
 * @param[in]  now    The time, in cycles.
 */
void VIASetControlLine(VIA *v,int line,bool level,uint64_t now) {
    _Sync(v,now);
    switch (line) {
        case VIA_CA1: {
            bool active = (v->pcr & 0x01) ? (!v->ca1 && level) : (v->ca1 && !level);
            v->ca1 = level;
            if (active) {
                v->ifr |= VIA_INT_CA1;
                v->latchA = _PinsA(v);
                if (CA2_MODE() == 4) v->ca2Hs = true;
            }
            break;
        }
        case VIA_CA2: {
            int mode = CA2_MODE();
            bool rise = !v->ca2In && level,fall = v->ca2In && !level;
            v->ca2In = level;
            if (mode < 4 && ((mode >= 2) ? rise : fall)) v->ifr |= VIA_INT_CA2;
            break;
        }
        case VIA_CB1: {
            bool rise = !v->cb1 && level,fall = v->cb1 && !level;
            bool active = (v->pcr & 0x10) ? rise : fall;
            v->cb1 = level;
            if (active) {
                v->ifr |= VIA_INT_CB1;
                v->latchB = _PinsB(v);
                if (CB2_MODE() == 4) v->cb2Hs = true;
            }
            int mode = SR_MODE();                                                   // External shift clock.
            if ((mode == 0 && rise) || (v->srBits > 0 && ((mode == 3 && rise) || (mode == 7 && fall)))) _SRShift(v);
            break;
        }
        case VIA_CB2: {
            int mode = CB2_MODE();
            bool rise = !v->cb2In && level,fall = v->cb2In && !level;
            v->cb2In = level;
            if (SR_MODE() == 0 && mode < 4 && ((mode >= 2) ? rise : fall)) v->ifr |= VIA_INT_CB2;
            break;
        }
    }
}

/**
 * @param[in]  line  VIA_CA1, VIA_CA2, VIA_CB1 or VIA_CB2
 * @param[in]  now   The time, in cycles.
 *
 * @return     The line's level. CA2 and CB2 as outputs : low or high (modes 6,7), the
 *             handshake (mode 4 ; mode 5's pulse is too short to see, so high), or CB2
 *             shifting out. Otherwise as last set.
 */
bool VIAGetControlLine(VIA *v,int line,uint64_t now) {
    _Sync(v,now);
    switch (line) {
        case VIA_CA1:   return v->ca1;
        case VIA_CB1:   return v->cb1;
        case VIA_CA2: {
            int mode = CA2_MODE();
            if (mode < 4) return v->ca2In;
            return (mode == 4) ? v->ca2Hs : (mode != 6);
        }
        case VIA_CB2: {
            int sr = SR_MODE();
            if (sr >= 4) return v->cb2Shift;
            int mode = CB2_MODE();
            if (sr != 0 || mode < 4) return v->cb2In;
            return (mode == 4) ? v->cb2Hs : (mode != 6);
        }
    }
    return true;
}
