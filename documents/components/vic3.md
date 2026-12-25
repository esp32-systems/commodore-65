# VIC-III

`source/components/vic3`

The C65's video chip : the VIC-II's modes (text, bitmap, multicolour, extended colour, sprites) in 40 or 80 columns, the VIC-III's bitplanes, its 256 colour palette, hardware attributes (blink, underline, reverse, highlight), and the ROM mapping bits of register $30 (which the machine uses for its memory map).

Adapted from xemu's (`targets/c65/vic3.c`), by LGB (Gábor Lénárt), https://github.com/lgblgblgb/xemu, GPL v2 or later.

## Usage

```c
static const VIC3ACCESS access = { setInterrupt,romMappingChanged,speedChanged };
VIC3Initialise(&access,memory);              // RAM $00000-$1FFFF, ROM $20000-$3FFFF
VIC3Write(reg,data);  data = VIC3Read(reg);   // $D000-$D07F
VIC3WritePalette(index,data);                // $D100-$D3FF
VIC3SelectBank(bank);                        // from CIA2 port A
VIC3SelectRAM(seen);                         // 128K it sees as RAM (NULL : the RAM), from $D0A0
endOfFrame = VIC3RenderScanline();           // once a scanline (312 a frame)
VIC3CheckRasterInterrupt();                  // after it
```

`VIC3IsNewMode()` is true once the VIC-III's registers are unlocked (writing $A5 then $96 to $D02F); until then the I/O is the C64's. `VIC3SetFrameSkip(true)` stops drawing (the debugger is showing).

## The display

The screen, 640 by 200 with a border (704 by 232), is scaled by 1.5 across and 3 down to 1056 by 696, in the middle of the 1280 by 720 display. That keeps its shape (about 4:3) : a 40 column pixel is 3 by 3, an 80 column one 1.5 (alternately 1 and 2) by 3.

Each line is drawn into a line buffer, and copied to the display only if it is not what is there already (a hash of each line is kept), which saves most of the copying on the board.

On the board, that (the hash, scaling the line and copying it) is done by a task on core 1, `vic3_output.c`, while core 0 carries on with the C65. `vic3.c` draws each line into one of a ring of 16 buffers, and waits only if they are all full. What is on the display is worked out by core 0, and goes with each line, so the cores share nothing else. `DSPGetFrameBuffer()` (the debugger, the menu, `control.py shot`) waits for the lines queued. On the PC it is done at once.

Before that, a line is not drawn at all if it is drawn from the same as last frame : a key (a hash) of all it is drawn from is kept for each line : the mode and its registers, the memory it uses, the palette (and a count of writes to it), the row, and for each column the screen, colour and character (or bitmap) bytes it shows. That reads 40 or 80 columns of bytes, not 640 pixels drawn and hashed, so a still screen costs almost nothing : on the board the VIC-III's share of a C65 BASIC screen went from 41% to 10%. Lines with a sprite showing are always drawn (sprites are drawn, and collide, every time), as are the bitplanes and H1280.

The pixels are drawn without branches (the board's RISC-V has no conditional move) : each is the background, with the difference to the foreground masked in, and the foreground flags of a byte are copied from a table.

The log's breakdown of the time (CPU, VIC-III, output) is measured one frame in 8, and scaled : reading the clock four times a line cost about 5% of the board.

## Differences

As xemu's :

- It draws a scanline at a time, not a cycle at a time : changes in the middle of a line show on the next.
- The display is lines 51-250 (25 rows), and a character row starts on a line whose low 3 bits are YSCROLL ($D011 bits 0-2), from line $30 to $F7, as the C64's bad lines. So a split made the line before a row starts (a raster interrupt there) shows the whole row. Idle lines (before the first row with a large YSCROLL) show the row counting on, not the idle graphics.
- XSCROLL ($D016 bits 0-2) moves the 40 column text and bitmap modes right, with the background colour to the left. It does nothing in 80 columns, where the ROM leaves it at 1, nor in the bitplanes. 38 columns ($D016 bit 3 clear) covers 7 pixels of the left and 9 of the right with the border, and 24 rows ($D011 bit 3 clear) 4 lines at the top and bottom.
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
| `src/vic3_output.c` | Lines to the display, on the board by core 1 |
| `include/vic3_module_local.h` | What the two share |
