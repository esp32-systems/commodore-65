# shared/parts/cia and via : the timers and ports

`cia` is the 6526, two in the computer. `via` is the 6522, two in the 1541. Timers aren't counted : they have the time they next go past 0.

The CIA's odd ways, all as VICE has them :

- A timer starts 2 cycles after it is told to, 3 if it is loaded too.
- Its latch is what is read, never 0.
- **An interrupt stays until `$DC0D` is read.** Turning it off in the mask doesn't take it back. Bubble Mania needs that.
