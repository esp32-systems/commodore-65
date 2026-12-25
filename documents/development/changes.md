# Changes

What has changed, newest first, from the commits (their ids are in brackets) ; `git log` has the details. Speeds are the board's.

## 25th December 2026

### C64 mode is a C64

- **C64 mode has the Commodore 128 emulator's 6502 core, VIC-II and 1541**, timed to the cycle, in place of the 4510, VIC-III and a 6510 that worked a line at a time. Games' fast loaders work, as there is a real 1541 in drive 8 for a D64 or G64. The old way is still there, but with only the 4510 : `-4510`, or the menu.
- `SYS 64738` in C64 mode restarts it.

### It follows the reference design

- **The ROMs are files on the SD card**, in `/roms/c65/`, and aren't in the repository or built in. `../roms.md`.
- **The menu, settings, drives, debugger and `control.py` are the C128's**, and so are the shared parts : display, sound, storage, USB, network. The menu keeps its settings.
- The SIDs and CIAs are the C128's too : digis, the ADSR bug and mixed waveforms are done now, and there is a 6581 or an 8580.
- The display can be 50Hz.
- There is a Windows version, `make windows`.
- **Options that changed** : `-go64` is `-c64`, `-disk` is `-8`, `-disk1` to `-disk3` are `-9` to `-11`, `-fast` is `-speed 0`, `-run` isn't needed as `-load` does it, and `-rom` has gone. `control.py`'s `mount` is `disk 8`, `run` is for frames, and `deldisk` is `rm`.
- The licence is GPL version 3, with the parts by others in `NOTICE`.
- The documents are in the reference's layout.

## 23rd December 2026

### C64 mode (`39cd68d`)

- **A 6510 for C64 programs.** Code in RAM is run by a 6510 with the undocumented instructions, which the C65's 4510 hasn't got. The ROM still runs on the 4510. `-4510`, or `$D6FF` bit 1 before `GO64`, turns it off. All 256 opcodes are tested, about 186,000 tests.
- **LOAD turns interrupts back on**, as the C64's does : the patched drive routines didn't.
- **An interrupt waits for one more instruction** on the 6510. Turrican's menu stuck without it.
- Turrican plays. It uses both disks, one after the other, in unit 8.
- The log said "Turbo" for a disk's flat out loading.
- **Smooth scrolling across** : XSCROLL (`$D016` bits 0-2) moves the picture, and the 38 column and 24 row borders are drawn. Before, scrolling games jumped 8 pixels at a time (Armalyte, Turrican).

### Speed

| | Before | After |
| --- | --- | --- |
| hammer, frames a second | 8 | 50, 24 of them drawn |
| multiplex, frames a second | 25 | 50 |
| multiplex flat out | 5.94MHz | 7.07MHz |

- **Turbo** : `POKE 0,65` makes only the CPU and DMA faster, as on a MEGA65, and `POKE 0,64` stops it. 40MHz on a PC ; on the board 19.7MHz in BASIC and 9.3MHz in multiplex (`8618c6f`).
- **Frames are skipped when behind**, so programs keep their speed. `$D6FE` counts the frames drawn (`4a2aa5a`).
- **Flat out is never slower than the C65** for drawing : it skips frames too. Hammer flat out goes from 1.93MHz to 3.54MHz.
- **Core 1 copies the display out** (`3527ab8`), with one DMA for each row (`cef64a0`).
- Bitplanes are drawn 8 pixels at a time, and sprites worked out once a line (`b36d2d1`).
- DMA copies and fills are done in blocks (`73185b7`).
- The CPU finds memory by a pointer for each 4K (`28c270f`), and doesn't check the opcode's range (`5023a79`).

### Debugger, demos and tools

- **Scroll Lock** stops the C65 in the debugger, and runs it again, as F5 and ESC do. The Windows key no longer does (`fa9c909`).
- CY in the debugger is the cycles so far this frame (`a05ee3b`).
- The log says what each core is doing (`7d80ad3`), and the CPU's speed flat out (`73185b7`).
- The **hammer** demo : everything at once, with keys 1-3 to turn parts off (`8c7f8e0`).
- **Fixed : `control.py` could lose sectors writing a disk image**, `d81 put` too. Files put on a disk before this may be damaged (`36723e6`).
- Fixed : the last three lines of the bottom row were all the same (`7d80ad3`).

### Directories

- `source/library` is `source/components`, the test applications are in `source/tests`, and the emulator is `source/c65`. The hello application has gone. `aistatus.md` is the state of the project (`027bdd3`, `e58f2b1`).

## 14th December 2026

- `test65c02` builds for the PC, and `make emulator` makes its generated sources first (`dd66ff6`).

## 13th December 2026

- **Units 8 to 11** work as SD2IEC drives, with D64, D71 and D81 images or directories, in C65 and C64 modes (`c200bde`, `ffaef4a`, `b8f535a`).
- **C64 timing**, found with Rainbow Islands : 63 cycles a line at 1MHz (`30f60ca`), character rows start as YSCROLL says (`ec69b9e`), the raster interrupt flag stays set until `$D019` is written (`045e03f`), and writing `$D01A` acts at once (`cc91f6c`).
- Lines that haven't changed are not redrawn : a busy BASIC loop goes from 92% of a core to 49% (`d0e7f76`).
- The VIC-III can see 128K of the expansion RAM (`ae94bad`) ; `$D0A0` reads back its bits (`3de60ca`).
- The disk menu shows the commit it was built from (`5ea55a6`, `f941136`, `8dfdcfa`), and the debugger's screen has a blank row above and below (`35fb130`).
- `control.py shot` saves the display (`ec69b9e`), and `t64tod64.py` converts tape images (`29c205a`).
- A **65C02 core** and its tests, separate from the C65, for a possible Commander X16 (`b8a6e28`).
- `system.info` : how to pick the project up (`5bfb74a`).

## 12th December 2026

- Sprites that multiplexers can move, and clean raster splits (`ee823e4`) ; CIA timers underflow every latch + 1 cycles (`698cdac`).
- The PC version uses the current directory, or `-storage`, as its SD card ; `make emulators`, `--help` and the `run/` scripts (`7f977ff`).
- Fixed : a "Cache error" that could stop the board starting (`6a948b8`).
- The log has where the time goes, and display rows are copied by DMA (`071b1ab`, `37437c3`).

## 11th December 2026

- The board's hardware : display, USB, keyboard, sound and SD card (`4ab1b89`), and the reference documents (`c0b0a0b`).
- The 4510, its debugger, and the PC version (`ec677e6`). **The ROM starts BASIC 10** (`c534d06`).
- SIDs, the F011 and D81 disks (`a20c382`) ; sprite priority, collisions and joysticks (`8b49f60`).
- `control.py`, the disk menu, flat out, V400, H1280 and MONO, the mouse and the UART (`2253cff`).
- 1MB of expansion RAM, and `basic.py` (`3f6ac4f`) ; DMA modulo (`8272fc3`).
- The demos (`2253cff`, `5ca0b6b`, `bdd7ec5`, `c7c5318`), and the START menu's single keys (`5998dbd`).
- Fixes to the ROM's bugs : ELSE BEGIN, `RUN "NAME"` and APPEND (`c52133a`), CONCAT (`aa30c7c`), and temporary strings (`aa5b0c9`).
- R in the disk menu resets ; cycle counts corrected from the specification (`036fec2`).
