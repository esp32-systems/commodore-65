# control.py : controlling the emulator from the PC

`source/scripts/control.py` controls the emulator, on the board (through the USB-C port) or on the PC (started with `make run ARGS=-control`). It can copy files and disks to and from the SD card, change disks, type into the C65, read its screen, and look at and change its memory and registers.

While it is talking to the board the board's log is turned off, so the two don't get mixed up. It comes back when `control.py` finishes (or 10 seconds after it stops answering).

```
control.py [options] <command> ...
```

It needs Python 3, and pyserial (`pip install pyserial`) for the board. On Linux the board's port needs permission : add yourself to the `dialout` group (see `install.md`).

| Option | Does |
| --- | --- |
| `-r` | The emulator on the PC, rather than the board |
| `--port <port>` | The board's port (default `/dev/ttyACM0`, or `COM3` on Windows), or `tcp:host:port` |
| `-w` | `type`, `run` : wait until the C65 says READY. |
| `-t <seconds>` | How long `-w` waits (30) |
| `-p` | `peek`, `poke` : physical (20 bit) addresses, rather than the CPU's |
| `-v` | Show what is sent and received |

Numbers are in hex; `$` or `0x` may go in front, and `#` in front is decimal.

## Files on the SD card

| Command | Does |
| --- | --- |
| `ls [dir]` | List a directory |
| `get <file> [local]` | Copy a file from the SD card to the PC |
| `put <local> [file]` | Copy a file from the PC to the SD card |
| `rm <file>` | Delete a file (or an empty directory) |
| `mv <old> <new>` | Rename a file |
| `mkdir <dir>` | Make a directory |

## Files on a disk

These work on a D81 disk image on the SD card : the one in drive 0 (unit 8), unless one is named (a name ending in `.d81`). The C65 sees the change straight away, as if the disk had been taken out and put back.

| Command | Does |
| --- | --- |
| `d81 ls [image]` | List the disk, as DIR does |
| `d81 get [image] <name> [local]` | Copy a file off the disk (to `name.prg`) |
| `d81 put [image] <local> [name]` | Copy a file onto the disk, as a PRG (the name defaults to the PC file's, without `.prg`) |
| `d81 rm [image] <name>` | Delete a file on the disk |
| `d81 mv [image] <old> <new>` | Rename a file on the disk |

## Disks and drives

| Command | Does |
| --- | --- |
| `newdisk <image> [name] [id]` | Make a new, empty disk |
| `deldisk <image>` | Delete a disk (taking it out of its drive first) |
| `mount [drive] <image or dir/>` | Drive 0-3 (unit 8-11, 0 if not given) uses a D64, D71 or D81 image, or a directory's files |
| `umount [drive]` | The drive uses the top directory |
| `disks` | What each drive (unit) uses |

## The C65

| Command | Does |
| --- | --- |
| `type <text>` | Type, as on the keyboard |
| `screen` | Print the text screen |
| `regs` | Show the CPU's registers |
| `regs pc=2000 a=1` | Change them (A X Y Z B SP PC P) |
| `peek <address> [count]` | Show memory (64 bytes, unless a count is given) |
| `poke <address> <byte> ...` | Change memory |
| `load <file.prg> [address]` | Put a program from the PC straight into memory, as DLOAD would |
| `run` | Type RUN |
| `shot [local]` | The display, as a 1280 x 720 PPM file on the PC (`shot.ppm`) |
| `reset` | Reset the C65 (the disks stay in) |
| `pause`, `resume` | Stop and start the C65 |

In `type`, `\n` or `{return}` is RETURN, and these are keys : `{stop}` `{home}` `{clr}` `{del}` `{inst}` `{up}` `{down}` `{left}` `{right}` `{f1}`-`{f8}` `{esc}` `{tab}` `{help}`. Letters are typed as capitals, as the C65 shows them. Put the text in single quotes, so the shell leaves it alone.

## Examples

```
control.py newdisk games.d81 "GAMES" 01        a new disk
control.py d81 put games.d81 invaders.prg      a program onto it
control.py mount games.d81                     into drive 0 (unit 8)
control.py -w type 'dload "invaders"\nrun\n'   load and run it

control.py load test.prg ; control.py -w run    run a program straight from the PC
control.py screen                              what is on the screen

control.py -r d81 ls                           the disk in drive 0, on the PC's emulator
control.py peek d020 2                         the border and background colours
control.py poke d020 0                         a black border
```
