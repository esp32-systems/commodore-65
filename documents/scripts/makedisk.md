# makedisk.py : making a disk from PRG files

`source/scripts/makedisk.py` makes a D81 disk image (800K, as the C65's drive, and the 1581, format them) holding PRG files.

```
makedisk.py <image.d81> <disk name> <file.prg> ...
makedisk.py games.d81 "games" invaders.prg build/snake.prg
```

- Each file goes on the disk as a PRG, named as the file without `.prg` and its directory (`build/snake.prg` is `SNAKE`). The first two bytes of a PRG are the address it loads at.
- The disk is new each time : anything in an image of the same name is replaced.
- It uses `control.py`'s D81 code, on an image in memory, so it needs nothing else (pyserial is not needed). Both must be in the same directory.

The demos' Makefile (`source/demos/Makefile`) makes `default.d81` with it. To change a disk that already exists, on the SD card or the PC's storage, use `control.py d81 put` (see [control.md](control.md)).
