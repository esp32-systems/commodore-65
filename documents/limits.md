# Limits of the emulation

The C65 was never finished : a few hundred prototypes were made, and they differ from each other and from the specification. This emulator follows xemu's C65 emulator (by LGB), which follows the prototypes and the ROM, so it runs what the ROM and BASIC 10 do. Software that relied on exact hardware timing, or on parts that are missing here, may not work.

This is the emulator as it is now. Each part's own notes (`documents/components`) have the details.

## The machine

- **The ROM** : the 911210 ROM (BASIC 10.0 V0.9B) is the one tested. Another of 128K can be used in its place, but others may need things this one doesn't, and C64 mode is then a real C65's. The DMA controller's revision is chosen from the ROM's date, as xemu does.
- **128K of RAM**, and 1MB of expansion RAM (the RAM Expansion Controller's). The CPU sees 512K of it at $80000-$FFFFF, chosen by bit 3 of $D0A0 ; the DMA controller sees all of it at $400000 (where the ROM finds it). The VIC-III can be given 128K of the expansion RAM in place of the RAM (bits 0-2 of $D0A0), as the specification's table has it; its PAL equations order the bits differently, and nothing known uses them. Anything else in the address space reads $FF.
- **The ROM's bugs** are kept, except those fixed as it starts (`components/rompatch.md` : ELSE BEGIN, `RUN "NAME"` in a program, APPEND, CONCAT and temporary strings), and only with the 911210 ROM.
- **PAL only**, 50 frames a second.
- **No expansion port**, so no cartridges, and no user port. The serial bus has a 1541 only in C64 mode.
- **The UART** ($D600, RS-232) is asynchronous only, with no handshaking lines; framing and parity errors are never reported. On the board it is the UEXT connector, on the PC a TCP port (`-uart`). Its speed is the C65's (in flat out, faster), but on the board the real UART sends at the baud rate set, so a fast program fills its 4K buffer and then waits.

## The CPU, in C65 mode

- The 4510 is emulated a whole instruction at a time, with xemu's cycle counts, and has been checked against xemu's on 800,000 random instructions.
- Its timing within a scanline is approximate : the CPU runs a scanline's worth of cycles (3.5MHz or 1MHz), then the rest of the machine catches up. Something that depends on the exact cycle in a line won't be right.

## The display (VIC-III), in C65 mode

- **A line at a time** : a change to a VIC register in the middle of a line shows from the next line. Effects that change registers mid line (some raster tricks, "FLI") won't look right.
- **400 lines** (V400) work in bitplane mode, the only mode it affects; its lines are drawn alternately 2 and 1 display rows high. INT alone (interlace) is drawn as a normal 200 line screen. The 1280 pixel bitplane mode (H1280) and MONO work.
- **Sprites** are only shown in the 200 lines of the display, not in the top and bottom borders.
- **Hardware attributes** (blink, underline, reverse, bold) work in the text modes only.
- **Colours** : the C65's palette is 4 bits per colour, shown as 8; the monitor is sent 1280 x 720, so the C65's 640 x 200 is scaled, 1.5 across and 3 down. 80 column pixels are alternately 1 and 2 pixels wide.
- **Light pen** : none.

## C64 mode

It is the C128's 6502 core, VIC and 1541, in the C65's own memory, with the C64 parts of the C65's ROM. A real C65 has none of those : `-4510`, or "A real C65's" in the menu, is as it would be, with the VIC-III's limits above.

- **Nearly cycle exact, not quite.** The C128's `limits.md` has how its VIC and CIAs compare with VICE. Run with this emulator (`EMULATOR`, in `tests.md`), its tests give the same : all 63 of the timing, and all 26 pictures.
- The VIC is the C128's without its extra registers. It is as an 8565, the newer chip, and the CIAs are the newer ones too.
- The ROM is the C65's, whose BASIC and KERNAL differ from a C64's in a few places. A program that adds the ROM up will say that it is bad.
- A program that jumps through the reset vector goes to C65 mode, as it would on a C65.
- No cartridges.
- A real 1541 is as slow as it was : about 400 bytes a second. LOAD isn't, from a D64 (not a G64, a directory or VERIFY) : its data comes from the image, once the drive has opened the file. The menu can turn it off. It is only unit 8, and only for a D64 or G64. Its disk is saved a second after it was last written to.
- Turbo : the VIC doesn't stop the CPU at bad lines or for sprites. Programs that count cycles don't work in it.

## Sound (SID)

- **C65 mode has two, in stereo** : $D400 on the right, $D440 on the left. C64 mode has one, in the middle.
- Mixed waveforms are worked out, not measured from a chip, so they are only something like.
- Voice 3, read by a program, doesn't have its sync or ring modulation from voice 2.
- The filter is a usual 6581's. They were all different.
- In C65 mode a write is timed by the line it is in, and in C64 mode by the cycle.

## Drives, other than the 1541

- Units 8-11 are like an SD2IEC : the KERNAL's serial bus routines are caught, and the emulator does what the drive would. D64, D71 and D81 images, or a directory.
- The C65's own DOS and its F011 controller aren't used (the controller is still there, with no disk). HEADER, RENAME, COPY, SCRATCH and relative files work. BACKUP and the DOS's other commands don't.
- A program with its own fast loader doesn't work with these.

## DMA controller

- COPY and FILL work. MIX and SWAP are best guesses, as nothing is known to use them.
- Modulo (rectangles) is done as the C65 specification describes it; neither xemu nor the MEGA65 does it (see `components/dma.md`). XY_MOD mode (bitplane rectangles, and the barrel shifter) isn't done, nor the DMA interrupt.
- The timing is approximate.

## CIAs

- In C65 mode the timers are run to the end of each line before the CPU's, so an underflow is seen up to a line early. In C64 mode they are right to the cycle.

## Keyboard and joysticks

- The keyboard is a PC keyboard mapped to the C65's, by position (`usage.md` has the table). Some shifted symbols are where the C65 has them, not where the PC keyboard shows them : SHIFT 2 is ", for instance.
- Two joysticks, from USB gamepads or the keypad, and a 1351 mouse in port 1. No paddles or light pen.
- The mouse is read from the board's (or PC's) pointer, which stops at the edge of its 1280 x 960 area : near an edge, the C65 sees it stop moving that way.

