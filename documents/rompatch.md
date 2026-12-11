# ROM patches

*11th December 2026*

The C65's ROM was never finished : Commodore stopped work on the machine with bugs still in it. The emulator fixes some of them, changing its copy of the ROM in memory when it starts (`source/library/c65/src/c65_patches.c`). The ROM file itself is not changed.

| Bug | Part | Fixed |
| --- | --- | --- |
| IF ... THEN ... : ELSE BEGIN ... BEND skips the rest of the line after BEND | BASIC 10 | yes |
| `RUN "NAME"` in a program gives ?BREAK ERROR | BASIC 10 | yes |
| APPEND loses all but the start of a file | DOS | yes |
| CONCAT gives ?DOS: MISSING FILENAME | DOS | no |

The fixes are only made to the 911210 ROM, the one built in. Each patch lists the bytes it changes as they are in that ROM, and they are made only if every one is as expected. So another ROM (one given with `-rom`, or `c65.rom` on the SD card), or one already fixed, is left as it is : it is all of the patches, or none. To turn them off, and run the ROM as Commodore left it, build with `C65_ROM_PATCHES` set to 0 (in `c65_module.h`).

The ROM CHECKSUM shown when the C65 starts is different with the patches, as the ROM is.

The fixes are our own, written from the 911210 ROM's code (a disassembly of it, and a trace of what the DOS does). Where someone else found the bug, that is credited below. No code was taken from anywhere else.

## The bugs fixed

### IF ... THEN ... : ELSE BEGIN ... BEND

```
100 A=1:IF A=1 THEN PRINT "A=1": ELSE BEGIN
110 PRINT "A<>1":BEND:PRINT "SEE"
```

prints `A=1` but not `SEE`. When the IF is false it works : the ELSE block runs, then `SEE` is printed. The statements after BEND aren't part of the ELSE, and should always be done.

The bug came from BASIC 7, on the C128. It was described by Bit Shifter, of the MEGA65 team, in [Improving the C65 ROMs](https://c65gs.blogspot.com/2021/02/guest-post-from-bit-shifter-improving.html) (on Paul Gardner-Stephen's blog), who fixed it in the MEGA65's ROM.

### RUN "NAME" in a program

```
10 RUN "HELLO"
```

gives ?BREAK ERROR IN 10, though HELLO has been loaded. Typed, `RUN "HELLO"` works. With the fix it loads HELLO and runs it, as a program, and errors (?FILE NOT FOUND) are reported as before.

Found here; none of the sources below mention it. `DLOAD "NAME"` in a program loads and runs it, on a real C65 too, and is what the demo menu uses.

### APPEND

```
10 DOPEN#2,"F",W:FOR I=1 TO 120:PRINT#2,"LINE";I:NEXT:DCLOSE
20 APPEND#2,"F":PRINT#2,"EXTRA":DCLOSE
```

Before line 20, F is 1092 bytes in 5 blocks. After it should be 1098 bytes, still 5 blocks : it is 32 bytes in 3 (the first two sectors, the second ending with EXTRA), the rest lost. The sectors lost aren't freed (BLOCKS FREE doesn't change) until a COLLECT. A file of only one sector is appended to correctly.

Described by Dennis Jarvis, who wrote the DOS, in a note with the ROM's source (3rd December 1991, in the [C65 ROM archive](https://bio.nic.funet.fi/pub/cbm/firmware/computers/c65/index.html)'s 911210.zip) : the routine he calls MARKTS doesn't read the file's last sector into the buffer, nor set the header (HDRS) to it. The fix he outlines, never finished, is to read the sector in (READSEC) without the "track and sector only" flag. The fix here does that, in its own way, and also the block count, which his note doesn't mention.

Tested : appending a line, then 60 lines (two new sectors), to a file of 5 sectors ; and to a file whose last sector is exactly full. Bytes read back, blocks in the directory and BLOCKS FREE are all right, and COLLECT (which rebuilds the block allocation) changes nothing.

## Bugs looked at, and not fixed

### Fixed by the MEGA65 team, and not in 911210

The MEGA65's ROM ([changelog](https://github.com/MEGA65/mega65-rom-public/blob/main/CHANGELOG.md)) started as a C65 ROM, and has had many fixes. These were tried on 911210, and give the right answer : they were bugs that came later, in the MEGA65's own changes.

| Fix (MEGA65 ROM) | 911210 |
| --- | --- |
| `?.75+.05+.05+.05+.05+.05` printing 0 (920412) | prints 1 |
| `FN` with an array element as its argument (920405) | works |
| `MID$` assigning to the last character (920386) | works |
| `FOR` starting from an array element (920384) | works |
| `CONT` after `STOP` in a subroutine (920406) | works |
| `VAL` of signed numbers | works |
| `INT` of negative numbers (920410 : broken from their 920177) | works |

