# VIC-III

`source/library/vic3`

The C65's video chip : the VIC-II's modes (text, bitmap, multicolour, extended colour, sprites) in 40 or 80 columns, the VIC-III's bitplanes, its 256 colour palette, hardware attributes (blink, underline, reverse, highlight), and the ROM mapping bits of register $30 (which the machine uses for its memory map).

Adapted from xemu's (`targets/c65/vic3.c`), by LGB (Gábor Lénárt), https://github.com/lgblgblgb/xemu, GPL v2 or later.

## Usage

```c
static const VICACCESS access = { setInterrupt,romMappingChanged,speedChanged };
VICInitialise(&access,memory);              // RAM $00000-$1FFFF, ROM $20000-$3FFFF
VICWrite(reg,data);  data = VICRead(reg);   // $D000-$D07F
VICWritePalette(index,data);                // $D100-$D3FF
VICSelectBank(bank);                        // from CIA2 port A
VICSelectRAM(seen);                         // 128K it sees as RAM (NULL : the RAM), from $D0A0
endOfFrame = VICRenderScanline();           // once a scanline (312 a frame)
VICCheckRasterInterrupt();                  // after it
```

`VICIsNewMode()` is true once the VIC-III's registers are unlocked (writing $A5 then $96 to $D02F); until then the I/O is the C64's. `VICSetFrameSkip(true)` stops drawing (the debugger is showing).

## The display

The screen, 640 by 200 with a border (704 by 232), is scaled by 1.5 across and 3 down to 1056 by 696, in the middle of the 1280 by 720 display. That keeps its shape (about 4:3) : a 40 column pixel is 3 by 3, an 80 column one 1.5 (alternately 1 and 2) by 3.

Each line is drawn into a line buffer, and copied to the display only if it is not what is there already (a hash of each line is kept), which saves most of the copying on the board.

## Differences

As xemu's :

- It draws a scanline at a time, not a cycle at a time : changes in the middle of a line show on the next.
- The display is lines 51-250 (25 rows), and a character row starts on a line whose low 3 bits are YSCROLL ($D011 bits 0-2), from line $30 to $F7, as the C64's bad lines. So a split made the line before a row starts (a raster interrupt there) shows the whole row. Idle lines (before the first row with a large YSCROLL) show the row counting on, not the idle graphics.
- Sprites are drawn with each line (xemu draws them over the finished frame, always in front). They are in front of or behind the foreground (register $1B), and collisions with each other and the foreground are seen ($1E, $1F, and their interrupts). Not in the border : they are only drawn on the 200 lines of the display.
- V400 (with INT, in bitplane mode) : 400 lines, the odd ones from the other half of each bitplane address ($D033-$D03A bits 4-7). The 400 lines fill the 600 display rows alternately 2 and 1 high. In text and the C64's modes V400 has no effect, as the specification says, and INT alone draws as normal (there is no real interlace).
- H1280 (bitplane mode) : each 640 pixel is drawn as two, coloured by index & $7F then index | $80, across all 1280 display pixels.
- MONO : the output is greyscale.
- The hardware attributes are done in text modes only.

## Files

| File | |
| --- | --- |
| `include/vic3_module.h` | The interface |
| `src/vic3.c` | The emulation |
