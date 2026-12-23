# Status, for an AI picking this up

Written 23rd December 2026, so that another model (or person) can carry on. It stands alone : read this first, then the document for the part you are working on. Where it disagrees with `reference/system.info` (the older handover, 13th December, still good for detail and history), this is right.

Keep it up to date : when you finish a piece of work, change "Where it is now" and "What is left".

## What it is

A Commodore 65 emulator : 4510 CPU, VIC-III, two SIDs, two CIAs, DMA controller, UART, 1MB of expansion RAM, SD2IEC style drives, and the 911210 ROM built in. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, from the same code, on a PC with SDL3. Only the hardware layer differs. It is C, with Python scripts and 64tass demos.

Much of it follows xemu's C65 emulator (LGB, GPL v2 or later). The project is GPL so that code can be used : credit xemu in the header of any file adapted from it.

The owner is Paul Robson. The repository is https://codeberg.org/paulscottrobson/c65-emulator (Codeberg, so `gh` doesn't work).

## Where it is now

- Branch `cpu65c02` was merged to `main` on 23rd December 2026. Its first two commits (`b8a6e28`, `dd66ff6`) add a WDC 65C02 core, for a possible Commander X16. **Only the CPU and its tests exist** : nothing in the C65 uses it, and there is no X16 machine (no VERA, no ROM).
- On top of that, also pushed : the reorganisation of the directories (below), the debugger's keys and its cycles this frame, the log by core, the hammer demo, the disk image fix in `control.py`, the VIC-III's output on core 1, faster drawing, DMA and CPU, frames skipped to keep up, and turbo (`POKE 0,65`).
- Then, also pushed : a **6510** for programs in C64 mode (`cpu6510_execute.h`), the drives' routines clearing I there, `changes.md`, and smooth scrolling across (XSCROLL, 38 columns, 24 rows). Rainbow Islands, Turrican, Bubble Bobble, Armalyte and Last Ninja 2 play on the board. Mayhem in Monsterland (the FairLight copy) doesn't : its fast loader runs code in the 1541, and it waits at $C040 for an answer.

### The reorganisation

| Was | Is now |
| --- | --- |
| `source/library/` | `source/components/` |
| `source/apps/c65/` | `source/c65/` |
| `source/apps/test*/` | `source/tests/test*/` |
| `source/apps/hello/` | removed (the BASIC demo `source/demos/hello` is a different thing, and stays) |
| `documents/library/` | `documents/components/` |
| `documents/` : `c65-system.rom`, `c65.txt`, the board's manual, `system.info` | `documents/reference/` |

The makefiles, CMake files, comments and documents were changed to match. Also, `testcpu` lost an unused variable that GCC 16 rejects (the PC build uses `-Werror`).

ESP-IDF names a component after its directory, so an application's `CMakeLists.txt` now says `REQUIRES components`, not `REQUIRES library`. The code and documents still call it "the library" in prose, and `LIBDIR`, `LIBRARY_PARTS` and so on keep their names.

Checked after the moves (23rd December 2026) :

- PC : all seven applications build ; the C65 boots to READY in C65 and C64 modes, and DIR lists the demo disk. Both CPU tests pass.
- Board : the C65 was uploaded, boots to READY, runs typed BASIC, and its log is normal (35% of a core at READY). The test applications compile, except `testinput`, whose board compile was not finished (its PC build is fine). None of them was run on the board.

## Where things are

| | |
| --- | --- |
| `source/c65/` | The emulator application : `main.c`, `help.txt`, Makefile. `c65_rom.c` is made from the ROM, not committed |
| `source/components/<part>/` | The parts, each with `include/<part>_module.h` (its interface) and `src/` |
| `source/components/c65/` | The machine : `c65_machine.c` (memory map, scanline loop), `c65_io.c`, `c65_drive.c` and `c65_image.c` (units 8-11), `c65_patches.c` (ROM fixes), `c65_diskmenu.c`, `c65_keyboard.c`, `c65_uart.c`, `c65_fdc.c` (F011, given no disk) |
| `source/components/cpu4510`, `vic3`, `sid`, `cia`, `dma` | The chips. `cpu4510/debugger` is the debugger |
| `source/components/cpu65c02` | The 65C02 core, separate from the C65 |
| `source/components/display`, `sound`, `storage`, `usb`, `hid`, `keyboard`, `common`, `control` | The hardware layer, and `control.py`'s link |
| `source/runtime/` | The PC's version of the hardware layer. `runtime/storage` is its "SD card" (not committed) |
| `source/tests/<test>/` | Test applications, for the board and the PC |
| `source/environment/` | The build system : `board.make` (PlatformIO), `emulator.make` (PC), `common.linux.make` (tools, serial port) |
| `source/demos/`, `source/scripts/`, `run/` | Demo programs, Python tools, scripts to run the PC version |
| `documents/` | `gettingstarted.md` (use), `install.md` (building), `limits.md` (what isn't emulated), `hardware.md` (the board), `rompatch.md` (ROM fixes), `specification.md` (the owner's original brief), `components/` (each part), `scripts/` (each script), `reference/` (material from elsewhere, and `system.info`) |

A new part has to be added in two places : `source/components/CMakeLists.txt` (board) and `source/runtime/CMakeLists.txt` (PC).

## Build, run, test

From the top directory :

```
make emulators                               everything for the PC, into build/
make -C source/c65 emulator                  just the C65, as build/c65
run/c65.sh [options]                         run it (build/c65 --help)
make                                         compile everything for the board (about a minute each)
make -C source/c65 upload                    build, and write to the board (/dev/ttyACM0)
make -C source/c65 serial                    the board's log (interactive : picocom)
make -C source/components/cpu4510/test       4510 against xemu's, and the 6510 (every opcode, about 186,000 tests)
make -C source/components/cpu65c02/test      65C02, Klaus Dormann's tests
make -C source/demos                         the demo disk, build/default.d81
```

