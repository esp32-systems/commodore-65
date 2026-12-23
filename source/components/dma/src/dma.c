// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dma.c
//      Purpose :   C65 DMA controller ("DMAgic", F018A or F018B) emulation.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Adapted from xemu's (targets/c65/dma65.c), by LGB (Gabor Lenart),
//      https://github.com/lgblgblgb/xemu, GPL v2 or later. As xemu's : COPY and FILL as
//      specified, MIX and SWAP as best guessed, no interrupt, and the timing is
//      approximate. The CPU is stopped while a job runs, which is done a byte at a time (or,
//      copying or filling plain memory, a line's worth at a time), so the rest of the machine
//      (the display) carries on.
//
//      Modulo (rectangular) addressing is as the C65 specification (4.3, 4.5.2) describes it,
//      which xemu (where it is an option) and the MEGA65 (which ignores it) don't follow :
//
//      -   A channel is in modulo mode if its MOD bit is set (F018B : sub command bit 0 for
//          the source, bit 2 the destination ; F018A : bit 5 of its bank byte), and HOLD
//          isn't (both are XY_MOD mode, which isn't done : it holds).
//      -   If either is, the count is columns (low byte) by rows (high byte), 0 being 256.
//      -   A modulo channel steps by 1 (or -1) inside a row ; from a row's last byte to the
//          next row's first, it steps by the modulo (or -modulo) instead. So a rectangle
//          C wide on a screen W wide has a modulo of W - C + 1, as the specification's
//          example has. A linear channel steps by 1 throughout, a held one stays.
//      -   FILL uses it for the destination, as the specification's example does.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "dma_module.h"

enum { OP_COPY,OP_MIX,OP_SWAP,OP_FILL };

typedef struct {
    uint32_t addr,base,mask;                                                        // Address is (addr & mask) | base
    int step;                                                                       // 1, -1 or 0 (hold)
    bool isIO;                                                                      // The I/O space, not memory
    bool isModulo;                                                                  // Modulo addressing
} CHANNEL;

static DMAACCESS mem;
static uint8_t registers[16];
static uint8_t status;                                                              // $80 busy, $81 busy and chained
static int revision;                                                                // 0 F018A, 1 F018B
static int command;                                                                 // The job's command, -1 : read the next.
static int operation,length;
static bool chained,inUpdate;
static uint32_t listAddress,listBase;
static uint8_t filler,minterms[4];
static CHANNEL source,target;
static bool moduloJob;                                                              // A rectangle :
static int columns,column;                                                          // its width, where in the row,
static uint16_t modulo;                                                             // and the step between rows.

#define ADDRESS(c)      (((c).addr & (c).mask) | (c).base)

static inline uint8_t _Read(CHANNEL *c) {
    return c->isIO ? mem.readIO(ADDRESS(*c)) : mem.readMemory(ADDRESS(*c));
}

static inline void _Write(CHANNEL *c,uint8_t data) {
    if (c->isIO) mem.writeIO(ADDRESS(*c),data); else mem.writeMemory(ADDRESS(*c),data);
}

static uint8_t _ListByte(void) {
    return mem.readMemory(((listAddress++) & 0xFFFF) | listBase);
}

/**
 * @brief      Set up the controller.
 *
 * @param[in]  access  Memory and I/O access
 * @param[in]  rom     The ROM : its version (at $16, "Vyymmdd") picks the revision as xemu
 *                     does : F018A for ROMs from 900000 to 910522, F018B otherwise.
 */
void DMAInitialise(const DMAACCESS *access,const uint8_t *rom) {
    mem = *access;
    int date = 0;
    if (rom != NULL && rom[0x16] == 'V') {
        for (int i = 1;i <= 6;i++) {
            if (rom[0x16+i] < '0' || rom[0x16+i] > '9') { date = -1;break; }
            date = date * 10 + rom[0x16+i] - '0';
        }
    } else {
        date = -1;
    }
    revision = (date == -1 || date < 900000 || date > 910522) ? 1 : 0;
    LOG("ROM version %d : DMA F018%c",date,'A' + revision);
    DMAReset();
}

/**
 * @brief      Reset : nothing running.
 */
void DMAReset(void) {
    command = -1;
    status = 0;
    memset(registers,0,sizeof(registers));
    source.base = target.base = listBase = 0;
    inUpdate = false;
}

