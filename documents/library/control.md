# Control

`source/library/control`

Control of the C65 from the PC, over the serial link : on the board the USB-C port the log uses, in the runtime a TCP port (`-control`, 127.0.0.1:6565). The program on the PC is `source/environment/scripts/control.py`; `documents/gettingstarted.md` has how to use it.

## Required Modules

common, storage, c65, cpu4510.

## Usage

```c
while (running) {
    CTLUpdate();                            // do any commands that have come in (up to 20ms)
    if (!CTLIsPaused()) C65RunFrame();      // PAUSE stops the C65
}
```

## The protocol

A command is a line of text : a word, then its arguments separated by spaces. Numbers are hex; names and data are hex too, two digits a byte, so nothing needs quoting. The reply is one line : `OK`, perhaps followed by a space and the answer, or `ERR` and a message.

Nothing is done until `HELLO`, which turns the log off (`COMSetLogging()`) so that it doesn't get mixed into the replies. `BYE`, or 10 seconds with no command, turns it on again.

| Command | Reply, or does |
| --- | --- |
| `HELLO` | `OK C65CONTROL 1` |
| `BYE` | The log on again |
| `STATUS` | `OK <paused> <typing>` (0 or 1) |
| `DIR <dir>` | `OK` and the entries, comma separated : `D` or `F`, `:`, the size, `:`, the name |
| `READ <file> <offset> <n>` | `OK <data>` : up to n (at most 4096) bytes |
| `WRITE <file> <offset> <data>` | Writes into a file that exists (extending it at its end) |
| `CREATE <file>` | A new empty file, replacing any |
| `DELETE <file>` | A file, or an empty directory |
| `RENAME <old> <new>`, `MKDIR <dir>` | |
| `MOUNT <drive> <file>`, `UNMOUNT <drive>` | A D81 in drive 0 or 1, or out |
| `DISK <drive>` | `OK <file>`, or `OK` if the drive is empty |
| `TYPE <text>` | Types it (up to 255 characters : `STATUS` says when it has finished) |
| `SCREEN` | `OK <columns> <rows> <screen codes>`, or ERR if not a text mode |
| `REGS` | `OK <a> <x> <y> <z> <b> <sp> <pc> <p>` |
| `SETREG <reg> <value>` | A X Y Z B SP PC P |
| `PEEK <address> <n>`, `POKE <address> <data>` | Memory as the CPU sees it now, I/O included (up to 4096 bytes) |
| `MEMREAD <address> <n>`, `MEMWRITE <address> <data>` | 20 bit physical addresses (only RAM can be written) |
| `RESET`, `PAUSE`, `RESUME` | |

A D81's files are worked on by `control.py` itself, which reads and writes the image's sectors with `READ` and `WRITE` (keeping those it has read, and writing back those it changes). Afterwards it takes the disk out of its drive and puts it back, so C65 DOS sees a new disk.

## Files

| File | |
| --- | --- |
| `include/control_module.h` | The interface |
| `src/control.c` | The commands |
| `../../environment/scripts/control.py` | The PC's end |
| `../../runtime/source/serial.c` | The runtime's TCP link |

## Revision

Written by Paul Robson, 11 December 2026.
