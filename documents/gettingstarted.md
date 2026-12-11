# Getting Started

This emulates the Commodore 65, Commodore's unreleased 1991 successor to the C64. It runs BASIC 10 from the C65's own ROM, with its floppy drive, sound and joysticks.

There are two ways to run it, which behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard, and an SD card. A USB mouse and USB gamepads (the joysticks) are optional.
- **The PC** : the same emulator in a window, for Linux or Windows. It is quicker to try things on, and has the same debugger.

What isn't emulated, or not exactly, is in `limits.md`.

## What you need

- The source, and the build tools for it (PlatformIO for the board; CMake, a C compiler and SDL3 for the PC). `source/environment` has the makefiles.
- Python 3, and for `control.py` on the board, pyserial (`pip install pyserial`).
- The C65 ROM, `documents/c65-system.rom` (version 911210), is built into the emulator. To use another (there were several versions), put it on the SD card as `c65.rom`, in the top directory (on the PC, in `source/runtime/storage`, or name it with `-rom`). It must be 128K. The log says which ROM is used, and a file that isn't 128K is ignored.

## Running it on the PC

In `source/apps/c65` :

```
make run
```

This builds it and opens a window. After a few seconds of the C65's start up screen, BASIC says READY.

Options go after `ARGS=`, in quotes if there is more than one : `make run ARGS="-fast -disk games.d81"`.

| Option | Does |
| --- | --- |
| `-rom <file>` | Use another ROM (a 128K file on the PC) |
| `-disk <image>` | The disk in drive 0, rather than `default.d81` |
| `-disk1 <image>` | A disk in drive 1 |
| `-load <file.prg>` | Put a program, a file on the PC, straight into memory, as DLOAD would |
| `-type <text>` | Type something, as `control.py type` does : `\n` or `{return}` is RETURN, and `{stop}`, `{f1}` etc. are keys |
| `-run` | Type RUN |
| `-fast` | Run flat out |
| `-go64` | Start in C64 mode (it types GO64, and Y). Loading and typing wait for the C64's READY; a C64 program loads at $0801 |
| `-debug` | Start in the debugger, stopped before the first instruction |
| `-control` | Let `control.py` control it, on TCP port 6565 (this computer only) |
| `-uart` | Connect the C65's UART (RS-232) to TCP port 6511 (this computer only) |
| `-headless` | No window or sound (for testing) |

Loading and typing wait until the C65 first says READY (with `-go64`, the C64). Disk images are in the storage directory; the `-load` file is on the PC, and a name without a path is in `source/runtime`, where `make run` starts the emulator. For instance, to load and run a program you have just assembled :

```
make run ARGS="-load ../demos/keyboard/build/keyboard.prg -run"
```

`-debug` and `-headless` can't go together, as the debugger couldn't be seen.

The **Escape** key closes the window. **Ctrl+Escape** is the C65's ESC key.

The PC's "storage" is the directory `source/runtime/storage` : what is on the SD card on the board. `default.d81` there is the disk in drive 0 at the start.

## Running it on the board

1. Put a FAT formatted SD card in the board, with `default.d81` (from `source/runtime/storage`) in its top directory. Without it, the C65 starts with no disk.
2. Connect the board's USB-C port to the PC, and in `source/apps/c65` :

    ```
    make upload
    ```

   This builds it, writes it to the board and restarts it. (`make serial` then shows its log, with how busy it is every 5 seconds; Ctrl+A Ctrl+X leaves.)

3. The C65 appears on the HDMI monitor. The keyboard, and the mouse and gamepads if you have them (they are optional), go in the board's USB sockets.

If the port isn't `/dev/ttyACM0`, change `SERIAL_PORT` in `source/environment/common.linux.make`.

## Using the C65

It starts in BASIC 10. Some things to try :

