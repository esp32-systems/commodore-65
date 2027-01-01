# Changes

What has changed, newest first, from the commits (their ids are in brackets) ; `git log` has the details. Speeds are the board's.

## 1st January 2027 : version 1.8

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.7

- **On the SD card, everything but the ROMs is in `/software/commodore-65`**, which was `/commodore-65`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/commodore-65`.
- **The 4510's decimal `SBC` sets the overflow flag as the C65 specification says**, for a signed overflow. It was a copy of the carry. The carry was wrong too for some bytes that aren't decimal, and so was the answer.
- **The 65C02's decimal `SBC` is right for bytes that aren't decimal** (with a digit from A to F) as well : `$00 - $0F` is `$8B`, not `$9B`. No program is known to need it. Found by the published tests of each opcode, in the Foenix F256's emulator.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 31st December 2026 : version 1.6

- **A drive can have no disk in it** : "(none)" in the menu's list, or `control.py eject`.
- **Fast CIA timers take much less of the board's time.** One that has gone past 0 many times is worked out at once, not each time, unless each matters. `hammer` flat out goes from 3.54MHz to 5.99MHz, and at real speed 21 frames a second are drawn, not 17.
- **1280 across is drawn and output faster.** 8 pixels of one colour are done at once, the side borders (which don't show) aren't drawn, and core 1 goes through a line once, not twice. `hammer` goes to 6.6MHz flat out, and 26 frames a second drawn.
- **Sprites are drawn faster in C65 mode.** They are only worked out again when they aren't the same as on the line before, and are drawn a run of pixels at a time. `hammer` goes to 7.1MHz flat out, and 30 frames a second drawn.
- **The SIDs take a fifth less time**, and sound exactly the same. What only changes when a register is written is worked out then, not at each step. `hammer` goes to 7.5MHz flat out, and 33 frames a second drawn.
- **Loud sounds no longer distort.** Three loud voices on a SID were more than 16 bits, so their tops were cut off. Everything is half as loud, so turn the volume up. Found by comparing with MAME's SID and VICE's reSID.
- **A hundred C64 games were tried in C64 mode** : 89 play, on the PC and on the board. `../mass-c64.md` has them all.

## 29th December 2026 : version 1.5

- **Reset is turning it off and on**, so nothing of the last game is left in RAM. In C64 mode, one that had put its own start at `$8000` was started again. The test is `source/tests/restart.py`.

## 29th December 2026 : version 1.4

- **On the SD card, the ROMs go in `/systems/roms/commodore-65`**, which were in `/roms`. **Everything else is in `/commodore-65`**, which was `/c65`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/commodore-65`**, if it is there and nothing has been chosen yet, and not at the top of the card.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

From the Commodore 64 emulator, which was compared with VICE more closely. All but the first are in C64 mode :

- **The CIAs' serial register takes as long as it should to send**, by timer A, with its interrupt in the right cycle. It was sent at once.
- **The scroll register (`$D016`) can change in the middle of a line** without spoiling the character it is in. The side borders open where they should.
- **A picture moved across by a late bad line (VSP, FLI)** has the right first line, and the right rubbish at its left.
- **`$D012` is right in the cycle that line 0 starts.**
- **The picture no longer jumps by 8 lines when a program changes the VIC just as a bad line ends**, as Turrican 2 does for its title.
- **On the board, the CPU no longer waits for the 1541 on the other core** each time a program reads `$DD00`. It runs the drive itself, so fewer frames are late.
- **Sprites that end just before a bad line no longer hold the CPU up on the next line as well.** Creatures noticed, and stopped at a blue screen after its title.
- **What is read where there is nothing** (`$DE00` to `$DFFF`, and the top half of colour RAM) is what the VIC has just fetched, not `$FF`. Rock'n Wrestle needs it.
- **Quick LOAD leaves a file that takes over the STOP vector to the KERNAL**, as F-14 Tomcat does to start itself.
- **`STA` with an index reads the address before it writes to it**, which clears a CIA's flags. Pool Billard needs it.
- **An instruction can end in the VIC's registers**, as one at `$CFFF` does.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- The mouse's right button is the right one. It was the middle one.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.

## 26th December 2026 : version 1.2

- **Relative files.** `OPEN2,8,2,"NAME,L,"+CHR$(50)` makes one with records of 50 bytes, and the drive's `P` command goes to a record. They work in `.d64`, `.d71` and `.d81` images, as the real drives have them, and in directories, as `.rel` files (a byte with the records' length, then the records).

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **The VIA's timer 1 doesn't go off again after a one shot** if free running is turned on later, until the timer is written. The Oric's ROM showed it.
- **"Restart, and run "START"" works.** The menu's RETURN was still held as it typed, and it typed more than BASIC had room for.
- **LOAD from the 1541 is quick** in C64 mode : the drive finds the file and opens it, and the rest is copied from the D64 in no time. "The 1541 loads" in the menu, and `-slowdrive`, make it a real one's speed.
- **Everything can run flat out while the 1541 is used** ("Quick, flat out"), for games with their own loaders.
- **Changing the speed to flat out no longer crashes** the PC version (a division by 0).
- **The first joystick can have both ports** ("First joystick" in the menu). If there is a second gamepad, each has its own.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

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

