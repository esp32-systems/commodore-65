# Sources

| Source | What was taken from it |
| --- | --- |
| Fred Bowen's C65 System Specification (https://www.zimmers.net/anonftp/pub/cbm/manuals/c65/c65manualupdated.txt) | Registers, the DMA controller's modulo, the expansion RAM |
| Olimex's demo code | The board's pins. `hardware.md` |

## Code from elsewhere

| | |
| --- | --- |
| `components/c65` (`c65_machine.c`, `c65_io.c`, `c65_fdc.c`, `c65_keyboard.c`), `vic3`, `cpu4510`, `dma` | Adapted from xemu's C65, by LGB (Gábor Lénárt), https://github.com/lgblgblgb/xemu. **GPL v2 or later** |
| `shared/parts/6502` | Partly from xemu |
| `shared/parts/vic-iie` | What it does started from xemu's |
| `source/shared/systems/display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 |
| `source/shared/systems/common/src/font.c` | The debugger's and menu's font, from the Neo6502 firmware, MIT |
| `source/shared/systems/storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

## From the owner's other projects

| | |
| --- | --- |
| `commodore-128`, at `456930b` | The shared parts, the runtime and build system, `cpu6502`, `via`, `vic2e`, `drive1541`, `cia`, `sid`, `roms` : as they are. `drives` : without the 1571's burst commands. `c65_c64memory.c`, `c65_c64.c`, `c65_c64video.c`, `c65_run.c`, the debugger, `control` and `source/c65` : changed for this machine |

Which component was the better was looked at for each, as the reference says. The 4510, VIC-III, DMA controller and UART are only here.

## The licence

**GPL version 3** (`LICENSE`), with the parts by others in `NOTICE`, as the C128's. It was version 2 or later : version 3 is one of those, and Apache 2.0 doesn't go with version 2.

## What isn't here

Taken out of the repository and its history on 25th December 2026, before it was made public. The older repository on Codeberg still has them.

- **The C65's ROM** : `../roms.md`.
- **The C65 System Specification**. It is Commodore's, and says that it can't be reproduced without permission. It is at https://www.zimmers.net/anonftp/pub/cbm/manuals/c65/c65manualupdated.txt
- **The board's manual**, Olimex's, at https://github.com/OLIMEX/ESP32-P4-PC/blob/main/DOCUMENTS/ESP32-P4-PC-user-manual.pdf
