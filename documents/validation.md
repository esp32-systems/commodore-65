# Validation

What has been tried, and what was seen. All on 25th December 2026, with C64 mode as it is since then.

- **Running** : ticked when Claude has seen it work.
- The games were played for a few seconds each, with joystick moves that weren't aimed at anything. None was finished, and nobody has listened.
- **User tested** : ticked by the owner, after trying it by hand.

| Program | Mode | PC | Board | User tested | What was seen |
| :--- | :--- | :---: | :---: | :---: | :--- |
| BASIC 10 | C65 | ✓ | ✓ |  | Starts, and `PRINT 6*7` is 42 |
| BASIC V2 | C64 | ✓ | ✓ |  | The same. `SYS 64738` restarts it (PC) |
| `GO64` | C65 to C64 | ✓ |  |  | C64 mode's start up screen |
| C64 mode as a real C65's (`-4510`) | C64 | ✓ |  |  | Starts, and lists a D64 |
| Drives by the KERNAL | Both | ✓ |  |  | `DIRECTORY` and `LOAD"$",8` of a D64 |
| The demo disk's menu | C65 | ✓ |  |  | `RUN "START"` lists the demos |
| Nine demos : keyboard, modes, sprites, multiplex, music, blitter, hammer, mouse, sound | C65 | ✓ |  |  | Their first screens. Keys, joysticks and the mouse weren't tried in them, and nobody has listened |
| hammer, multiplex, blitter | C65 |  | ✓ |  | They run. Speeds are in `limits.md`. Only hammer's picture was looked at |
| Mayhem in Monsterland (`mayhemim.d64`) | C64, 1541 | ✓ | ✓ |  | PC : loaded by its own fast loader, to the first level, moving along it, and a life lost. Board : the same loader, to the first level, walking, at 50 frames a second and 72% of core 0 |
| Armalyte (`ARMALYTE.D64`) | C64, 1541 | ✓ |  |  | The menus, the title and the first level, with waves of enemies. After End (RUN/STOP) for its documents, fire chooses the game |
| Bubble Bobble (`bubblebo.d64`) | C64, 1541 | ✓ |  |  | The first round, bubbles and enemies moving, a life lost, 1,020 points. SPACE, End, SPACE, then 1 at the title |
| Bubble Mania (`bubble.d64`) | C64, 1541 | ✓ |  |  | The player, the water rising and the score |
| Last Ninja 2 (`lninja2a.d64`) | C64, 1541 | ✓ |  |  | Central Park, on the bandstand, walking, 1,500 points. The second disk wasn't used |
| Rainbow Islands (`rainbowi.d64`) | C64, 1541 | ✓ |  |  | The first round, 400 points |
| Turrican (`turrican0.d64`) | C64, 1541 | ✓ |  |  | The first level, 460 points and a life lost. After fire at the title it asks for the second disk, which was changed as it ran |
| The Windows version | Both | ✓ |  |  | Starts under Wine in C64 mode, and begins to load from the 1541 |

## Relative files

`python3 source/tests/relative.py`, on the PC, 26th December 2026 : all right. BASIC makes files in a directory and in each kind of image, with records of 33 to 254 bytes and up to 3000 of them, writes in any order, changes part of a record, reads them back, and copies them. Then a checker that uses nothing of the emulator's reads the image as the disk's format says : the chain, the side sectors, the 1581's super side sector, the block map, and every record. It wasn't compared with a real drive, or VICE.

## The UART

`python3 source/tests/uart.py`, on the PC, 26th December 2026 : right. BASIC sends a line and sends back what arrives, one higher, and so does a program through the registers at 19200 baud. On the board it hasn't been tried since version 1.0.
