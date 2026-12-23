# DMA controller (F018 "DMAgic")

`source/components/dma`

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
- The interrupt is not done.

## Modulo (rectangles)

Modulo addressing is done as the C65 specification describes it (4.3 and the example in 4.5.2), which neither xemu nor the MEGA65 does :

- A channel is in modulo mode if its MOD bit is set (F018B : sub command bit 0 for the source, bit 2 for the destination; F018A : bit 5 of its bank byte) and its HOLD bit isn't. Both set is XY_MOD mode, which isn't done : the channel holds.
- If either channel is, the count is columns (its low byte) by rows (its high byte), 0 being 256.
- A modulo channel steps by 1 (or -1, going backwards) along a row. From the last byte of a row to the first of the next it steps by the modulo instead (or -modulo). So a rectangle C wide on a screen W wide has a modulo of W - C + 1, as the specification's example has. A linear channel steps by 1 throughout, so a rectangle can be saved to, or restored from, a buffer.
- FILL uses it for the destination, as in the specification's example.

`DMA_MODULO` (in `dma_module.h`) set to 0 ignores the modulo bits, as the MEGA65 does : jobs are then linear, with a 16 bit count.

The others :

- **xemu** has it as an option (`dmarev` + 512), off by default. It does a byte more than the count in each row and each column (its counters run 0 to the count), so the specification's example doesn't work with it.
- **The MEGA65** (`gs4510.vhdl` in mega65-core) reads the modulo bits but doesn't use them ("XXX Ignores modulus, whose behaviour is insufficiently defined in the C65 specifications document"), though its chipset reference lists modulo as done. xemu's MEGA65 target turns it off to match.

The specification's example, typed into BASIC 10, puts a 10 x 6 block of stars at column 12, row 3 of the 80 column screen :

```
scnclr:sz=rwindow(2):ad=2048+12+3*sz:sk=sz-10+1:dma 3,10+6*256,42,0,ad,0,4,sk and 255,sk/256
```

The blitter demo draws its moving window with modulo jobs.
- The timing is approximate. The CPU is stopped while a job runs, a byte at a time, so the display carries on meanwhile.
- A job's writes to the controller's own registers are ignored.

## Files

| File | |
| --- | --- |
| `include/dma_module.h` | The interface |
| `src/dma.c` | The emulation |
