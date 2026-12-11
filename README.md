# c65-emulator

C65 Emulation on the ESP32-P4-PC board

## Acknowledgements

This emulator owes most of its knowledge of the C65 to **xemu**, by LGB (Gábor Lénárt) : https://github.com/lgblgblgb/xemu, GPL v2 or later. xemu is the reference it is checked against, and several parts are adapted from its code, which is why this project is GPL :

| Part | Adapted from xemu's |
| --- | --- |
| 4510 CPU (`library/cpu4510`) | `xemu/cpu65.c`, its cycle tables and its disassembler tables; tested against it |
| CIA (`library/cia`) | `xemu/cia6526.c` |
| DMA controller (`library/dma`) | `targets/c65/dma65.c` |
| VIC-III (`library/vic3`) | `targets/c65/vic3.c` |
| The C65 machine (`library/c65` : memory map, I/O, keyboard) | `targets/c65/commodore_65.c`, `xemu/c64_kbd_mapping.c` |

Each file adapted from xemu says so at its top. Thanks to LGB for xemu, and for making it open.

Other parts used :

- The LT8912B HDMI bridge driver, from Espressif's component registry (Apache 2.0).
- The debugger font (MIT).

See `LICENSE`.
