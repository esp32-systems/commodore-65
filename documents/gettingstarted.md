# Getting Started

This emulates the Commodore 65, Commodore's unreleased 1991 successor to the C64. It runs BASIC 10 from the C65's own ROM, with its floppy drive, sound and joysticks.

There are two ways to run it, which behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard, and an SD card. A USB mouse and USB gamepads (the joysticks) are optional.
- **The PC** : the same emulator in a window, for Linux or Windows. It is quicker to try things on, and has the same debugger.

What isn't emulated, or not exactly, is in `limits.md`.

## What you need

- The source, and the build tools for it (PlatformIO for the board; CMake, a C compiler and SDL3 for the PC). `source/environment` has the makefiles.
- Python 3, and for `control.py` on the board, pyserial (`pip install pyserial`).
- The C65 ROM, `documents/reference/c65-system.rom` (version 911210), is built into the emulator. To use another (there were several versions), put it on the SD card as `c65.rom`, in the top directory (on the PC, in `source/runtime/storage`, or name it with `-rom`). It must be 128K. The log says which ROM is used, and a file that isn't 128K is ignored.

## Running it on the PC

In `source/c65` :

```
make run
```

This builds it and opens a window. After a few seconds of the C65's start up screen, BASIC says READY.

Options go after `ARGS=`, in quotes if there is more than one : `make run ARGS="-fast -disk games.d81"`.

| Option | Does |
| --- | --- |
| `-rom <file>` | Use another ROM (a 128K file on the PC) |
| `-disk <image>` | Unit 8's disk, rather than `default.d81` : an image, or a directory (`games/`) |
| `-disk1` to `-disk3` | Units 9 to 11 |
| `-load <file.prg>` | Put a program, a file on the PC, straight into memory, as DLOAD would |
| `-type <text>` | Type something, as `control.py type` does : `\n` or `{return}` is RETURN, and `{stop}`, `{f1}` etc. are keys |
| `-run` | Type RUN |
| `-fast` | Run flat out |
| `-go64` | Start in C64 mode (it types GO64, and Y). Loading and typing wait for the C64's READY; a C64 program loads at $0801 |
| `-4510` | C64 mode without the 6510, as on a real C65 (see "C64 mode") |
| `-debug` | Start in the debugger, stopped before the first instruction |
| `-control` | Let `control.py` control it, on TCP port 6565 (this computer only) |
| `-uart` | Connect the C65's UART (RS-232) to TCP port 6511 (this computer only) |
| `-headless` | No window or sound (for testing) |

Loading and typing wait until the C65 first says READY (with `-go64`, the C64). Disk images are in the storage directory; the `-load` file is on the PC. `make run` runs the emulator in `source/runtime/storage`, so a name without a path is in there. For instance, to load and run a program you have just assembled :

```
make run ARGS="-load ../../demos/keyboard/build/keyboard.prg -run"
```

`-debug` and `-headless` can't go together, as the debugger couldn't be seen.

The **Escape** key closes the window (unless the debugger is showing, when it runs the C65). **Ctrl+Escape** is the C65's ESC key.

The PC's "storage" is the directory `source/runtime/storage` : what is on the SD card on the board. `default.d81` there is the disk in drive 0 at the start.

### Running it without make

`make emulator` in `source/c65` builds it as `build/c65` (at the top level) without running it ; `make emulators` at the top builds every application. It can be run from anywhere : its storage (the SD card) is the current directory, or the directory `-storage <dir>` gives. File names can have directories in them (`games/name`), and a full path on the PC is used as it is. `--help` lists the options.

The scripts in `run/` show how. `run/c65.sh` runs it in `source/runtime/storage`, passing its options on ; `run/disk.sh <image>` puts a disk image from the storage in drive 0 and types DIR (`run/disk.sh default.d81`).

```
build/c65 --help
cd source/runtime/storage ; ../../../build/c65 -fast
build/c65 -storage source/runtime/storage
```

