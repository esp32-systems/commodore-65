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

### C64 mode (`4641412`)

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

- **Turbo** : `POKE 0,65` makes only the CPU and DMA faster, as on a MEGA65, and `POKE 0,64` stops it. 40MHz on a PC ; on the board 19.7MHz in BASIC and 9.3MHz in multiplex (`6471b36`).
- **Frames are skipped when behind**, so programs keep their speed. `$D6FE` counts the frames drawn (`a5767f1`).
- **Flat out is never slower than the C65** for drawing : it skips frames too. Hammer flat out goes from 1.93MHz to 3.54MHz.
- **Core 1 copies the display out** (`42cf048`), with one DMA for each row (`8cd9864`).
- Bitplanes are drawn 8 pixels at a time, and sprites worked out once a line (`3f46460`).
- DMA copies and fills are done in blocks (`f5e4c69`).
- The CPU finds memory by a pointer for each 4K (`2ae3724`), and doesn't check the opcode's range (`5449b2b`).

### Debugger, demos and tools

- **Scroll Lock** stops the C65 in the debugger, and runs it again, as F5 and ESC do. The Windows key no longer does (`81ec726`).
- CY in the debugger is the cycles so far this frame (`888cdc7`).
- The log says what each core is doing (`3e94357`), and the CPU's speed flat out (`f5e4c69`).
- The **hammer** demo : everything at once, with keys 1-3 to turn parts off (`16edb3b`).
- **Fixed : `control.py` could lose sectors writing a disk image**, `d81 put` too. Files put on a disk before this may be damaged (`59b4547`).
- Fixed : the last three lines of the bottom row were all the same (`3e94357`).

### Directories

- `source/library` is `source/components`, the test applications are in `source/tests`, and the emulator is `source/c65`. The hello application has gone. `aistatus.md` is the state of the project (`4d57ed6`, `1146316`).

## 14th December 2026

- `test65c02` builds for the PC, and `make emulator` makes its generated sources first (`a898a51`).

## 13th December 2026

- **Units 8 to 11** work as SD2IEC drives, with D64, D71 and D81 images or directories, in C65 and C64 modes (`c325f2e`, `94da259`, `ac57994`).
- **C64 timing**, found with Rainbow Islands : 63 cycles a line at 1MHz (`6b2995e`), character rows start as YSCROLL says (`83a2188`), the raster interrupt flag stays set until `$D019` is written (`26a674f`), and writing `$D01A` acts at once (`7863985`).
- Lines that haven't changed are not redrawn : a busy BASIC loop goes from 92% of a core to 49% (`9b184a1`).
- The VIC-III can see 128K of the expansion RAM (`29db145`) ; `$D0A0` reads back its bits (`73008bb`).
- The disk menu shows the commit it was built from (`0e94717`, `6fb9201`, `81fee7c`), and the debugger's screen has a blank row above and below (`e89a0e8`).
- `control.py shot` saves the display (`83a2188`), and `t64tod64.py` converts tape images (`00f4e50`).
- A **65C02 core** and its tests, separate from the C65, for a possible Commander X16 (`bee9905`).
- `system.info` : how to pick the project up (`6b673ec`).

## 12th December 2026

- Sprites that multiplexers can move, and clean raster splits (`36b96da`) ; CIA timers underflow every latch + 1 cycles (`e659d37`).
- The PC version uses the current directory, or `-storage`, as its SD card ; `make emulators`, `--help` and the `run/` scripts (`1eb3c6b`).
- Fixed : a "Cache error" that could stop the board starting (`be1ab7c`).
- The log has where the time goes, and display rows are copied by DMA (`c9a2a6a`, `cc15b4b`).

## 11th December 2026

- The board's hardware : display, USB, keyboard, sound and SD card (`4ab1b89`), and the reference documents (`556223b`).
- The 4510, its debugger, and the PC version (`d0a0d4f`). **The ROM starts BASIC 10** (`dd67730`).
- SIDs, the F011 and D81 disks (`98752ff`) ; sprite priority, collisions and joysticks (`7227dec`).
- `control.py`, the disk menu, flat out, V400, H1280 and MONO, the mouse and the UART (`1322cb1`).
- 1MB of expansion RAM, and `basic.py` (`6b7b148`) ; DMA modulo (`4a72e6e`).
- The demos (`1322cb1`, `0d4480a`, `7e01c21`, `bd32353`), and the START menu's single keys (`4cc6cfb`).
- Fixes to the ROM's bugs : ELSE BEGIN, `RUN "NAME"` and APPEND (`b44fe46`), CONCAT (`d46c3f2`), and temporary strings (`3760085`).
- R in the disk menu resets ; cycle counts corrected from the specification (`dd5c514`).
