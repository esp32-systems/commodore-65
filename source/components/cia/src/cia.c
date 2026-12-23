// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cia.c
//      Purpose :   MOS 6526 CIA emulation.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's CIA emulation (cia6526.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later.
//
// *******************************************************************************************
// *******************************************************************************************

#include "cia_module.h"

/**
 * @brief      Set bit 7 of the interrupt flags if an enabled one is set, and the interrupt
 *             line with it.
 */
static void _CIACheckInterrupt(CIASTATE *cia) {
    bool on = (cia->icrMask & cia->icrData & 31) != 0;
    if (on) cia->icrData |= 0x80; else cia->icrData &= 0x7F;
    if (on != cia->interrupt) {
        cia->interrupt = on;
        cia->setInterrupt(on);
    }
}

static void _CIASetFlags(CIASTATE *cia,uint8_t flags) {
    cia->icrData |= flags & 31;
    _CIACheckInterrupt(cia);
}

static void _DefaultOut(uint8_t data) {}
static uint8_t _DefaultIn(void) { return 0xFF; }
static void _DefaultInterrupt(bool asserted) {}

/**
 * @brief      Set up a CIA, and reset it.
 *
 * @param      cia           The CIA
 * @param[in]  outA, outB    Called when a port is written (NULL : nothing)
 * @param[in]  inA, inB      Called when a port is read (NULL : $FF)
 * @param[in]  setInterrupt  Called when the interrupt line changes (NULL : nothing)
 */
void CIAInitialise(CIASTATE *cia,void (*outA)(uint8_t),void (*outB)(uint8_t),
                   uint8_t (*inA)(void),uint8_t (*inB)(void),void (*setInterrupt)(bool)) {
    cia->outA = outA ? outA : _DefaultOut;
    cia->outB = outB ? outB : _DefaultOut;
    cia->inA = inA ? inA : _DefaultIn;
    cia->inB = inB ? inB : _DefaultIn;
    cia->setInterrupt = setInterrupt ? setInterrupt : _DefaultInterrupt;
    CIAReset(cia);
}

/**
 * @brief      Reset a CIA : everything zero, the interrupt off.
 */
void CIAReset(CIASTATE *cia) {
    cia->pra = cia->prb = cia->ddra = cia->ddrb = 0;
    cia->timerA = cia->timerB = 0;
    cia->cra = cia->crb = 0;
    cia->latchAL = cia->latchAH = cia->latchBL = cia->latchBH = 0;
    cia->icrMask = cia->icrData = 0;
    cia->sdr = 0;
    for (int i = 0;i < 4;i++) cia->tod[i] = cia->todAlarm[i] = 0;
    cia->interrupt = false;
    cia->setInterrupt(false);
}

/**
 * @brief      Read a register
 *
 * @param      cia   The CIA
 * @param[in]  reg   Register (0-15)
 *
 * @return     Its value. Reading the interrupt flags clears them.
 */
KEEPINRAM(uint8_t CIARead(CIASTATE *cia,int reg)) {
    uint8_t temp;
    switch (reg & 15) {
        case 0:     return cia->inA();
        case 1:     return cia->inB();
        case 2:     return cia->ddra;
        case 3:     return cia->ddrb;
        case 4:     return cia->timerA & 0xFF;
        case 5:     return (cia->timerA >> 8) & 0xFF;
        case 6:     return cia->timerB & 0xFF;
        case 7:     return (cia->timerB >> 8) & 0xFF;
        case 8:     return cia->tod[0];
        case 9:     return cia->tod[1];
        case 10:    return cia->tod[2];
        case 11:    return cia->tod[3];
        case 12:    return cia->sdr;
        case 13:
            temp = cia->icrData;
            cia->icrData = 0;
            _CIACheckInterrupt(cia);
            return temp;
        case 14:    return cia->cra;
        default:    return cia->crb;
    }
}

/**
 * @brief      Write a register
 *
 * @param      cia   The CIA
 * @param[in]  reg   Register (0-15)
 * @param[in]  data  The value
 */
