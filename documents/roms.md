# ROMs

The C65 needs two. Neither is built in.

## Where they go

**`/systems/roms/commodore-65/` on the SD card**, each as a file of its own, with the name it has below. Make the two directories, and put them there. There is nothing to build or join.

- If either is missing, or is the wrong size, the display lists it. It starts by itself when they are both there.
- Or put them in `build/roms/commodore-65` on the PC (below), and send them to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/commodore-65/` in that. If they aren't there, `build/roms/commodore-65/`, beside the program, is looked in.

## What is needed

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `911210.bin` | 131072 | All of the C65's : BASIC 10, the KERNAL, the DOS, and C64 mode's BASIC, KERNAL and characters | `3c56839adfe427e55eca079b809d88422b481002c6b11d7b4617c685f3f0828a` |
| `dos1541-325302-01+901229-05.bin` | 16384 | The 1541's DOS, for C64 mode's drive 8 | `d1d45afb46fd4e2b48d93ca367b889d75654a3b7acf73044e51f6d880c09369e` |

The first is version V0.9B.911210. The log calls it 911203, which is its DOS's date. Other versions of 128K can be used under the same name, but the fixes to its bugs, the drives and C64 mode's 6510 are only for this one : see `components/rompatch.md`.

## Getting them

Neither has a project of its own that gives it away.

- **Your own C65 or 1541** : read from the chips.
- **The 1541's** : VICE, https://vice-emu.sourceforge.io/, has it in its `data/DRIVES` directory. C64 Forever, sold by Cloanto, https://www.c64forever.com/, says that it has Commodore's ROMs legally. It hasn't been checked that this one is there.
- **The C65's** : no place that is known to have permission has been found. This one came with the project. There are many versions, so check the sum.

To copy them to `build/roms/commodore-65`, checking each one's SHA-256 (the second name can be left out) :

```
python3 source/scripts/getroms.py /path/to/vice/data /path/to/the/c65/rom
```

## May they be published?

No. They are Commodore's and Microsoft's.

## Checking

```
sha256sum <file>
```
