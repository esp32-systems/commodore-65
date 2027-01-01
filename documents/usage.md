# Using it

A Commodore 65, Commodore's unreleased 1991 successor to the C64, on the Olimex ESP32-P4-PC board or on a PC. It can start in C65 mode or C64 mode.

## Building it

In `source/c65` :

| | |
| --- | --- |
| `make emulator` | The PC version, `build/c65` |
| `make upload` | Build it for the board, and send it (about a minute) |
| `make windows` | The Windows version, on Linux, `build/windows/c65.exe` |

**It needs two ROMs**, which aren't included : they go in `/systems/roms/commodore-65/` on the SD card, or `build/roms/commodore-65/` for the PC. `roms.md` says what they are.

## The PC version

`build/c65 -storage <directory> [options]`. The directory is its disk : everything given to `-8` and the menu is inside it.

| Option | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-c65` `-c64` | Start in this mode |
| `-4510` | C64 mode as a real C65's : its 4510 and VIC-III, not a C64 |
| `-turbo` | The CPU as fast as it will go |
| `-slowdrive` | C64 mode's 1541 loads as slowly as a real one |
| `-fastdrive` | C64 mode's drive 8 isn't a 1541, so is faster |
| `-8580` | The newer SIDs |
| `-8` to `-11 <what>` | What is in that drive : a D64, D71, D81 or G64, or a directory, or `-` for no disk |
| `-load <file>` | A program on the PC : loaded and run |
| `-type <text>` | Type this once BASIC is ready. `\n` is RETURN |
| `-speed <n>` | 1 to 16 times, or 0 for flat out |
| `-frames <n>` `-screenshot <file>` `-dump <file>` | Run this many frames, then save the picture or the memory, and close |
| `-debug` | Start stopped, in the debugger |
| `-control` | Let `control.py` control it, on TCP port 6565 (this computer only) |
| `-uart` | The C65's RS-232 port on TCP port 6511 (this computer only) |

## The board

Put disks on the SD card, in `/software/commodore-65`. The drives start there, if it exists.

## Keys that aren't the C65's

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Ctrl-F12 | Turbo, on or off |
| Ctrl-Escape | Restart, in the mode the menu says |
| Scroll Lock | The debugger |

## The C65's keys

| PC key | C65 key | PC key | C65 key |
| --- | --- | --- | --- |
| Backspace | INST/DEL | Left Alt | Commodore |
| Home | CLR/HOME | Right Alt | ALT |
| Insert | + | Tab | TAB |
| Delete | £ | Escape | ESC (Ctrl+Escape on the PC) |
| [ | @ | End | RUN/STOP |
| ] | * | Page Up | HELP |
| ' | : | Page Down | RESTORE |
| \ | ↑ | F1-F12 | F1-F12 |
| ` | ← | Cursor keys | Cursor keys |

The C65 types capitals unless SHIFT is held, as a C64 does. RUN/STOP and RESTORE (End then Page Down) gets back to READY from most things.

The numeric keypad is a joystick in port 2 : 8, 2, 4 and 6 move, 7, 9, 1 and 3 are the diagonals, and 0 or 5 fires.

## The menu

It changes the mode to start in, what C64 mode is, the disk in each drive, turbo, the speed, the first joystick's port, the mouse's port, the SIDs and the volume. They are kept when it closes, in `c65.cfg`. Arrow keys move and change, and RETURN chooses.

- **Restart, and run "START"** is for the demo disk, whose menu that is.
- **C64 mode is** "A C64", with a 6510, VIC-II and 1541, which games need, or "A real C65's", which is its 4510 and VIC-III. It changes at the next restart.
- **Drives** can hold an image or a directory, or "(none)" : no disk.
- **C64 mode's drive 8** is a real 1541, as slow as one, for a D64 or G64. "Fast, not a 1541" loads quicker, but games with their own loaders won't work.
- **The 1541 loads** : "Quick LOAD" is as it starts. The 1541 opens the file, and the rest comes straight from the D64, in a second or two and not two minutes. Games' own loaders are still as slow as they were : "Quick, flat out" makes everything as fast as it can be while the drive is in use, music too. "As a real one" changes nothing.
- **Display** (the board) is 50Hz or 60Hz. Scrolling is only smooth at 50Hz, but not every monitor shows it. RETURN twice restarts the board with the other. If it is 50Hz, press RETURN when you see it. If you don't, it goes back to 60Hz after 15 seconds.
- **The mouse** is a 1351, in port 1.