/**
 * @brief      Write a register : 0-2 are the job's address (low, high, bank), and writing 0
 *             starts it. The job's own writes to the registers are ignored.
 */
void DMAWrite(int reg,uint8_t data) {
    reg &= 15;
    if (inUpdate || reg > 3) return;
    registers[reg] = data;
    if (reg != 0 || status != 0) return;
    listAddress = registers[0] | (registers[1] << 8);
    listBase = (registers[2] & 0x0F) << 16;
    status = 0x80;
    command = -1;
}

/**
 * @return     The status : bit 7 busy, bit 0 chained.
 */
uint8_t DMARead(int reg) {
    return status;
}

/**
 * @return     true if a job is running.
 */
bool DMAIsBusy(void) {
    return status != 0;
}

/**
 * @brief      Set up a channel from its 24 bit address in the job : bit 23 is I/O, the rest
 *             the address (16 bits, which wrap, and a bank).
 */
static void _SetChannel(CHANNEL *c) {
    c->isIO = (c->addr & 0x800000) != 0;
    if (c->isIO) {
        c->mask = 0xFFF;c->base = 0;c->addr &= 0xFFF;
    } else {
        c->mask = 0xFFFF;
        c->base = c->addr & (revision ? 0x7F0000 : 0x0F0000);
        c->addr &= 0xFFFF;
    }
}

/**
 * @brief      Move a channel on, after a byte : by the modulo, from the end of a row in
 *             modulo mode ; else by its step (1, -1, or 0 if held).
 */
static inline void _Step(CHANNEL *c,bool rowEnd) {
    if (rowEnd && c->isModulo) {
        c->addr += (c->step > 0) ? modulo : -modulo;
    } else {
        c->addr += c->step;
    }
}

/**
 * @brief      Read a job, or do one byte of it.
 *
 * @return     Cycles taken (approximate).
 */
static int _DMAStep(void) {
    int cycles = 0;
    if (command < 0) {                                                              // Read the job.
        command = _ListByte();
        operation = command & 3;
        length = _ListByte();length |= _ListByte() << 8;
        filler = _ListByte();                                                       // (Also the low byte of the source.)
        source.addr = filler | (_ListByte() << 8);source.addr |= _ListByte() << 16;
        target.addr = _ListByte();target.addr |= _ListByte() << 8;target.addr |= _ListByte() << 16;
        uint8_t sub = revision ? _ListByte() : 0;                                   // F018B : the sub command.
        modulo = _ListByte();modulo |= _ListByte() << 8;                            // Modulo
        if (revision) {
            cycles = 12;
            source.step = (sub & 2) ? 0 : ((command & 16) ? -1 : 1);
            target.step = (sub & 8) ? 0 : ((command & 32) ? -1 : 1);
            for (int i = 0;i < 4;i++) minterms[i] = (sub & (16 << i)) ? 0xFF : 0x00;
            source.isModulo = (sub & 1) != 0;target.isModulo = (sub & 4) != 0;
        } else {
            cycles = 11;
            source.step = (source.addr & 0x100000) ? 0 : ((source.addr & 0x400000) ? -1 : 1);
            target.step = (target.addr & 0x100000) ? 0 : ((target.addr & 0x400000) ? -1 : 1);
            for (int i = 0;i < 4;i++) minterms[i] = (command & (16 << i)) ? 0xFF : 0x00;
            source.isModulo = (source.addr & 0x200000) != 0;target.isModulo = (target.addr & 0x200000) != 0;
        }
        if (source.step == 0) source.isModulo = false;                              // (Hold and modulo : XY_MOD.)
        if (target.step == 0) target.isModulo = false;
        _SetChannel(&source);_SetChannel(&target);
        chained = (command & 4) != 0;
        moduloJob = DMA_MODULO && (source.isModulo || target.isModulo);
        if (moduloJob) {                                                            // Columns by rows : length counts rows.
            columns = (length & 0xFF) ? (length & 0xFF) : 256;
            length = (length >> 8) ? (length >> 8) : 256;
            column = 0;
        } else {
            source.isModulo = target.isModulo = false;
            if (length == 0) length = 0x10000;
        }
        return cycles;
    }
    inUpdate = true;
    uint8_t s,t;
    switch (operation) {
        case OP_COPY:
            _Write(&target,_Read(&source));
            cycles = 2;break;
        case OP_MIX:
            s = _Read(&source);t = _Read(&target);
            t = (s & t & minterms[3]) | (s & ~t & minterms[2]) | (~s & t & minterms[1]) | (~s & ~t & minterms[0]);
            _Write(&target,t);
            cycles = 3;break;
        case OP_SWAP:
            s = _Read(&source);t = _Read(&target);
            _Write(&source,t);_Write(&target,s);
            cycles = 4;break;
        default:
            _Write(&target,filler);
            cycles = 1;break;
    }
    bool rowEnd = moduloJob && ++column == columns;                                 // The last byte of a row ?
    _Step(&source,rowEnd);_Step(&target,rowEnd);
    if (moduloJob && !rowEnd) {                                                     // In a row : the count is rows.
        inUpdate = false;
        return cycles;
    }
    column = 0;
    if (--length <= 0) {                                                            // The job is done : the next, if chained.
        status = chained ? 0x81 : 0;
        command = -1;
    }
    inUpdate = false;
    return cycles;
}

