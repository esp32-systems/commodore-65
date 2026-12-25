# Plans

`brief.md` is what the owner first asked for. The C65 mode was finished before there was a reference design, so there are no phases for it here.

## To the reference design, 25th December 2026

The owner : "import the vic code and the c64 mode only floppy emulator from the commodore 128 system ; update it to reference standards ; and check it briefly locally and the board".

- [x] The shared parts, build, runtime, menu, settings, debugger and `control.py` from `commodore-128`.
- [x] C64 mode with the C128's VIC-II, 6502 and 1541.
- [x] The ROMs on the SD card, and out of the repository.
- [x] Windows version.
- [x] Checked on the PC.
- [x] Checked on the board.
- [x] Documents.

## Decisions

| | |
| --- | --- |
| C64 mode's ROMs | The C65's own, not a C64's, so only two ROM files are needed. Its serial routines are still the C64's, inside it |
| A real C65's C64 mode | Kept, as a choice, with the 4510 only. The 6510 that ran a line at a time has gone |
| The two video chips | Both are kept. The VIC-III draws C65 mode, and the VIC-II C64 mode. They share only the display |

## Put off till later

- Whether to put it on GitHub, and take the ROM out of its history : the owner's to decide.