## Running it on the board

1. Put a FAT formatted SD card in the board, with `default.d81` (from `source/runtime/storage`) in its top directory. Without it, the C65 starts with no disk.
2. Connect the board's USB-C port to the PC, and in `source/c65` :

    ```
    make upload
    ```

   This builds it, writes it to the board and restarts it. (`make serial` then shows its log, with what each core is doing every 5 seconds, as percentages of its time : core 0 the C65, core 1 the sound, USB and copying the display out; Ctrl+A Ctrl+X leaves.)

3. The C65 appears on the HDMI monitor. The keyboard, and the mouse and gamepads if you have them (they are optional), go in the board's USB sockets.

If the port isn't `/dev/ttyACM0`, change `SERIAL_PORT` in `source/environment/common.linux.make`.

## Using the C65

It starts in BASIC 10. Some things to try :

```
DIR                     the disk in unit 8 (DIR U9 : unit 9)
DLOAD "HELLO"           load a program from the disk
RUN
LIST
DSAVE "MINE"            save the program to the disk
HELP                    after an error, shows the line
GO64                    the C64 mode (BASIC 2)
```

### The keyboard

Most keys are where they are on the PC keyboard. The others :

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

### Joysticks and the mouse

Both are optional : without a gamepad, the numeric keypad is a joystick.

- **Port 2**, the one most games use, is the first USB gamepad, or the numeric keypad : 8 2 4 6 are up, down, left and right, 7 9 1 3 the diagonals, and 0 or 5 is fire.
- **Port 1** is the second gamepad, and the mouse.

Any of a gamepad's buttons is fire. The mouse is a Commodore 1351, as the C65 expects : the left button is fire, the right button is up, and its movement is read from the SID's paddle registers.

### Flat out

The emulator normally runs at the C65's own speed. **Flat out**, it runs as fast as it can, and draws the screen up to 50 times a second (less, if drawing would make it slower than the C65) : for long calculations, assembling, or loading. How much faster depends on the computer : on the board, about twice the C65's speed (it spends about half its time running the C65); on a PC, typically 20 times or more. (A BASIC FOR loop of 20,000 took 14 seconds normally, 8.5 seconds flat out on the board, and 0.7 seconds on a desktop PC.) The C65's clock (TI, TI$) counts its own time, so it runs fast too. Turn it on and off with F in the disk menu, `-fast` on the PC, or from a program, with bit 0 of $D6FF (`POKE $D6FF,1` on, 0 off). $D6FF is in the UART's space, past its registers; a real C65 would ignore it.

### C64 mode

`GO64` starts it. A C64 disk goes in unit 8 (Print Screen), then `LOAD"*",8,1` and `RUN`. If a game asks for its other disk, put that in unit 8 from the same menu.

A real C65 runs C64 programs on its 4510, which has other instructions in place of the 6502's undocumented ones, so programs that use those crash. Here, programs in C64 mode are run by a **6510**, which has them. To have only the 4510, as a real C65, use `-4510` on the PC, or `POKE DEC("D6FF"),2` before `GO64`.

### Turbo

`POKE 0,65` makes only the CPU (and the DMA) faster, as on a MEGA65, and `POKE 0,64` stops it ; so does a reset. The display, the clocks, the timers and the music keep their speed, unlike flat out, so it suits a program that needs more time in each frame. It works in C64 mode too. It is up to 40MHz, as much as the computer has time for : a PC should manage it all, the board does what it can. Neither value changes the CPU port's direction register.

### Keeping up

If a program is too much for the board to run and draw 50 times a second, the C65 still runs at its own speed, and some frames are not drawn : up to 4 in every 5. Only if that isn't enough does it slow down. The log says how many are drawn, and a program can count them with $D6FE, which goes up by 1 (and round from 255 to 0) with each one drawn. The hammer demo shows them.

