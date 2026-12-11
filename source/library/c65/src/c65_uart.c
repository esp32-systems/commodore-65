// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c65_uart.c
//      Purpose :   The 4510's UART (a 6511's), $D600-$D606.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Registers (C65 specification 2.3.6) :
//
//      $D600   data            write : to send. read : received (clears FULL and the errors)
//      $D601   status          7 XMIT DONE  6 XMIT EMPTY  5 ENDT (r/w)  4 IDLE (r/w)
//                              3 FRAME  2 PARITY  1 OVERRUN  0 RCVR FULL
//      $D602   control         7 XMIT ON  6 RCVR ON  5-4 mode  3-2 length (0 8 bits .. 3 5)
//                              1 parity on  0 even parity
//      $D603   baud lo         rate = 7.09375MHz / 16 / (count + 1)
//      $D604   baud hi
//      $D605   interrupt mask  7 XMIT IRQ  6 RCVR IRQ  5 XMIT NMI  4 RCVR NMI
//      $D606   interrupt flags (the same bits; read only)
//
//      The bytes go to (and come from) the platform's UART : on the board, UART0 on the
//      UEXT connector, set to the same speed and format ; on the PC, a TCP port (-uart).
//      Each takes as long as it would on the wire, in the C65's time : the transmitter is
//      double buffered (the data register, then the shift register), as is the receiver.
//      A byte arriving while the last is unread is lost, and OVERRUN set.
//
//      Not done : synchronous mode (sent and received as asynchronous), and line errors
//      (FRAME and PARITY are never set : the platform's UART checks those).
//
// *******************************************************************************************
// *******************************************************************************************

#include "c65_module_local.h"

#define URCLK           7093750                                                     // The baud clock (PAL), Hz
#define URCLK_PER_LINE  (URCLK / 15625)                                             // per scanline (64us) : 454

#define ST_FULL         0x01                                                        // Status bits
#define ST_OVERRUN      0x02
#define ST_IDLE         0x10
#define ST_ENDT         0x20
#define ST_EMPTY        0x40
#define ST_DONE         0x80

#define CT_PARITYEVEN   0x01                                                        // Control bits
#define CT_PARITY       0x02
#define CT_RECEIVE      0x40
#define CT_TRANSMIT     0x80

#define IN_XMIT_IRQ     0x80                                                        // Interrupt bits
#define IN_RCVR_IRQ     0x40
#define IN_XMIT_NMI     0x20
#define IN_RCVR_NMI     0x10

static uint8_t control,baudLow,baudHigh,mask,flags;
static uint8_t status;                                                              // ENDT, IDLE, errors, FULL
static uint8_t received;                                                            // The data register (received)

static bool holding;                                                                // A byte waits to be sent,
static uint8_t holdingByte;
static int32_t sendTime;                                                            // and the one being sent, until 0 (URCLKs).

static int receiveByte = -1;                                                        // A byte arriving,
static int32_t receiveTime;                                                         // until 0.

static bool setupNeeded = true;                                                     // The platform's UART needs setting.

//
//      A character's time on the wire, in URCLKs : start, data, parity, stop bits.
//
static int32_t _CharacterTime(void) {
    int bits = 1 + (8 - ((control >> 2) & 3)) + ((control & CT_PARITY) ? 1 : 0) + 1;
    return (int32_t)bits * 16 * (((baudHigh << 8) | baudLow) + 1);
}

//
//      The interrupt lines : the flags that are enabled.
//
static void _Interrupts(void) {
    uint8_t on = 0;
    if (!holding && (control & CT_TRANSMIT)) on |= IN_XMIT_IRQ | IN_XMIT_NMI;      // Ready for another byte,
    if (status & ST_FULL) on |= IN_RCVR_IRQ | IN_RCVR_NMI;                          // or one has arrived.
    flags = on & mask;
    C65UartInterrupts((flags & 0xC0) != 0,(flags & 0x30) != 0);
}

