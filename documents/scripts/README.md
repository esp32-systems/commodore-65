# The scripts

Python 3 programs, in `source/scripts`, run on the PC.

| Script | Does |
| --- | --- |
| [control.py](control.md) | Controls the emulator, on the board or the PC : files, disks, typing, the screen, memory |
| [basic.py](basic.md) | Turns a BASIC program written as text into a PRG file |
| [makedisk.py](makedisk.md) | Makes a D81 disk image from PRG files |
| [bin2c.py](bin2c.md) | Turns a binary file (the ROM) into a C array, when building |

Only `control.py` needs anything more than Python : pyserial, to talk to the board.