## C64 mode

`GO64`, or start in it. Put the disk in drive 8, then `LOAD"*",8,1` and `RUN`. If a game asks for its other disk, put that in drive 8 from the menu.

`SYS 64738` restarts C64 mode. To go back to the C65, restart from the menu.

## Turbo and flat out, from a program

- `POKE 0,65` makes only the CPU (and the DMA) faster, as on a MEGA65, and `POKE 0,64` stops it. The display, timers and music keep their speed.
- `POKE DEC("D6FF"),1` runs everything flat out, and 0 stops it.
- `POKE DEC("D6FF"),2` before `GO64` makes C64 mode a real C65's.
- `$D6FE` goes up by 1 with each frame that is drawn.

These are for C65 mode. In C64 mode, use the menu or Ctrl-F12. There, turbo waits while the 1541 is in use.

## The UART (RS-232)

The C65's own serial port, at $D600, is BASIC's device 2 : `OPEN 128,2,2,CHR$(14)` opens it at 9600 baud, 8 bits, no parity, then `PRINT#128` sends and `GET#128` receives.

- **On the board** it is the UEXT connector : pin 3 is TXD (sent), pin 4 RXD (received), pin 2 ground, at 3.3V. A 3.3V USB serial adapter (TXD to the adapter's RXD, RXD to its TXD, and ground) connects it to a PC; it takes the speed and format the C65 sets.
- **On the PC**, start it with `-uart`, and connect to port 6511 : `nc localhost 6511` (or telnet, or a terminal program that can use TCP).

The C65 sends PETSCII, not ASCII : capitals and lower case are the other way round from a PC's, so a PC terminal shows them swapped.

## Disks

- **A directory as a disk** : its `.prg` files are PRG files (shown without `.prg`), `.seq` and `.usr` files SEQ and USR, any other file PRG, and directories and images are shown as DIR. Up to 512 entries are listed. File contents aren't changed : a SEQ file written on the PC has ASCII in it.
- **Commands** (OPEN 15,8,15,"..." or PRINT#15) : `CD:name` goes into a directory or an image, `CD:..` (or `CD_`) up, `CD//` to the top and `CD//path` from there ; `MD:name`, `RD:name` ; `S:name` scratches, `R:new=old` renames, `I` and `UJ`. The error channel works as usual (`PRINT DS$`).
- **Making a D81** : `control.py newdisk`, or copy one in. Images from other emulators work.
- **Getting files on and off** : `control.py d81 put` and `d81 get` for D81 images, or `control.py put` into a directory.
- **Loading is flat out** : while a drive is in use (and half a second after) everything runs flat out. The 1541's isn't.

## The demo disk

`make -C source/demos` makes `default.d81`. Put it in drive 8, and `RUN "START"`.

| Demo | Shows |
| --- | --- |
| keyboard | The key matrix, live : each key lights as it is pressed |
| sound | The six SID voices, one a key, and their waveforms |
| joystick | Both joystick ports |
| mouse | A 1351 mouse in port 1 : a pointer, and painting |
| modes | The display modes, one by one : the C64's text and bitmaps, 80 columns, bitplanes (256 colours), 400 lines and 1280 across |
| sprites | Multicolour and expanded sprites, sprites behind the text, and the collision registers |
| multiplex | 24 balls bouncing round three bands, from 8 sprites moved down the screen by raster interrupts |
| music | A tune on both SIDs, all six voices, each voice's note and level |
| blitter | The DMA controller : fills, chained jobs, copies forwards and backwards, a window drawn by modulo (rectangle) jobs, and how much faster a fill is than the CPU |
| hammer | Everything at once, as hard as it will go : 1280 x 400, 32 sprites, DMA, the CPU and both SIDs, with the frames a second it manages, and keys 1, 2 and 3 to turn the sprites, DMA and SIDs off and on. 50 is a C65's : the board draws only some of them, to keep up, and it shows how many |
| hello | A BASIC program |
| helloworld | Prints HELLO WORLD with the Kernal's CHROUT : a skeleton to start from |

The assembly demos are commented throughout, to be read as examples ; `source/demos/include/c65.asm` is the start up and the routines they share.

## Expansion RAM

The C65 has 1MB of expansion RAM, as the C65's RAM expansion card would give it : the start up screen says "1024K EXPANSION RAM", and FRE(2) is 16 (64K banks). BASIC uses it with BANK : BANK 8 to 15 are the expansion RAM ($80000-$FFFFF : the CPU sees 512K of it at a time, chosen by bit 3 of $D0A0). The DMA controller sees all of it, at $400000. The VIC-III can show 128K of it in place of the RAM : `POKE $D0A0,4` shows what the CPU sees at $C0000-$DFFFF (with bit 3 clear), 6 at $E0000-$FFFFF, and 5 and 7 the same in the other half ; 0 the RAM again. On the board it is in the PSRAM.

## Writing BASIC on the PC

`source/scripts/basic.py` turns a BASIC program written in a text file, in any editor, into a PRG file the C65 can load and run : `basic.py game.txt` makes `game.prg`. [scripts/basic.md](scripts/basic.md) has how to write the text.

**ROM bugs** : some of the 911210 ROM's are fixed as it starts, such as `RUN "NAME"` in a program giving ?BREAK ERROR, and APPEND losing most of a file (`components/rompatch.md`). On a real C65, or with another ROM, use `DLOAD "NAME"` in a program instead of RUN : it loads the program and runs it from the start. The demo menu does this.

## The debugger

The debugger shows the registers of the CPU that is running (the 4510, or C64 mode's 6510), the code, and memory, and can stop, step and set a breakpoint. It is there on the board and on the PC.

It is always there : **Scroll Lock** stops the C65 and shows it, and Scroll Lock again carries on. While the C65 runs, every other key is the C65's ; while it is stopped, they are the debugger's. `-debug` starts stopped.

| Key | When | Does |
| --- | --- | --- |
| Scroll Lock | running | Stop, and show the debugger |
| Scroll Lock, F5 or Escape | stopped | Run |
| F7 | stopped | Step one instruction |
| F8 | stopped | Step over a subroutine call (JSR, BSR) |
| F9 | stopped | Set the breakpoint at the code address, or clear it |
| F2 | stopped | The code address back to the PC |
| 0-9, A-F | stopped | Type a code address, a hex digit at a time |
| F3, then F4 and F6 | stopped | The memory is a page of the RAM, and the one before or after |
| Shift or Ctrl + 0-9, A-F | stopped | Type the memory address |
| Up, Down | stopped | The memory, a screenful back or on |
| Tab (held) | stopped | Show the C65's screen |
| F1 | stopped | Reset the C65 |

The debugger's screen shows :

- the code around the code address, with the next instruction marked;
- the registers A X Y Z B SP PC and P, the flags (N V E B D I Z C), and the cycles so far this frame (CY, in hex, from raster line 0, DMA included : a whole frame is $114A8 at 3.5MHz);
- in C65 mode, the last MAP instruction (ML and MH, for the lower and upper 32K : a digit for which 8Ks are mapped, then the offset);
- 8 rows of memory from the memory address.

There is one breakpoint. Memory and addresses are as the CPU sees them now (MAP and the ROM banking included).

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py newdisk games.d81 "GAMES" 01        a new disk
control.py d81 put games.d81 invaders.prg      a program onto it
control.py disk 8 games.d81                    into drive 8
control.py type 'dload "invaders"\nrun\n'      load and run it
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