//
//      Set the platform's UART to the C65's speed and format.
//
static void _Setup(void) {
    setupNeeded = false;
    int baud = URCLK / 16 / (((baudHigh << 8) | baudLow) + 1);
    int parity = (control & CT_PARITY) ? ((control & CT_PARITYEVEN) ? 2 : 1) : 0;
    COMUartSetup(baud,8 - ((control >> 2) & 3),parity);
}

/**
 * @brief      Reset : everything off.
 */
void C65UartReset(void) {
    control = baudLow = baudHigh = mask = flags = status = received = 0;
    holding = false;sendTime = 0;
    receiveByte = -1;receiveTime = 0;
    setupNeeded = true;
    C65UartInterrupts(false,false);
}

/**
 * @brief      Read a register.
 *
 * @param[in]  reg   0-6
 */
uint8_t C65UartRead(int reg) {
    uint8_t result = 0xFF;
    switch (reg) {
        case 0:
            result = received;
            status &= ~(ST_FULL | ST_OVERRUN | 0x0C);                               // Read : not full, no errors.
            _Interrupts();
            break;
        case 1:
            result = status;
            if (sendTime == 0 && !holding) result |= ST_DONE;                       // Nothing being sent.
            if (!holding && !((status & ST_ENDT) && sendTime > 0)) result |= ST_EMPTY;
            break;
        case 2: result = control;break;
        case 3: result = baudLow;break;
        case 4: result = baudHigh;break;
        case 5: result = mask;break;
        case 6: result = flags;break;
    }
    return result;
}

/**
 * @brief      Write a register.
 *
 * @param[in]  reg   0-6
 * @param[in]  data  The value
 */
void C65UartWrite(int reg,uint8_t data) {
    switch (reg) {
        case 0:
            if (!(control & CT_TRANSMIT)) break;                                    // (The transmitter is off.)
            holdingByte = data;holding = true;                                      // (A byte already waiting is
            status &= ~ST_ENDT;                                                     // replaced.)
            break;
        case 1:
            status = (status & ~(ST_ENDT | ST_IDLE)) | (data & (ST_ENDT | ST_IDLE));
            break;
        case 2:
            if ((control ^ data) & 0x0F) setupNeeded = true;
            control = data;
            if (!(control & CT_TRANSMIT)) holding = false;
            if (!(control & CT_RECEIVE)) receiveByte = -1;
            break;
        case 3: baudLow = data;setupNeeded = true;break;
        case 4: baudHigh = data;setupNeeded = true;break;
        case 5: mask = data & 0xF0;break;
    }
    _Interrupts();
}

/**
 * @brief      A scanline has passed : move the bytes on.
 */
void C65UartUpdate(void) {
    if (!(control & (CT_TRANSMIT | CT_RECEIVE))) return;
    if (setupNeeded) _Setup();
    bool changed = false;
    if (sendTime > 0) {                                                             // Sending : finished ?
        sendTime -= URCLK_PER_LINE;
        if (sendTime <= 0) { sendTime = 0;changed = true; }
    }
    if (sendTime == 0 && holding && (control & CT_TRANSMIT)) {                      // The next, into the shift register,
        if (COMUartWrite(holdingByte)) {                                            // if the platform can take it.
            holding = false;
            sendTime = _CharacterTime();
            changed = true;
        }
    }
    if (control & CT_RECEIVE) {
        if (receiveByte < 0) {                                                      // Idle : has a byte started ?
            status &= ~ST_IDLE;                                                     // (The line is always quiet between.)
            receiveByte = COMUartRead();
            if (receiveByte >= 0) receiveTime = _CharacterTime();
        }
        if (receiveByte >= 0) {                                                     // Arriving : arrived ?
            receiveTime -= URCLK_PER_LINE;
            if (receiveTime <= 0) {
                if (status & ST_FULL) {                                             // The last is unread : this is lost.
                    status |= ST_OVERRUN;
                } else {
                    int unused = (control >> 2) & 3;                                // (Unused bits are high.)
                    received = (uint8_t)((receiveByte & (0xFF >> unused)) | (0xFF00 >> unused));
                    status |= ST_FULL;
                }
                receiveByte = -1;
                changed = true;
            }
        }
    }
    if (changed) _Interrupts();
}
