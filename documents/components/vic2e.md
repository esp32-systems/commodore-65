# shared/parts/vic-iie : C64 mode's VIC

The C128's, unchanged. C64 mode uses it as a C64's : `c65_c64.c` hides the registers from `$D02F` up, which only a C128 has.

- `vic.c` has the registers, and works on core 0. At cycle 17 it gets what a line shows, and at the end its sprites. That goes in a `VICLINE`, with registers changed in the line, each with where.
- `vic_draw.c` turns a `VICLINE` into 384 pixels, on core 1 (`c65_c64video.c`). A line the same as last frame's isn't drawn again.

Collisions need the line drawn, so are only looked for in the frames after a program reads `$D01E` or `$D01F`, and on core 0.

A bad line can begin late, when `$D011` is written in the middle of one. That is what FLI and VSP use.
