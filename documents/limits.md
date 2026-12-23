# Limits of the emulation

The C65 was never finished : a few hundred prototypes were made, and they differ from each other and from the specification. This emulator follows xemu's C65 emulator (by LGB), which follows the prototypes and the ROM, so it runs what the ROM and BASIC 10 do. Software that relied on exact hardware timing, or on parts that are missing here, may not work.

This is the emulator as it is now. Each part's own notes (`documents/components`) have the details.

## The machine

- **The ROM** : the 911210 ROM (BASIC 10.0 V0.9B) is built in, and is the one tested. Another can be used (`c65.rom` on the SD card, or `-rom`), but only 128K ROMs, and others may need things this one doesn't. The DMA controller's revision is chosen from the ROM's date, as xemu does.
- **128K of RAM**, and 1MB of expansion RAM (the RAM Expansion Controller's). The CPU sees 512K of it at $80000-$FFFFF, chosen by bit 3 of $D0A0 ; the DMA controller sees all of it at $400000 (where the ROM finds it). The VIC-III can be given 128K of the expansion RAM in place of the RAM (bits 0-2 of $D0A0), as the specification's table has it; its PAL equations order the bits differently, and nothing known uses them. Anything else in the address space reads $FF.
- **The ROM's bugs** are kept, except those fixed as it starts (`rompatch.md` : ELSE BEGIN, `RUN "NAME"` in a program, APPEND, CONCAT and temporary strings), and only with the 911210 ROM.
- **PAL only**, 50 frames a second.
- **No expansion port**, so no cartridges, and no user port or IEC serial bus : there is no 1541 or printer. The CIAs' serial ports do nothing.
- **The UART** ($D600, RS-232) is asynchronous only, with no handshaking lines; framing and parity errors are never reported. On the board it is the UEXT connector, on the PC a TCP port (`-uart`). Its speed is the C65's (in flat out, faster), but on the board the real UART sends at the baud rate set, so a fast program fills its 4K buffer and then waits.
- **Speed** : on the board, the C65 takes about 65% of one of the two cores. It keeps to real speed; if it falls more than 10 frames behind (the debugger, the disk menu, a slow SD card) it carries on from there rather than catching up.

## The CPU

- The 4510 is emulated a whole instruction at a time, with xemu's cycle counts, and has been checked against xemu's on 800,000 random instructions.
- Its timing within a scanline is approximate : the CPU runs a scanline's worth of cycles (3.5MHz or 1MHz), then the rest of the machine catches up. Something that depends on the exact cycle in a line won't be right.

## The display (VIC-III)

- **A line at a time** : a change to a VIC register in the middle of a line shows from the next line. Effects that change registers mid line (some raster tricks, "FLI") won't look right.
- **400 lines** (V400) work in bitplane mode, the only mode it affects; its lines are drawn alternately 2 and 1 display rows high. INT alone (interlace) is drawn as a normal 200 line screen. The 1280 pixel bitplane mode (H1280) and MONO work.
- **Sprites** are only shown in the 200 lines of the display, not in the top and bottom borders.
- **Hardware attributes** (blink, underline, reverse, bold) work in the text modes only.
- **Colours** : the C65's palette is 4 bits per colour, shown as 8; the monitor is sent 1280 x 720, so the C65's 640 x 200 is scaled, 1.5 across and 3 down. 80 column pixels are alternately 1 and 2 pixels wide.
- **Light pen** : none.

## Sound (SID)

- Two SIDs, in stereo : $D400 on the right, $D440 on the left. They are a model of what the 6581 does, sample by sample, not of its circuits.
- **Not done** : the ADSR "bug", the 6581's combined waveforms (they are ANDed), and "digis" by changing the volume register. The paddle registers ($D419, $D41A) are the 1351 mouse, not paddles. Voice 3's oscillator and envelope ($D41B, $D41C) can be read, roughly.
- **The filter** is a clean digital one, about like a 6581's, but not its distortion.
- **Timing** : sound is made in blocks, so a change to a SID register can be heard up to a block (about 20ms) late.

## Drives

- Units 8-11 are SD2IEC style drives : the kernal's serial bus routines (both kernals', and the C64's own at $ED09...) are trapped, and the emulator does what the drive would. D64, D71 and D81 images, or a directory on the storage.
- The C65's own DOS and its F011 controller aren't used (the controller is still there, with no disk). HEADER, BACKUP, COPY, VALIDATE and the DOS's other commands aren't done ; nor REL files, or the U1/U2 block commands, or M-R/M-W/M-E.
- Anything that talks to the drive itself : C64 fast loaders and copy protection, which run code in the drive or use the bus lines directly, won't work. Loaders that use the kernal (most cracked games) do.
- No partitions in D81 images, no 40 track D64s. Append (,A) works only in a directory.
- A sector or file written is on the SD card at once : taking the card out while the C65 is writing is the only way to lose a write.

## DMA controller

- COPY and FILL work. MIX and SWAP are best guesses, as nothing is known to use them.
- Modulo (rectangles) is done as the C65 specification describes it; neither xemu nor the MEGA65 does it (see `components/dma.md`). XY_MOD mode (bitplane rectangles, and the barrel shifter) isn't done, nor the DMA interrupt.
- The timing is approximate.

## CIAs

- The timers run in steps of a scanline (63 cycles), ticked before the CPU's line, so an underflow is seen up to that much early.
- The time of day clocks are set from the board's (or PC's) clock, rather than counted; the alarm isn't checked.

## Keyboard and joysticks

- The keyboard is a PC keyboard mapped to the C65's, by position (`gettingstarted.md` has the table). Some shifted symbols are where the C65 has them, not where the PC keyboard shows them : SHIFT 2 is ", for instance.
- Two joysticks, from USB gamepads or the keypad, and a 1351 mouse in port 1. No paddles or light pen.
- The mouse is read from the board's (or PC's) pointer, which stops at the edge of its 1280 x 960 area : near an edge, the C65 sees it stop moving that way.

## The debugger and control.py

- The debugger has one breakpoint, works on the CPU's 64K view of memory (not physical addresses), and can't stop on a memory read or write.
- While the debugger is showing, or the disk menu is open, the C65 stops.
- **C64 mode** runs programs on a 6510, which a real C65 doesn't have (`-4510`, or $D6FF bit 1, for only the 4510). It works a line at a time, not a cycle, so programs that change the VIC in the middle of a line, or need exact cycle timing, may not look right.
- Turbo (`POKE 0,65`) is the MEGA65's only in making the CPU faster : nothing else of the MEGA65's is there, and on the board it is well short of 40MHz (9 to 20MHz).
- Flat out, the sound plays at the speed the program runs, and the display is drawn at most 50 times a second, so most of what a fast program draws isn't seen. If drawing would make it slower than the C65, fewer frames are drawn.
- `control.py` sends a command between frames, so what it reads (the screen, memory, registers) is as the C65 was at the end of a frame.
- `control.py`'s disk commands understand D81 disks with ordinary files (PRG, SEQ, USR) : not partitions or sub directories in the disk, or relative (REL) files.
- On the board, `control.py` copies at about 200K a second reading and 60K a second writing. A new disk (800K) takes about 13 seconds to make.
