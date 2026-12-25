# What it has that a real C65 doesn't

What it lacks, or does differently without meaning to, is in `limits.md`. How to use these is in `usage.md`.

## Speed

- **Turbo** : `POKE 0,65`, as on a MEGA65, the menu or Ctrl-F12. Only the CPU and DMA are faster.
- **Flat out**, or 2 to 16 times : everything is faster.

## C64 mode

- **It is a C64**, not a C65 doing its best : a 6510 with the undocumented instructions, a VIC-II timed to the cycle, and a 1541 with its own CPU, so games' fast loaders work. The menu can have a real C65's instead.
- It can start there, without `GO64`.

## Memory

- **1MB of expansion RAM**, as the C65's RAM card would give it. BASIC sees it as banks 8 to 15.

## Disks

- **Four drives**, units 8 to 11, are always there.
- **A disk is a file on the SD card** : a D64, D71, D81 or G64. **A directory can be a disk too**, with its files as they are.
- They are quicker than real drives, as the KERNAL's own routines are answered at once.

## Picture and sound

- **The display can be 50Hz**, in step with a PAL C65, if the monitor shows that.
- **Either SID**, the 6581 or the 8580, is chosen in the menu.

## The ROM and the DMA controller

- **Bugs in the ROM are fixed as it starts** : ELSE BEGIN, `RUN "NAME"` in a program, APPEND, CONCAT, and temporary strings. `components/rompatch.md`.
- **The DMA controller's modulo mode** (rectangles) is done as the C65 specification describes it. Xemu and the MEGA65 don't do it.

## Keyboard, joysticks, mouse and serial port

- **USB** keyboards, gamepads and mice are used. The mouse is a 1351 to a program, and the keypad is a joystick.
- **The UART** is the board's UEXT connector (3.3V), or a TCP port on the PC.

## For writing programs

- **A debugger** (Scroll Lock), for both CPUs.
- **Control from a PC**, by `source/scripts/control.py` : copying files, making and changing disks, typing, looking at memory, saving the picture, and putting a program in memory to run.
- **`basic.py`** turns BASIC written in a text file into a PRG, and **`makedisk.py`** makes a D81 of them (`scripts/`).
- **Twelve demos** in `source/demos`, commented to be read.