```
DIR                     the disk in drive 0 (DIR U9 : drive 1)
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

The emulator normally runs at the C65's own speed. **Flat out**, it runs as fast as it can, and draws the screen 50 times a second : for long calculations, assembling, or loading. How much faster depends on the computer : on the board, about 1.6 times the C65's speed (it already spends about two thirds of its time running the C65); on a PC, typically 20 times or more. (A BASIC FOR loop of 20,000 took 14 seconds normally, 8.5 seconds flat out on the board, and 0.7 seconds on a desktop PC.) The C65's clock (TI, TI$) counts its own time, so it runs fast too. Turn it on and off with F in the disk menu, `-fast` on the PC, or from a program, with bit 0 of $D6FF (`POKE $D6FF,1` on, 0 off). $D6FF is in the UART's space, past its registers; a real C65 would ignore it.

### The UART (RS-232)

The C65's own serial port, at $D600, is BASIC's device 2 : `OPEN 128,2,2,CHR$(14)` opens it at 9600 baud, 8 bits, no parity, then `PRINT#128` sends and `GET#128` receives.

- **On the board** it is the UEXT connector : pin 3 is TXD (sent), pin 4 RXD (received), pin 2 ground, at 3.3V. A 3.3V USB serial adapter (TXD to the adapter's RXD, RXD to its TXD, and ground) connects it to a PC; it takes the speed and format the C65 sets.
- **On the PC**, start it with `-uart`, and connect to port 6511 : `nc localhost 6511` (or telnet, or a terminal program that can use TCP).

The C65 sends PETSCII, not ASCII : capitals and lower case are the other way round from a PC's, so a PC terminal shows them swapped.

### Disks

The C65's drive takes 3.5" double sided disks, 800K, formatted as the Commodore 1581 does. Here, a disk is a **D81 disk image** : a file of exactly 819,200 bytes, which holds every sector of the disk, in order. The C65's DOS reads and writes it as it would a real disk, so DIR, DLOAD, DSAVE, SCRATCH and the rest work as usual, and what is saved is in the file at once.

- **Where they are** : on the SD card on the board, and in `source/runtime/storage` on the PC. Directories can hold more.
- **Drives** : the C65 has two, 0 (unit 8, its built in drive) and 1 (unit 9, DIR U9 or DLOAD "NAME",U9). `default.d81` is in drive 0 at the start.
- **Making one** : `control.py newdisk`, or copy one in. (HEADER, which formats a disk on the C65, hasn't been tested.) D81 images from other emulators (VICE, xemu) work, and VICE's `c1541` can work on these.
- **Getting files on and off** : `control.py d81 put` and `d81 get`, from the PC, while the C65 runs. The C65 sees the change straight away.
- **Programs** : files are PRGs, as on the C64 : two bytes, the address they load at, then the program. BASIC 10's programs load at $2001.
- **Only D81** : D64 (1541) and D71 (1571) images aren't supported.

`default.d81` is the demo disk : `RUN "START"` shows the demos, and runs the one picked (R on the disk menu, below, resets and does this). The demos are in `source/demos`, each in its own directory; `make` there builds the disk, `make runtime` puts it in the PC's storage, and `make board` copies it to the board's SD card. `helloworld` is a small program to start your own from.

### Expansion RAM

The C65 has 1MB of expansion RAM, as the C65's RAM expansion card would give it : the start up screen says "1024K EXPANSION RAM", and FRE(2) is 16 (64K banks). BASIC uses it with BANK : BANK 8 to 15 are the expansion RAM ($80000-$FFFFF : the CPU sees 512K of it at a time, chosen by bit 3 of $D0A0). The DMA controller sees all of it, at $400000. On the board it is in the PSRAM.

### Writing BASIC on the PC

`source/environment/scripts/basic.py` turns a BASIC program written in a text file, in any editor, into a PRG file the C65 can load and run :

```
basic.py game.txt                  # makes game.prg
basic.py game.txt -o other.prg     # names it
basic.py game.txt --c64            # C64 BASIC (for GO64) : loaded at $0801
```

- **The text** is as it would be typed : a line number, then the statements. Keywords can be in either case, and all of BASIC 10's are known (DLOAD, BANK, BEGIN, and the rest). Lines can be in any order; blank lines, and lines starting with `#` or `;`, are skipped.
- **Letters** : lower case is shown as capitals on the C65 (its normal upper case mode), and capitals as the shifted graphics, as typing them would. A file typed all in capitals, as listings often are, is all unshifted.
- **Codes** : in quotes, names in braces are control codes, as in printed listings : `{clr}`, `{home}`, `{up}` `{down}` `{left}` `{right}`, `{rvs on}` `{rvs off}`, `{del}` `{inst}`, `{f1}`-`{f8}`, the colours `{blk}` `{wht}` `{red}` `{cyn}` `{pur}` `{grn}` `{blu}` `{yel}` `{orng}` `{brn}` `{lred}` `{gry1}` `{gry2}` `{lgrn}` `{lblu}` `{gry3}`, or any byte, `{147}` or `{$93}`. `{down*5}` (or `{5 down}`) repeats one.
- **Errors** (no line number, an unknown code, a line too long) give the line of the text file.

To run it, put it on a disk (`control.py d81 put game.prg`), or load it straight into memory : `control.py load game.prg` then `control.py run`, or `make run ARGS="-load game.prg -run"` on the PC. For example :

```
10 print "{clr}{down*2}hello"
20 for i=1 to 3:print i:next
```

**A ROM bug** : in a program, `RUN "NAME"` gives ?BREAK ERROR, with the 911210 ROM (typed, it works). Use `DLOAD "NAME"` in a program instead : it loads the program and runs it from the start. The demo menu does this.

### Changing disks

**Print Screen** opens the disk menu, over the C65's screen. The C65 stops while it is open.

| Key | Does |
| --- | --- |
| Up, Down, Page Up, Page Down | Move |
| Return | Put the disk in the drive, or go into a directory |
| Tab | The other drive (0 and 1) |
| F | Flat out, or the C65's speed |
| R | Reset, and run START (the demo disk's menu) |
| Print Screen, or Backspace | Close it |

It lists the `.d81` disk images, and the directories, on the storage. "(no disk)" takes the disk out.

New disks can be made with `control.py newdisk`, or copied onto the SD card on the PC. A D81 made by another emulator (VICE's `c1541`, or xemu) works.

## The debugger

The debugger shows the 4510 CPU's registers, the code, and memory, and can stop, step and set a breakpoint. It is there on the board and on the PC.

To start it, press the **Windows key**, or **Ctrl, Shift and Alt** together (the PC's desktop may keep the Windows key for itself). There is a short beep. From then on the function keys belong to the debugger, until the board is reset (or the PC's window closed). `make run ARGS=-debug` starts with it on, stopped.

| Key | When | Does |
| --- | --- | --- |
| F6 | running | Stop, and show the debugger |
| F5 | stopped | Run |
| F7 | stopped | Step one instruction |
| F8 | stopped | Step over a subroutine call (JSR, BSR) |
| F9 | stopped | Set the breakpoint at the code address, or clear it |
| F2 | stopped | The code address back to the PC |
| 0-9, A-F | stopped | Type a code address, a hex digit at a time |
| Shift or Ctrl + 0-9, A-F | stopped | Type the memory address |
| Tab (held) | stopped | Show the C65's screen |
| F1 | on | Reset the C65 |

The debugger's screen shows :

- the code around the code address, with the next instruction marked;
- the registers A X Y Z B SP PC and P, the flags (N V E B D I Z C), and the cycle count;
- the mapping set by the last MAP instruction (ML and MH : what the lower and upper 32K of the CPU's memory are mapped to);
- 8 rows of memory from the memory address.

There is one breakpoint. Memory and addresses are as the CPU sees them now (MAP and the ROM banking included).

## control.py : controlling it from the PC

`source/environment/scripts/control.py` controls the emulator, on the board (through the USB-C port) or on the PC (started with `make run ARGS=-control`). It can copy files and disks to and from the SD card, change disks, type into the C65, read its screen, and look at and change its memory and registers.

While it is talking to the board the board's log is turned off, so the two don't get mixed up. It comes back when `control.py` finishes (or 10 seconds after it stops answering).

```
control.py [options] <command> ...
```

| Option | Does |
| --- | --- |
| `-r` | The emulator on the PC, rather than the board |
| `--port <port>` | The board's port (default `/dev/ttyACM0`, or `COM3` on Windows), or `tcp:host:port` |
| `-w` | `type`, `run` : wait until the C65 says READY. |
| `-t <seconds>` | How long `-w` waits (30) |
| `-p` | `peek`, `poke` : physical (20 bit) addresses, rather than the CPU's |
| `-v` | Show what is sent and received |

Numbers are in hex; `$` or `0x` may go in front, and `#` in front is decimal.

### Files on the SD card

| Command | Does |
| --- | --- |
| `ls [dir]` | List a directory |
| `get <file> [local]` | Copy a file from the SD card to the PC |
| `put <local> [file]` | Copy a file from the PC to the SD card |
| `rm <file>` | Delete a file (or an empty directory) |
| `mv <old> <new>` | Rename a file |
| `mkdir <dir>` | Make a directory |

### Files on a disk

These work on a D81 disk image on the SD card : the one in drive 0, unless one is named (a name ending in `.d81`). The C65 sees the change straight away, as if the disk had been taken out and put back.

| Command | Does |
| --- | --- |
| `d81 ls [image]` | List the disk, as DIR does |
| `d81 get [image] <name> [local]` | Copy a file off the disk (to `name.prg`) |
| `d81 put [image] <local> [name]` | Copy a file onto the disk, as a PRG (the name defaults to the PC file's, without `.prg`) |
| `d81 rm [image] <name>` | Delete a file on the disk |
| `d81 mv [image] <old> <new>` | Rename a file on the disk |

### Disks and drives

| Command | Does |
| --- | --- |
| `newdisk <image> [name] [id]` | Make a new, empty disk |
| `deldisk <image>` | Delete a disk (taking it out of its drive first) |
| `mount [drive] <image>` | Put a disk in drive 0, or 1 |
| `umount [drive]` | Take it out |
| `disks` | What is in the drives |

### The C65

| Command | Does |
| --- | --- |
| `type <text>` | Type, as on the keyboard |
| `screen` | Print the text screen |
| `regs` | Show the CPU's registers |
| `regs pc=2000 a=1` | Change them (A X Y Z B SP PC P) |
| `peek <address> [count]` | Show memory (64 bytes, unless a count is given) |
| `poke <address> <byte> ...` | Change memory |
| `load <file.prg> [address]` | Put a program from the PC straight into memory, as DLOAD would |
| `run` | Type RUN |
| `reset` | Reset the C65 (the disks stay in) |
| `pause`, `resume` | Stop and start the C65 |

In `type`, `\n` or `{return}` is RETURN, and these are keys : `{stop}` `{home}` `{clr}` `{del}` `{inst}` `{up}` `{down}` `{left}` `{right}` `{f1}`-`{f8}` `{esc}` `{tab}` `{help}`. Letters are typed as capitals, as the C65 shows them. Put the text in single quotes, so the shell leaves it alone.

### Examples

```
control.py newdisk games.d81 "GAMES" 01        a new disk
control.py d81 put games.d81 invaders.prg      a program onto it
control.py mount games.d81                     into drive 0
control.py -w type 'dload "invaders"\nrun\n'   load and run it

control.py load test.prg ; control.py -w run    run a program straight from the PC
control.py screen                              what is on the screen

control.py -r d81 ls                           the disk in drive 0, on the PC's emulator
control.py peek d020 2                         the border and background colours
control.py poke d020 0                         a black border
```
