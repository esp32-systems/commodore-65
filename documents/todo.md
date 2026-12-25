# To do

Outstanding work only. **When something is done, take it out of here.** As of 25th December 2026.

## On the PC

- Play more C64 games through, now that C64 mode is the C128's : Armalyte, Turrican, Bubble Bobble, Rainbow Islands, Last Ninja 2.
- The UART, since the runtime became the C128's.
- `source/scripts/control.py` : `d81 rm` and `d81 mv`, in the new version.
- The demos' keys, and the joystick demo.

## On the board

**Only when the owner says that it can be used.**

- Mayhem in Monsterland past its introduction.
- The menu, the debugger, 60Hz and 50Hz, a mouse, a gamepad and the UART.
- `hammer` draws 17 frames a second, and drew 24 before : the C65's memory is in PSRAM now. Making room for it inside the chip would help.

## For the owner

- Listen to the sound, in both modes.
- **Whether it goes on GitHub.** The C65's ROM is still in the repository's history, and on Codeberg. `development/github.md`.

## Later, if wanted

- VIC-III : registers changed in the middle of a line, and sprites in the top and bottom borders.
- DMA : XY_MOD, and the interrupt.
- UART : synchronous mode, and line errors.
- Drives : REL files, HEADER and COPY.