### C64 mode (`bdfa3b0`)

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

- **Turbo** : `POKE 0,65` makes only the CPU and DMA faster, as on a MEGA65, and `POKE 0,64` stops it. 40MHz on a PC ; on the board 19.7MHz in BASIC and 9.3MHz in multiplex (`2e68220`).
- **Frames are skipped when behind**, so programs keep their speed. `$D6FE` counts the frames drawn (`656a963`).
- **Flat out is never slower than the C65** for drawing : it skips frames too. Hammer flat out goes from 1.93MHz to 3.54MHz.
- **Core 1 copies the display out** (`0ed4e09`), with one DMA for each row (`17e9a5e`).
- Bitplanes are drawn 8 pixels at a time, and sprites worked out once a line (`c2cc06c`).
- DMA copies and fills are done in blocks (`6c524ad`).
- The CPU finds memory by a pointer for each 4K (`d2e931c`), and doesn't check the opcode's range (`4ed95ab`).

### Debugger, demos and tools

- **Scroll Lock** stops the C65 in the debugger, and runs it again, as F5 and ESC do. The Windows key no longer does (`f6de8a1`).
- CY in the debugger is the cycles so far this frame (`2454249`).
- The log says what each core is doing (`0b05051`), and the CPU's speed flat out (`6c524ad`).
- The **hammer** demo : everything at once, with keys 1-3 to turn parts off (`dfcafad`).
- **Fixed : `control.py` could lose sectors writing a disk image**, `d81 put` too. Files put on a disk before this may be damaged (`b089db2`).
- Fixed : the last three lines of the bottom row were all the same (`0b05051`).

### Directories

- `source/library` is `source/components`, the test applications are in `source/tests`, and the emulator is `source/c65`. The hello application has gone. `aistatus.md` is the state of the project (`b6128a4`, `b87ecf5`).

## 14th December 2026

- `test65c02` builds for the PC, and `make emulator` makes its generated sources first (`ef019be`).

## 13th December 2026

- **Units 8 to 11** work as SD2IEC drives, with D64, D71 and D81 images or directories, in C65 and C64 modes (`ecf7b90`, `3e8e123`, `23a505a`).
- **C64 timing**, found with Rainbow Islands : 63 cycles a line at 1MHz (`a243158`), character rows start as YSCROLL says (`b348fc4`), the raster interrupt flag stays set until `$D019` is written (`e0b9fdd`), and writing `$D01A` acts at once (`6e812b9`).
- Lines that haven't changed are not redrawn : a busy BASIC loop goes from 92% of a core to 49% (`9103bb6`).
- The VIC-III can see 128K of the expansion RAM (`6f58c2b`) ; `$D0A0` reads back its bits (`c1f61cc`).
- The disk menu shows the commit it was built from (`7785669`, `435285c`, `4f3e885`), and the debugger's screen has a blank row above and below (`71efdff`).
- `control.py shot` saves the display (`b348fc4`), and `t64tod64.py` converts tape images (`c0373fc`).
- A **65C02 core** and its tests, separate from the C65, for a possible Commander X16 (`b3038b7`).
- `system.info` : how to pick the project up (`df1468d`).

## 12th December 2026

- Sprites that multiplexers can move, and clean raster splits (`544fd24`) ; CIA timers underflow every latch + 1 cycles (`6bcae45`).
- The PC version uses the current directory, or `-storage`, as its SD card ; `make emulators`, `--help` and the `run/` scripts (`7c44eb8`).
- Fixed : a "Cache error" that could stop the board starting (`35bbb72`).
- The log has where the time goes, and display rows are copied by DMA (`9de0f33`, `0aad459`).

## 11th December 2026

- The board's hardware : display, USB, keyboard, sound and SD card (`4ab1b89`), and the reference documents (`69daf7e`).
- The 4510, its debugger, and the PC version (`94397a0`). **The ROM starts BASIC 10** (`293beaf`).
- SIDs, the F011 and D81 disks (`9291909`) ; sprite priority, collisions and joysticks (`6ece4e6`).
- `control.py`, the disk menu, flat out, V400, H1280 and MONO, the mouse and the UART (`d9d514f`).
- 1MB of expansion RAM, and `basic.py` (`2ba666f`) ; DMA modulo (`8160e62`).
- The demos (`d9d514f`, `9be492d`, `92cfdec`, `80fbb2b`), and the START menu's single keys (`d1f0099`).
- Fixes to the ROM's bugs : ELSE BEGIN, `RUN "NAME"` and APPEND (`f1bd51e`), CONCAT (`5b822be`), and temporary strings (`79be4e6`).
- R in the disk menu resets ; cycle counts corrected from the specification (`1ddb48f`).