KEEPINRAM(void CIAWrite(CIASTATE *cia,int reg,uint8_t data)) {
    switch (reg & 15) {
        case 0:     cia->pra = data;cia->outA(data);break;
        case 1:     cia->prb = data;cia->outB(data);break;
        case 2:     if (cia->ddra != data) { cia->ddra = data;cia->outA(cia->pra); } break;
        case 3:     if (cia->ddrb != data) { cia->ddrb = data;cia->outB(cia->prb); } break;
        case 4:     cia->latchAL = data;break;
        case 5:                                                                     // The high latch loads a stopped timer.
            cia->latchAH = data;
            if (!(cia->cra & 1) || (cia->cra & 16)) cia->timerA = cia->latchAL | (cia->latchAH << 8);
            break;
        case 6:     cia->latchBL = data;break;
        case 7:
            cia->latchBH = data;
            if (!(cia->crb & 1) || (cia->crb & 16)) cia->timerB = cia->latchBL | (cia->latchBH << 8);
            break;
        case 8:     if (cia->crb & 0x80) cia->todAlarm[0] = data & 15; else cia->tod[0] = data & 15; break;
        case 9:     if (cia->crb & 0x80) cia->todAlarm[1] = data & 127; else cia->tod[1] = data & 127; break;
        case 10:    if (cia->crb & 0x80) cia->todAlarm[2] = data & 127; else cia->tod[2] = data & 127; break;
        case 11:    if (cia->crb & 0x80) cia->todAlarm[3] = data; else cia->tod[3] = data; break;
        case 12:                                                                    // Serial out : sent at once.
            cia->sdr = data;
            if (cia->cra & 0x40) _CIASetFlags(cia,8);
            break;
        case 13:                                                                    // Interrupt mask : bit 7 sets or clears.
            if (data & 0x80) cia->icrMask |= data & 31; else cia->icrMask &= ~(data & 31);
            _CIACheckInterrupt(cia);
            break;
        case 14:
            cia->cra = data;
            if (data & 16) {                                                        // Force load (a strobe, reads as 0).
                cia->cra &= ~16;
                cia->timerA = cia->latchAL | (cia->latchAH << 8);
            }
            break;
        case 15:
            cia->crb = data;
            if (data & 16) {
                cia->crb &= ~16;
                cia->timerB = cia->latchBL | (cia->latchBH << 8);
            }
            break;
    }
}

/**
 * @brief      Count a timer down, as the 6526 does : from its latch to 0, then it underflows
 *             and reloads the latch, so it underflows every latch + 1 cycles. (A timer set
 *             to one frame's cycles less one, as games and demos do, then stays in step
 *             with the screen.)
 *
 * @param      timer    The counter
 * @param[in]  latch    Its latch
 * @param[in]  count    Cycles (or timer A underflows) passed
 * @param[in]  oneShot  Stops after its underflow
 *
 * @return     The underflows (0 if none)
 */
static int _CountDown(int32_t *timer,int latch,int count,bool oneShot) {
    *timer -= count;
    if (*timer >= 0) return 0;
    if (oneShot) { *timer = latch;return 1; }
    int period = latch + 1;
    int underflows = (-*timer + period - 1) / period;
    *timer += underflows * period;
    return underflows;
}

/**
 * @brief      Run the timers.
 *
 * @param      cia     The CIA
 * @param[in]  cycles  Cycles (of the 1MHz clock) passed
 */
KEEPINRAM(void CIATick(CIASTATE *cia,int cycles)) {
    int underflowsA = 0;
    if (cia->cra & 1) {                                                             // Timer A
        underflowsA = _CountDown(&cia->timerA,cia->latchAL | (cia->latchAH << 8),cycles,(cia->cra & 8) != 0);
        if (underflowsA > 0) {
            _CIASetFlags(cia,1);
            if (cia->cra & 8) cia->cra &= ~1;                                       // One shot : stops.
        }
    }
    if (cia->crb & 1) {                                                             // Timer B : counting timer A's
        int count = (cia->crb & 0x40) ? underflowsA : cycles;                       // underflows, or the clock.
        if (count > 0 && _CountDown(&cia->timerB,cia->latchBL | (cia->latchBH << 8),count,(cia->crb & 8) != 0) > 0) {
            _CIASetFlags(cia,2);
            if (cia->crb & 8) cia->crb &= ~1;
        }
    }
}

/**
 * @brief      Set the time of day clock (12 hour, BCD) from a time.
 *
 * @param      cia   The CIA
 * @param[in]  ms    Milliseconds since midnight
 */
void CIASetTimeOfDay(CIASTATE *cia,uint32_t ms) {
    #define BCD(n) ((((n) / 10) << 4) | ((n) % 10))
    uint32_t s = ms / 1000,h = (s / 3600) % 24;
    cia->tod[0] = (ms / 100) % 10;
    cia->tod[1] = BCD(s % 60);
    cia->tod[2] = BCD((s / 60) % 60);
    cia->tod[3] = BCD((h % 12 == 0) ? 12 : h % 12) | ((h >= 12) ? 0x80 : 0);
    #undef BCD
}
