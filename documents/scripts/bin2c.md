# bin2c.py : binary files as C

`source/scripts/bin2c.py` turns a binary file into a C source file : a `const uint8_t` array, and its size.

```
bin2c.py <binary> <C file> <array name>
bin2c.py ../../documents/reference/c65-system.rom build/c65_rom.c c65Rom
```

makes

```c
const uint32_t c65Rom_size = 131072;
const uint8_t c65Rom[131072] = { 0x1d,0x80, ... };
```

The C65 application's Makefile (`source/c65/Makefile`) builds the ROM into the program this way : `documents/reference/c65-system.rom` becomes `c65_rom.c`, rebuilt when the ROM changes. As it is const, on the board it stays in flash.
