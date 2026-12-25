# components/drives and drive1541 : the disks

## In C65 mode, and for anything that isn't a D64 or G64

`drives` does what the KERNAL's eight serial routines would, in both KERNALs. For the 4510 each is changed to `STA $D6Fn : RTS`, and the write stops it. For C64 mode's 6510 each begins with an instruction that jams it. The machine then calls `DRVTrap`. The addresses are in `c65_patches.c`. Units 8 to 11 can be a D64, D71, D81 or a directory. `limits.md` has what isn't there.

The C65's KERNAL is told that the unit isn't its own drive (bit 7 of `$A2`, or of `$C0` in C64 mode), or it would use its DOS.

## In C64 mode, drive 8

`drive1541` is a whole 1541 : 6502, two 6522s, 2K, its ROM, and a disk of real GCR. It is made when C64 mode starts and gone when it ends. While it is there, the C64 KERNAL's own serial routines, which are still in the C65's ROM, are put back.

It runs on core 1, and may be up to 400 cycles ahead. When either side looks at the serial bus it waits until the other has got to the same time, and what each puts on it goes across with its time. So they see each other to the cycle. It sleeps when nothing has used it for 2 seconds.

`disk1541.c` changes a D64 to GCR and back. Where each byte and sync comes is found once a track, as doing it a bit at a time took too long. A written disk is saved a second later.
