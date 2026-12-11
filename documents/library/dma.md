# DMA controller (F018 "DMAgic")

`source/library/dma`

The C65's DMA controller, which the ROM uses to copy and fill memory (clearing the screen, scrolling, moving BASIC programs).

Adapted from xemu's (`targets/c65/dma65.c`), by LGB (Gábor Lénárt), https://github.com/lgblgblgb/xemu, GPL v2 or later.

## Usage

```c
static const DMAACCESS access = { readMemory,writeMemory,readIO,writeIO };
DMAInitialise(&access,rom);                 // The ROM picks the revision
DMAWrite(reg,data);                         // $D700-$D703 : writing $D700 starts a job
status = DMARead(reg);                      // bit 7 busy, bit 0 chained
if (DMAIsBusy()) DMARun(cycles);            // instead of the CPU, while a job runs
```

Memory addresses are 20 bits (the controller has no MAP); I/O addresses are $000-$FFF for $D000-$DFFF.

## Revisions

There are two revisions : the F018A, and the F018B, whose jobs are a byte longer (a sub command, with the hold and modulo bits moved there). Which one a ROM expects is decided as xemu does, from its version at offset $16 ("V" and six digits) : F018A for versions 900000 to 910522, F018B otherwise. The ROM here, 911203, uses the F018B.

## Differences

As xemu's :

- COPY and FILL are as specified; MIX and SWAP are best guesses.
- Modulo is not done, nor the interrupt.
- The timing is approximate. The CPU is stopped while a job runs, a byte at a time, so the display carries on meanwhile.
- A job's writes to the controller's own registers are ignored.

## Files

| File | |
| --- | --- |
| `include/dma_module.h` | The interface |
| `src/dma.c` | The emulation |