/**
 * @brief      Do as much as there are cycles for of a copy or a fill in one go, if it is all
 *             plain memory : much quicker than a byte at a time, and the same otherwise. The
 *             last byte of the job, or of a row, is always left for _DMAStep().
 *
 * @param[in]  cycles  Bytes are started until more than this have been used
 *
 * @return     Cycles taken : 0 if it can't be done like this.
 */
static uint32_t _RunStart(CHANNEL *c,int *count) {                                  // The lowest address of a run ; it is
    int n = *count,at = c->addr & 0xFFFF;                                           // cut short where the address wraps.
    if (c->step > 0 && n > 0x10000 - at) n = 0x10000 - at;
    if (c->step < 0 && n > at + 1) n = at + 1;
    *count = n;
    return c->base | at;
}

static uint8_t *_RunMemory(CHANNEL *c,uint32_t first,int count,bool write) {        // Where its first byte is
    if (c->step == 0) return mem.memory(first,1,write);
    if (c->step > 0) return mem.memory(first,count,write);
    uint8_t *p = mem.memory(first - (count - 1),count,write);
    return p == NULL ? NULL : p + count - 1;
}

static int _DMARunOf(int cycles) {
    if (command < 0 || target.isIO) return 0;
    bool copy = operation == OP_COPY;
    if (!copy && operation != OP_FILL) return 0;
    if (copy && source.isIO) return 0;
    int cost = copy ? 2 : 1;                                                        // (As _DMAStep.)
    int count = cycles / cost + 1;
    int left = (moduloJob ? columns - column : length) - 1;
    if (count > left) count = left;
    if (count < 4) return 0;                                                        // (Not worth it.)
    uint32_t to = _RunStart(&target,&count),from = copy ? _RunStart(&source,&count) : 0;
    if (count < 4) return 0;
    uint8_t *t = _RunMemory(&target,to,count,true),*s = NULL;
    if (t == NULL) return 0;
    if (copy) {
        s = _RunMemory(&source,from,count,false);
        if (s == NULL) return 0;
        if (source.step == 1 && target.step == 1 && (t <= s || t >= s + count)) {   // Apart, or each read before it is
            memmove(t,s,count);                                                     // written over.
        } else if (source.step == -1 && target.step == -1 && (t >= s || t <= s - count)) {
            memmove(t - (count - 1),s - (count - 1),count);
        } else {                                                                    // In order : an overlap repeats.
            int ss = source.step,ts = target.step;
            for (int i = 0;i < count;i++) { *t = *s;s += ss;t += ts; }
        }
    } else if (target.step == 0) {
        *t = filler;
    } else {
        memset(target.step > 0 ? t : t - (count - 1),filler,count);
    }
    source.addr += source.step * count;target.addr += target.step * count;
    if (moduloJob) column += count; else length -= count;
    return count * cost;
}

/**
 * @brief      Run the controller, while it is busy, for about that many cycles.
 *
 * @return     Cycles run.
 */
int DMARun(int cycles) {
    int done = 0;
    while (status != 0 && done <= cycles) {
        int run = _DMARunOf(cycles - done);
        done += run != 0 ? run : _DMAStep();
    }
    return done;
}
