# CIA (MOS 6526)

`source/components/cia`

The two CIAs : timers, the ports (the keyboard, the VIC bank, the serial bus) and the time of day clock.

Adapted from xemu's CIA emulation (`xemu/cia6526.c`), by LGB (Gábor Lénárt), https://github.com/lgblgblgb/xemu, GPL v2 or later. Like xemu's, it is what the C64 and C65 ROMs need, not cycle exact.

## Usage

```c
CIASTATE cia1;
CIAInitialise(&cia1,outA,outB,inA,inB,setInterrupt);       // NULL for any not needed
CIAWrite(&cia1,reg,data);                                   // reg 0-15
data = CIARead(&cia1,reg);
CIATick(&cia1,cycles);                                      // 1MHz cycles passed (a scanline's, 63)
CIASetTimeOfDay(&cia1,ms);                                  // ms since midnight
```

The callbacks are called when a port is written or read, and when the interrupt line changes (CIA1 drives IRQ, CIA2 NMI).

## Differences from a real 6526

- The timers run in steps of whatever `CIATick` is given, so an underflow is seen up to that many cycles late.
- The serial port sends a byte at once (setting the interrupt flag, as xemu does for the C65), and receives nothing.
- The time of day clock is set from the host's clock, not counted; the alarm is stored but not checked.
- Timer B counts only the clock or timer A's underflows (not the CNT pin).

## Files

| File | |
| --- | --- |
| `include/cia_module.h` | The interface and the state |
| `src/cia.c` | The emulation |
