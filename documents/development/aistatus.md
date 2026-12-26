# Status, for an AI picking this up

**Version 1.2 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Written 25th December 2026, so that another model (or person) can carry on. It stands alone : read this first, then the document for the part you are working on. Where it disagrees with `../reference/system.info` (the older handover, 13th December, still good for detail and history), this is right.

Keep it up to date : when you finish a piece of work, change "Where it is now", and `../todo.md`.

## What it is

A Commodore 65 emulator : 4510 CPU, VIC-III, two SIDs, two CIAs, DMA controller, UART, 1MB of expansion RAM, SD2IEC style drives, and a C64 mode that is the C128 emulator's. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, from the same code, on a PC with SDL3. Only the hardware layer differs. It is C, with Python scripts and 64tass demos.

Much of it follows xemu's C65 emulator (LGB, GPL v2 or later). The project is GPL so that code can be used : credit xemu in the header of any file adapted from it.

The owner is Paul Robson. The repository is https://github.com/esp32-systems/commodore-65 (`github.md`).

## Where it is now

- `main` has all of this.
- It follows the reference design (`/aux/systems/common/reference.md`), whose pattern is `/aux/systems/commodore-128`. Most of the shared parts are copies of that project's.
- C65 mode is the 4510 and VIC-III, as before. C64 mode is the C128's 6502, VIC-II and 1541.
- It runs on the PC (Linux and Windows) and the board. `../validation.md` has what was tried.

## Where things are

| | |
| --- | --- |
| `source/c65/` | The application : `main.c`, `menu.c`, `settings.c`, `input.c`, `help.txt`, Makefile |
| `source/components/<part>/` | The parts, each with `include/<part>_module.h` (its interface) and `src/`. `../components` has a page for each |
| `source/components/c65/` | The machine, both modes |
| `source/runtime/` | The PC's version of the hardware layer |
| `source/environment/` | The build system |
| `source/demos/`, `source/scripts/`, `run/` | Demo programs, Python tools, scripts to run the PC version |
| `source/tests/` | Test applications, for the shared parts |
| `build/roms/c65/` | The ROMs, never committed. `../roms.md` |
| `disks/` | C64 games, for testing. Never commit them |

## Build, run, test

```
make -C source/c65 emulator                  the PC version, as build/c65
make -C source/c65 windows                   the Windows one
make -C source/c65 upload                    build, and write to the board
build/c65 -c64 -headless -speed 0 -frames 500 -type 'print 6*7\n' -screenshot 1.ppm
```

`tests.md` has the tests. **The board isn't yours to use** : ask, or wait to be told. One emulator at a time can use `-control`, as they share a TCP port.

## Working rules

- Work on a branch, and merge it to `main` when the owner asks (no pull request is needed). Commit, push or merge only when asked.
- Commit messages : `Part : what changed`, then why.
- Source files start with the boxed header (Name, Purpose, Date, Author). Follow the file you are in : comments aligned in a column, `/** @brief */` on functions.
- Documents are in short plain sentences, with " : " before an explanation. If something the user can see changes, change its document : `limits.md`, `gettingstarted.md`, `components/<part>.md`, `README.md`.

## Traps already found

- **The debugger is always there** (Scroll Lock). While the C65 runs it must take no other key, or programs lose it. `control.py` still answers while it is stopped.
- **`control.py` turns the board's log off** while it is connected, and it comes back when it finishes. Only one program can use the port, so close `make serial` first.
- **A stale CMake cache.** If a PC build fails with "C compiler is not able to compile a simple test program", or complains of a different source directory, remove that application's `build/emulator` and build again. It happened here after a system update removed `/usr/bin/gmake`.
- **An old executable.** A build that fails leaves the older file in `build/`. Check that it succeeded.
- **The ROM reads registers and writes them back** ($D0A0, when it sizes the expansion RAM). A register made writable must read back something harmless to write.
- **Raster interrupts** : the flag stays set until $D019 is written, and writing $D01A updates the interrupt line at once. Rainbow Islands needs both.
- **1MHz is 63 cycles a line**, and the CIAs tick before the CPU's line. Games' screen splits need it.
- **C65 mode runs a scanline at a time**, so tricks that need an exact cycle can't work. C64 mode is to the cycle.
- **Drive traps** must leave the flags as the ROM's routine would, and directory lines must be 32 bytes. C64 loaders call $ED09... directly, not by the jump table.
- **The ROM patches** are for the 911210 ROM only, checked byte by byte, all or none.
- **"Cache error" as the board starts** : an ESP-IDF function inlined into flash code. See `source/components/linker.lf`.
- **PSRAM is slow** : keep what runs often in internal RAM (`KEEPINRAM`). But **code and small data in internal RAM can only be 183K**, and it is nearly full (176K). When it is, the link fails with "discards section". `sdkconfig.defaults` moves the heap and FreeRTOS out of it.
- **BASIC** : INPUT# can't be used in direct mode.
- **The 6510 mustn't run the ROM's 4510 code.** The C64 KERNAL in the C65's ROM has some at `$F7A6` and `$F7C1`, for a reset and RESTORE, and round its serial routines. `C65PatchC64()` changes those while C64 mode runs.
