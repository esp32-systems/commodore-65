# To do

Outstanding work only. **When something is done, take it out of here.** As of 26th December 2026.

## On the PC

- The demos' keys, and the joystick demo.

## On the board

**Only when the owner says that it can be used.**

- 60Hz and 50Hz, a mouse, a gamepad and the UART.
- `hammer` draws 26 frames a second. Core 0 waits 15% of the time for core 1 to output the lines, and drawing the sprites is 24%. The C65's memory is in PSRAM : making room for it inside the chip would help.

## Later, if wanted

- UART : synchronous mode, and line errors.