### The UART (RS-232)

The C65's own serial port, at $D600, is BASIC's device 2 : `OPEN 128,2,2,CHR$(14)` opens it at 9600 baud, 8 bits, no parity, then `PRINT#128` sends and `GET#128` receives.

- **On the board** it is the UEXT connector : pin 3 is TXD (sent), pin 4 RXD (received), pin 2 ground, at 3.3V. A 3.3V USB serial adapter (TXD to the adapter's RXD, RXD to its TXD, and ground) connects it to a PC; it takes the speed and format the C65 sets.
- **On the PC**, start it with `-uart`, and connect to port 6511 : `nc localhost 6511` (or telnet, or a terminal program that can use TCP).

The C65 sends PETSCII, not ASCII : capitals and lower case are the other way round from a PC's, so a PC terminal shows them swapped.

### Disks

Units 8, 9, 10 and 11 are drives that work as an **SD2IEC** does : each uses a **disk image** (D64, D71 or D81 : 1541, 1571 or 1581 disks) or a **directory** on the storage, whose files it uses as a disk's. They work from BASIC 10 and from C64 mode (GO64), as DIR, DLOAD, DSAVE, LOAD"$",8, LOAD"*",8,1, SAVE, OPEN and the rest. What is saved is in the image, or the file, at once.

- **Where they are** : on the SD card on the board, and in `source/runtime/storage` on the PC.
- **Units** : `default.d81` is in unit 8 at the start ; units 9-11 use the top directory. DIR U9, DLOAD "NAME",U9, LOAD "NAME",9.
- **A directory as a disk** : its `.prg` files are PRG files (shown without `.prg`), `.seq` and `.usr` files SEQ and USR, any other file PRG, and directories and images are shown as DIR. Up to 512 entries are listed. File contents aren't changed : a SEQ file written on the PC has ASCII in it.
- **Commands** (OPEN 15,8,15,"..." or PRINT#15) : `CD:name` goes into a directory or an image, `CD:..` (or `CD_`) up, `CD//` to the top and `CD//path` from there ; `MD:name`, `RD:name` ; `S:name` scratches, `R:new=old` renames, `I` and `UJ`. The error channel works as usual (`PRINT DS$`).
- **Making a D81** : `control.py newdisk`, or copy one in. Images from other emulators (VICE, xemu) work, and VICE's `c1541` can work on them.
- **Getting files on and off** : `control.py d81 put` and `d81 get` for D81 images, or `control.py put` into a directory.
- **Programs** : files are PRGs, as on the C64 : two bytes, the address they load at, then the program. BASIC 10's programs load at $2001.
- **Loading is flat out** : while a unit is in use (and half a second after) the emulator runs flat out.
- **Not the C65's drive** : the ROM's DOS isn't used, so HEADER, BACKUP, COPY and other DOS commands aren't done, nor REL files. C64 fast loaders, which run their own code in the drive, won't work.

`default.d81` is the demo disk : `RUN "START"` shows the demos, and a letter key runs one (Q goes back to BASIC). Backspace on the disk menu, below, resets the C65 and runs it. The demos are in `source/demos`, each in its own directory; `make` there builds the disk, `make runtime` puts it in the PC's storage, and `make board` copies it to the board's SD card. `helloworld` is a small program to start your own from.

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

### Expansion RAM

The C65 has 1MB of expansion RAM, as the C65's RAM expansion card would give it : the start up screen says "1024K EXPANSION RAM", and FRE(2) is 16 (64K banks). BASIC uses it with BANK : BANK 8 to 15 are the expansion RAM ($80000-$FFFFF : the CPU sees 512K of it at a time, chosen by bit 3 of $D0A0). The DMA controller sees all of it, at $400000. The VIC-III can show 128K of it in place of the RAM : `POKE $D0A0,4` shows what the CPU sees at $C0000-$DFFFF (with bit 3 clear), 6 at $E0000-$FFFFF, and 5 and 7 the same in the other half ; 0 the RAM again. On the board it is in the PSRAM.

### Writing BASIC on the PC

`source/scripts/basic.py` turns a BASIC program written in a text file, in any editor, into a PRG file the C65 can load and run : `basic.py game.txt` makes `game.prg`. [scripts/basic.md](scripts/basic.md) has how to write the text.

**ROM bugs** : some of the 911210 ROM's are fixed as it starts, such as `RUN "NAME"` in a program giving ?BREAK ERROR, and APPEND losing most of a file (`rompatch.md`). On a real C65, or with another ROM, use `DLOAD "NAME"` in a program instead of RUN : it loads the program and runs it from the start. The demo menu does this.

### Changing disks

**Print Screen** opens the disk menu, over the C65's screen. The C65 stops while it is open.

| Key | Does |
| --- | --- |
| Up, Down, Page Up, Page Down | Move |
| Return | Put the disk in the unit, or go into a directory |
| Tab | The next unit (8 to 11) |
| F | Flat out, or the C65's speed |
| R | Reset the C65 (as its reset button does : the board isn't restarted, and the disks stay in) |
| Backspace | Reset, and run START (the demo disk's menu) |
| Print Screen | Close it |

It lists the `.d64`, `.d71` and `.d81` disk images, and the directories, on the storage. "(this directory)" makes the unit use the files in the directory shown. The commit the emulator was built from is in the bottom right of its frame (its first seven characters), to tell which version is on the board.

New disks can be made with `control.py newdisk`, or copied onto the SD card on the PC. A D81 made by another emulator (VICE's `c1541`, or xemu) works.

## The debugger

The debugger shows the 4510 CPU's registers, the code, and memory, and can stop, step and set a breakpoint. It is there on the board and on the PC.

It is always there : **Scroll Lock** stops the C65 and shows it, and Scroll Lock again carries on. While the C65 runs, every other key is the C65's ; while it is stopped, they are the debugger's. `make run ARGS=-debug` starts stopped.

| Key | When | Does |
| --- | --- | --- |
| Scroll Lock | running | Stop, and show the debugger |
| Scroll Lock, F5 or Escape | stopped | Run |
| F7 | stopped | Step one instruction |
| F8 | stopped | Step over a subroutine call (JSR, BSR) |
| F9 | stopped | Set the breakpoint at the code address, or clear it |
| F2 | stopped | The code address back to the PC |
| 0-9, A-F | stopped | Type a code address, a hex digit at a time |
| Shift or Ctrl + 0-9, A-F | stopped | Type the memory address |
| Tab (held) | stopped | Show the C65's screen |
| F1 | stopped | Reset the C65 |

The debugger's screen shows :

- the code around the code address, with the next instruction marked;
- the registers A X Y Z B SP PC and P, the flags (N V E B D I Z C), and the cycles so far this frame (CY, in hex, from raster line 0, DMA included : a whole frame is $114A8 at 3.5MHz);
- the mapping set by the last MAP instruction (ML and MH : what the lower and upper 32K of the CPU's memory are mapped to);
- 8 rows of memory from the memory address.

There is one breakpoint. Memory and addresses are as the CPU sees them now (MAP and the ROM banking included).

## control.py : controlling it from the PC

`source/scripts/control.py` controls the emulator, on the board (through the USB-C port) or on the PC (started with `make run ARGS=-control`). It can copy files and disks to and from the SD card, change disks, type into the C65, read its screen, and look at and change its memory and registers. [scripts/control.md](scripts/control.md) has its commands. For example :

```
control.py newdisk games.d81 "GAMES" 01        a new disk
control.py d81 put games.d81 invaders.prg      a program onto it
control.py mount games.d81                     into unit 8 (mount 1 games/ : unit 9 uses a directory)
control.py -w type 'dload "invaders"\nrun\n'   load and run it
```
