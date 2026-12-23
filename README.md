# c65-emulator

### C65 Emulation on the ESP32-P4-PC board

This is an emulator for a Commodore 65 : its 4510 CPU, VIC-III, two SIDs, two CIAs, DMA controller, F011 floppy controller and UART, with the 911210 ROM built in, on the Olimex ESP32-P4-PC (HDMI, USB keyboard) and, the same code, on a PC. `documents/limits.md` has how close that is. 

It is not a Mega65. It does have a 'fast mode' - which is no speed restrictions. This is currently about 7-8 Mhz

There is a mirror-emulator which runs on a PC, Windows or Linux (I have only tried the latter). The code is the same apart from a hardware abstraction layer.

This is a summary of the improvements made beyond a stock machine.

| | |
| :-: | --- |
| **1MB of expansion RAM** | As the C65's RAM expansion card would give it ("1024K EXPANSION RAM" at start up, BANK 8-15 in BASIC). On the board it is in the PSRAM. |
| **Disk images, not disks** | The drives take D81 disk images (800K, as a 1581's) from the SD card (or, built with `USESDCARD` 0, a USB key). DIR, DLOAD, DSAVE and the rest work on them as on real disks; what is written is in the file at once. Two drives. |
| **The disk menu** | Print Screen opens it, over the C65's screen : choose the disk in drive 0 or 1 from the SD card, take one out, switch flat out on and off, reset the C65 (R), or reset it and run the demo disk's menu (Backspace). The C65 stops while it is open. |
| **C64 mode's CPU** | A 6510, with the undocumented instructions that C64 games use and the C65's 4510 hasn't got. `-4510` for only the 4510. |
| **Turbo** | `POKE 0,65`, as on a MEGA65 : only the CPU is faster, up to 40MHz on a PC. `POKE 0,64` stops it. |
| **Flat out** | Runs as fast as it can, rather than at the C65's speed : about 1.6 times on the board, 20 times or more on a PC. From the disk menu (F), `-fast`, or a program (`POKE $D6FF,1`). |
| **A PC keyboard** | Mapped to the C65's by position, so it types as the C65's keyboard would; the C65's extra keys are on the PC's (ESC, TAB, ALT, HELP, RUN/STOP and RESTORE on Escape, Tab, Right Alt, Page Up, End and Page Down). |
| **USB gamepads and a mouse** | Gamepads are the joysticks (the numeric keypad is one too, without a gamepad); a USB mouse is a Commodore 1351 in port 1. |
| **The UART on a connector** | The C65's RS-232 port is the board's UEXT connector (3.3V), for a USB serial adapter; on the PC, a TCP port (`-uart`). |
| **ROM fixes** | Bugs in the C65's ROM fixed as it starts : IF ... ELSE BEGIN ... BEND skipping what follows BEND, `RUN "NAME"` in a program giving ?BREAK ERROR, APPEND losing all but the start of a file, CONCAT not working, and temporary strings corrupting string memory (rarely, with a lot of string work).  Only on the 911210 ROM, and they can be turned off (`documents/rompatch.md`). |
| **Another ROM** | `c65.rom` on the SD card (or `-rom` on the PC) replaces the built in one, for the other C65 ROM versions. |
| **The DMA controller's modulo mode** | Rectangular fills and copies, done as the C65 specification describes them. Xemu and the Mega65 do not implement this. |

### Debugging

| | |
| :-: | --- |
| **The debugger** | On the board and the PC : Scroll Lock stops the C65 (and starts it again) and shows the CPU's registers, the code (disassembled), the MAP settings and memory. Step, step over, run to a breakpoint, reset; Tab shows the C65's screen meanwhile. |
| **The log** | On the board's USB-C port (`make serial`) : what it starts with, the ROM and disks, and every 5 seconds what each core is doing (the CPU, DMA, VIC-III and the rest on core 0 ; the SIDs and USB on core 1), the frames a second and how many are drawn, the CPU's speed in MHz if it is flat out or in turbo, and how much memory is free. |

### Controlling it from the PC (Cross Development)

`control.py` talks to the board through its USB-C port, or to the PC's emulator through a TCP port (`-control`), while the C65 runs :

- **Files** : list, copy to and from, rename and delete files on the SD card.
- **Disks** : make new disk images, put them in a drive and take them out; list a disk, and copy files on and off it, delete and rename them, without the C65 stopping (it sees the change at once).
- **The C65** : type into it (with RETURN, the cursor keys, STOP and so on), read its screen as text, look at and change its memory (as the CPU sees it, or physical) and its CPU's registers, put a program straight into memory, RUN it, reset, pause and carry on.

So a program can be built on the PC, sent to the board and run, with no SD card swapping : `make board` in a demo's directory does it.

You can, of course, use the PC based emulator as well. The primary difference is that "flat out" is *much* faster. You can control the PC based emulator through TCP or the command line.

### Writing programs

| | |
| :-: | --- |
| **`basic.py`** | Turns BASIC written in a text file, in any editor, into a PRG : all of BASIC 10's keywords, `{clr}`-style codes for the control characters, lines in any order, and C64 BASIC (`--c64`). |
| **`makedisk.py`** | Makes a D81 disk image from PRG files. |
| **The demos** | `source/demos` : twelve programs, each in its own directory with its own Makefile, assembled with 64tass, commented throughout to be read : the keyboard, sound, joysticks, mouse, display modes, sprites, sprite multiplexing, music on both SIDs, and the DMA controller (the "blitter"), and all of it at once ("hammer"). `make` there builds them all onto `default.d81`. |
| **The START menu** | On the demo disk : `RUN "START"` lists the demos, and a letter runs one. |
| **`helloworld`** | The smallest demo, printing with the Kernal's CHROUT, with a Makefile that needs only 64tass : a skeleton to copy and start from. |
| **The PC's options** | `-load` a program, `-type` text, `-run` it, `-go64` to start in C64 mode, `-disk` and `-disk1` for the drives, `-debug` to start stopped, `-headless` for testing. |

### PC Based Emulator

The emulator is one set of library code. On the board the C65 runs on one of the ESP32-P4's two cores (the other looks after USB, makes the sound, and copies the C65's display out); on a PC the same code runs in an SDL window, with the same debugger, the same disk menu and the same `control.py`, the SD card being a directory (the current directory, or `-storage <dir>` ; `make run` uses `source/runtime/storage`). `build/c65 --help` lists the options, and `run/` has scripts that show how to run it. A program can be written and tested on the PC, then run on the board unchanged.

## Documents

`documents/install.md` is how to set up the board and build it, `documents/gettingstarted.md` how to use it (on the board and on the PC, the debugger, `control.py`), `documents/limits.md` what it doesn't do, `documents/rompatch.md` the fixes made to the ROM's bugs, and `documents/scripts` the Python scripts in `source/scripts` (`control.py`, `basic.py` for writing BASIC on the PC, `makedisk.py`, `bin2c.py`). `documents/components` describes each part in `source/components`, `documents/reference` has the C65 specification, the ROM and the board's manual, and `documents/aistatus.md` is where the project is, for an AI (or a person) picking it up.

## Acknowledgements

- Fred Bowen's Document 
- The C65 Text File
- Xemu emulator
- Mega65 information.