Many others there are for the MEGA65's own hardware (the 45GS02, its keyboard and paddles, its extra memory), so don't apply here.

### Possibly in 911210, not looked at

- **Strings.** A pointer to the last temporary string is only half set up, so string memory can be reclaimed wrongly if garbage collection happens in the middle of an expression. It goes back to Commodore BASIC 2.0, and only shows with heavy use of strings. Found by Bit Shifter : [Fixing the Oldest and Nastiest Bug in Commodore BASIC](https://c65gs.blogspot.com/2021/03/guest-post-from-bitshifter-fixing.html).
- **The DOS.** Fixes in the MEGA65 changelog to U1/U2, disk full, LOCK/UNLOCK and DS/DS$.

### Looked at, and left

- **Nested BEGIN ... BEND**, said to crash the machine in the same [post](https://c65gs.blogspot.com/2021/02/guest-post-from-bit-shifter-improving.html). Not seen : blocks nested two deep, run and skipped, inside FOR loops, worked. What was seen : with the IF false, `IF 0 THEN BEGIN ... BEND : PRINT "B"` skips the BEGIN block *and* the statements after BEND. That may be meant (the rest of an IF's line belongs to THEN, up to an ELSE, which is looked for after BEND), so it is left alone.
- **CONCAT** gives ?DOS: MISSING FILENAME, as does the DOS's own command for it (`C0:A=0:A,0:B`). Not looked into.

## Sources

- Bit Shifter, [Improving the C65 ROMs](https://c65gs.blogspot.com/2021/02/guest-post-from-bit-shifter-improving.html) and [Fixing the Oldest and Nastiest Bug in Commodore BASIC](https://c65gs.blogspot.com/2021/03/guest-post-from-bitshifter-fixing.html), guest posts on Paul Gardner-Stephen's blog.
- The MEGA65 team's [ROM changelog](https://github.com/MEGA65/mega65-rom-public/blob/main/CHANGELOG.md) and [ROM history](https://www.m-e-g-a.org/mega65-rom-history/).
- The [C65 ROM archive](https://bio.nic.funet.fi/pub/cbm/firmware/computers/c65/index.html) : its 911210 (reconstructed by Günther Reiter) is byte for byte the ROM built in here, and comes with Commodore's notes, among them Dennis Jarvis's on the DOS.

## How the fixes are done

### Where the code is

Addresses are as the CPU sees them when the code runs :

| CPU | ROM offset | What |
| --- | --- | --- |
| $2000-$7FFF | $12000-$17FFF | BASIC 10 (while BASIC runs) |
| $8000-$BFFF | $00000-$03FFF | The DOS (while the DOS runs) |
| $C000-$CFFF | $0C000-$0CFFF | Routines the DOS calls (mapped while it runs) |

A fix longer than the code it replaces needs room. The ROM has no spare bytes inside BASIC or the DOS, but there are some unused ($FF) close by, in reach while the code runs :

- **$7FFA-$7FFF** (ROM $17FFA), six bytes at the very end of BASIC.
- **$C376-$C3FF** (ROM $0C376), 138 bytes before the routine at $C400. The DOS runs with ROM $2C000 at $C000, as it calls routines there ($C0CB, $C1A7 and others). Nothing in the ROM refers to these bytes.

`c65_patches.c` has a table of patches : where (as a ROM offset), the bytes that should be there, and what they become. `C65PatchROM()`, called by `C65Initialise()` after it copies the ROM into memory, checks every patch's bytes first, and then makes them all, or none. Below, each fix's bytes, and the 4510 code they are.

### ELSE BEGIN

When ELSE is reached, the IF was true and its THEN part has been done, so ELSE's handler ($3682) skips what ELSE would do. If that is BEGIN, it calls $3618, which skips to the matching BEND (handling BEGIN ... BEND inside it, and quotes), stopping on BEND. But it then goes on, at $3595, to skip the rest of that line too, as it would for an ELSE without BEGIN.

The fix : after $3618, step past BEND and return to the statement loop, as BEND itself does. The handler has no room for that, so its call to $3618 jumps out to the spare bytes at $7FFA :

| Address | ROM | Was | Now |
| --- | --- | --- | --- |
| $368E | $1368E | `20 18 36` | `4C FA 7F` |
| $7FFA | $17FFA | `FF FF FF FF FF FF` | `20 18 36 4C CC 22` |

```
$368E   JMP $7FFA           ; was JSR $3618

$7FFA   JSR $3618           ; skip to BEND (as before)
        JMP $22CC           ; CHRGET : step past BEND, and return to the statement loop
```

### RUN "NAME"

RUN with a file name ($3DE7) sets bit 6 of $7E (BASIC's run mode), calls DLOAD's code to load the program ($3DF0 : `JSR $7163`), and if the carry is set when that returns, goes to $6830 ($3DF3 : `LBCS $6830`). $6830 is the handler for Kernal errors : A is the error, and 0 is reported as BREAK.

After it loads, DLOAD's code checks whether a program is running (bit 7 of $7E). If none is, as when RUN is typed, it returns, with the carry clear, and RUN goes on to $3DF6, which sets up and runs the program. In a program, it ends at $3545, which resets the stack, keeping only the return address on top, and returns there : for DLOAD, that is the statement loop, which carries on with the new program. For RUN, it is the `LBCS`, with the carry set (by $355E's arithmetic) and A 0 : ?BREAK.

Errors never return to RUN : a failed load jumps to $6830 itself ($68B9), and the rest to $2E95. So the `LBCS` is taken only when the load worked, and the fix takes it out : RUN always goes on to $3DF6. The stack has already been reset, so a program can RUN another from inside GOSUBs and loops (tested : two programs running each other, from inside a GOSUB and a FOR, over and over, with free memory not changing).

| Address | ROM | Was | Now |
| --- | --- | --- | --- |
| $3DF3 | $13DF3 | `B3 3B 2A` | `18 18 18` |

```
$3DF3   CLC                 ; was LBCS $6830
        CLC
        CLC
```

### APPEND

APPEND (mode 2 of OPEN, at $B413) marks the file open in its directory entry, opens it as for reading (which reads its first sector into the channel's buffer), and then at $B4FB, if the file has more than one sector :

```
$B4FB   LDA $02             ; the first sector's link : 0 if there is only one
        BEQ $B509
        SMB5 $10            ; allow sectors already allocated
        JSR $8BC9           ; follow the chain of sectors to the end
        RMB5 $10
        JSR $941D           ; the link and byte count, from the channel's buffer
$B509   ...                 ; set the buffer's pointer after the last byte, and write from there
```

$8BC9 is the DOS's routine for following a file's sectors, used by COLLECT and SCRATCH as well. Here it reads only the first two bytes, the link, of each sector (bit 6 of $10), into a buffer of its own, and marks each sector allocated. At the end, $02 is 0 and $03 the last sector's byte count, and the header of the buffer it used ($1FAF/$1FB0, two bytes for each buffer, by the buffer's number in $0116) is the last sector's track and sector.

But $941D reads the link and count from the channel's buffer, which still has the first sector, and the channel's buffer's header is still the first sector's. So the byte count is taken from the first sector's link (the second sector's number), the new data is written there, into what the channel thinks is the last sector, and the chain is cut short : the sectors after are lost. The channel's block count ($69/$75, by channel, in $04), which CLOSE writes to the directory, is 1, as for a new file.

The fix : $B4FF jumps to $C376, which follows the chain as before, but also counts the sectors, with bit 7 of $10, as COLLECT does ($8BF8 : into $01C4/$01C5). Then it makes the channel's buffer's header the last sector, and reads all of it in, with $9921, the DOS's sector read : bit 6 has been cleared by then. Then the channel's block count is the sectors counted, and it goes on as before. (Not one less, though the last sector is written again : tried, the directory then showed one block too few.)

| Address | ROM | Was | Now |
| --- | --- | --- | --- |
| $B4FF | $034FF | `D7 10 20` | `4C 76 C3` |
| $C376 | $0C376 | 64 bytes of `FF` | the code below |

```
$B4FF   JMP $C376           ; was SMB5 $10 : JSR ..

$C376   SMB5 $10            ; as before : allow sectors already allocated
        SMB7 $10            ; and count them
        LDA #$00
        STA $01C4
        STA $01C5
        JSR $8BC9           ; follow the chain to the last sector
        RMB5 $10
        RMB7 $10
        LDA $0116           ; the buffer it used
        ASL A
        TAX
        LDA $1FAF,X         ; its header : the last sector's track
        STA $02
        LDA $1FB0,X         ; and sector
        STA $03
        JSR $89D3           ; the channel's buffer
        STA $0116
        JSR $9E0C           ; its header := the last sector
        JSR $9921           ; read the sector into it
        LDX $04             ; the channel
        LDA $01C4           ; its block count := the sectors
        STA $69,X
        LDA $01C5
        STA $75,X
        JSR $941D           ; as before : the link and byte count, now from the last sector
        JMP $B509           ; and on, as before
```

```
D7 10 F7 10 A9 00 8D C4 01 8D C5 01 20 C9 8B 57
10 77 10 AD 16 01 0A AA BD AF 1F 85 02 BD B0 1F
85 03 20 D3 89 8D 16 01 20 0C 9E 20 21 99 A6 04
AD C4 01 95 69 AD C5 01 95 75 20 1D 94 4C 09 B5
```

CONCAT also calls $B4FB (from $A6D3), so would be fixed by this too, but it doesn't get that far.