## The debugger and control.py

- The debugger has one breakpoint, works on the CPU's 64K view of memory, and can't stop on a memory read or write.
- Turbo is the MEGA65's only in making the CPU faster : nothing else of the MEGA65's is there.
- `control.py`'s disk commands understand D81 disks with ordinary files : not partitions or sub directories, or REL files.

## Speed on the board

Measured by `control.py cores` on 25th December 2026, but for those with another date.

| | The CPU | Core 0 | Core 1 | Frames a second |
| --- | --- | --- | --- | --- |
| BASIC waiting | 3.5MHz | 24% | 35% : sound is 34% | 50 |
| BASIC waiting, turbo | **18.9MHz** | 91% | | 50 |
| `multiplex` demo | 3.5MHz | 79% | | 50 |
| `blitter` demo | 3.5MHz | 44% | | 50 |
| `hammer` demo (31st December) | 3.5MHz | 100% | 77% : sound is 28% | 50, 33 of them drawn |
| `hammer` demo, flat out (31st December) | **7.5MHz** | 100% | | 106, 21 of them drawn |
| BASIC, a program running, flat out (31st December) | **10.4MHz** | 100% | | 147, 37 of them drawn |
| C64 mode, BASIC waiting | 1MHz | 22% | 23% | 50 |
| C64 mode, loading from the 1541 | 1MHz | 66% | 74% : the 1541 is 50% | 50 |

- When C65 mode can't draw every frame in time, some aren't drawn, so that it keeps its speed. `hammer` had 24 drawn before 25th December, then 17 until the CIAs' timers, 1280 across, the sprites and the sound were made faster.
- The C65's memory is in PSRAM, as there isn't room for all 256K inside the chip.