The first run of the tests and the board build download things (xemu, Dormann's tests, TinyUSB, ESP-IDF).

To test the PC version without a window :

```
(timeout 60 run/c65.sh -headless -control > /tmp/c65.log 2>&1 &)     add -go64 for C64 mode
C="python3 source/scripts/control.py -r"                             without -r it talks to the board
until $C screen | grep -q READY; do sleep 1; done
$C type 'print 1+1\n' ; $C screen
pkill -x c65
```

- Use `-headless`, not `SDL_VIDEODRIVER=dummy` (it barely runs).
- One emulator at a time : they share TCP port 6565, and a second silently talks to the first.
- `control.py shot <file>` saves the display as a PPM, to check what is drawn.

**Test what a change affects, not everything every time** (the owner asked for this). Build the C65 for the PC and try the change. Run a CPU's tests only if that CPU changed, C64 mode only if it could be affected, and upload to the board for start up, memory, timing, hardware or build changes. Build all the test applications only if the build system or the shared hardware layer changed.

## Working rules

- Work on a branch, and merge it to `main` when the owner asks (no pull request is needed). Commit, push or merge only when asked.
- Commit messages : `Part : what changed`, then why.
- Source files start with the boxed header (Name, Purpose, Date, Author). Follow the file you are in : comments aligned in a column, `/** @brief */` on functions.
- Documents are in short plain sentences, with " : " before an explanation. If something the user can see changes, change its document : `limits.md`, `gettingstarted.md`, `components/<part>.md`, `README.md`.

## What is left

Nothing here has been started, and the owner hasn't chosen what is next : ask.

1. Perhaps the X16 : the core takes about 40% of one of the board's cores at 8MHz, measured on the board (`components/cpu65c02.md`).
2. From `limits.md` :
    - VIC-III : register changes in the middle of a line (FLI) ; sprites in the top and bottom borders.
    - SID : the ADSR bug, combined waveforms, volume register digis ; changes are heard up to 20ms late.
    - DMA : XY_MOD, and the interrupt. MIX and SWAP are best guesses.
    - CIA : the time of day alarm. UART : synchronous mode, line errors.
    - Drives : REL files, block commands, HEADER, COPY and so on. No real IEC bus, so no fast loaders.

Loose ends :

- `disks/` is not tracked : C64 games, used for testing. Don't commit them. It isn't in `.gitignore`.
- **The board can't always keep up.** Measured 23rd December 2026, with the VIC-III's output on core 1 : BASIC 50 frames a second (35% of core 0), the multiplex demo 50 (25 before), hammer 50 with 24 of them drawn (8 before) : frames are skipped to keep up (`C65RunFrame()`). The log (`make serial`) shows it.
- **The CPU core's size matters on the board** (the instruction cache is small). Making it smaller has made it faster each time ; jumping straight from opcode to opcode doubled it, and was 4 to 12% slower. Flat out, multiplex runs the CPU at 7.07MHz, 1.99 times a C65's.
- **Turbo** (`POKE 0,65`, as the MEGA65) gives each line more CPU cycles, as many as there is time for (`_AdjustTurbo()`) : 40MHz on a PC, and on the board 9.3MHz in multiplex and 19.7MHz in BASIC, with 40 of the 50 frames drawn.
- `limits.md` says the C65 takes about 65% of a core. That is from before `d0e7f76`, which measured a busy BASIC loop at 49%.
- `components/c65.md` calls the ROM version 911203. That is its DOS's date, which picks the DMA controller's revision ; everywhere else it is the 911210 ROM.
- Two comments name documents that aren't here : `gamepad.md` (`hid/src/gamepad/generic.c`) and `debugspec.md` (`cpu4510/debugger/debugger.c`, from another project).

## Traps already found

- **The debugger is always there** (Scroll Lock stops the C65 ; Scroll Lock, F5 or Escape runs it). While the C65 runs it must take no other key, or programs lose it. It runs when the key is released, so the C65 doesn't see an Escape. While stopped, `control.py` gets no answer.
- **`control.py` turns the board's log off** while it is connected, and it comes back when it finishes. Only one program can use the port, so close `make serial` first.
- **A stale CMake cache.** If a PC build fails with "C compiler is not able to compile a simple test program", or complains of a different source directory, remove that application's `build/emulator` and build again. It happened here after a system update removed `/usr/bin/gmake`.
- **An old executable.** `make emulators` stops at the first failure and leaves the older files in `build/`. Check it succeeded, and the file's date, before trusting a test.
- **The ROM reads registers and writes them back** ($D0A0, when it sizes the expansion RAM). A register made writable must read back something harmless to write.
- **Raster interrupts** : the flag stays set until $D019 is written, and writing $D01A updates the interrupt line at once. Rainbow Islands needs both.
- **1MHz is 63 cycles a line**, and the CIAs tick before the CPU's line. Games' screen splits need it.
- **The machine runs a scanline at a time**, so tricks that need an exact cycle can't work.
- **Drive traps** must leave the flags as the ROM's routine would, and directory lines must be 32 bytes. C64 loaders call $ED09... directly, not by the jump table.
- **The ROM patches** are for the 911210 ROM only, checked byte by byte, all or none.
- **"Cache error" as the board starts** : an ESP-IDF function inlined into flash code. See `source/components/linker.lf`.
- **PSRAM is slow** : keep what runs often in internal RAM (`KEEPINRAM`).
- **BASIC** : INPUT# can't be used in direct mode. `control.py -w type` waits for READY, which entering a numbered line doesn't print, so type a program in one go.
