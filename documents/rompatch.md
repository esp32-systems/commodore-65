# ROM patches

*11th December 2026*

The C65's ROM was never finished : Commodore stopped work on the machine with bugs still in it. The emulator fixes some of them, changing its copy of the ROM in memory when it starts (`source/components/c65/src/c65_patches.c`). The ROM file itself is not changed.

| Bug | Part | Fixed |
| --- | --- | --- |
| IF ... THEN ... : ELSE BEGIN ... BEND skips the rest of the line after BEND | BASIC 10 | yes |
| `RUN "NAME"` in a program gives ?BREAK ERROR | BASIC 10 | yes |
| APPEND loses all but the start of a file | DOS | yes |
| CONCAT gives ?DOS: MISSING FILENAME, then makes a second file | DOS | yes |
| A temporary string's memory can be handed back while it is in use, corrupting strings after garbage collection | BASIC 10 | yes |

The fixes are only made to the 911210 ROM, the one built in. Each patch lists the bytes it changes as they are in that ROM, and they are made only if every one is as expected. So another ROM (one given with `-rom`, or `c65.rom` on the SD card), or one already fixed, is left as it is : it is all of the patches, or none. To turn them off, and run the ROM as Commodore left it, build with `C65_ROM_PATCHES` set to 0 (in `c65_module.h`).

The start up screen shows `V0.9C.261211`, not `V0.9B.911210`, so a ROM with the fixes can be told from Commodore's (the date is that of the fixes). The ROM CHECKSUM it shows is different too, as the ROM is.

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

A file of one sector was appended to correctly, but its block count in the directory was one too many.

Tested : appending a line, then 60 lines (two new sectors), to a file of 5 sectors ; to a file whose last sector is exactly full ; and to files of one sector. Bytes read back, blocks in the directory and BLOCKS FREE are all right, and COLLECT (which rebuilds the block allocation) changes nothing.

### CONCAT

```
CONCAT "TWO" TO "ONE"
```

should add TWO to the end of ONE. It gives ?DOS: MISSING FILENAME (DOS error 34), as does the DOS's command for copying more than one file into a new one (`C:THREE=ONE,TWO`). COPY, of one file, works. With that fixed, CONCAT made a second file called ONE, with ONE and TWO in it, and left the first.

BASIC sends `C0:ONE=0:ONE,0:TWO` : the copy command, with the new file also the first old one, which the DOS should see and append to. Found here.

Tested : CONCAT of one sector files, of a file of 5 sectors to one of 1, and of 5 to 9 ; `C:THREE=ONE,TWO` ; COPY ; CONCAT from a file that isn't there (62,FILE NOT FOUND) ; and a comma before the colon, which is still an error. Bytes, blocks and BLOCKS FREE are right, and COLLECT changes nothing.

### Temporary strings

Found by Bit Shifter, and described in [Fixing the Oldest and Nastiest Bug in Commodore BASIC](https://c65gs.blogspot.com/2021/03/guest-post-from-bitshifter-fixing.html) (a guest post on Paul Gardner-Stephen's blog). It goes back to BASIC 2.0, and is in every Commodore BASIC after it, BASIC 10 included.

While an expression is worked out, the strings it makes on the way (`STR$(V1)`, then `MID$` of that, and so on) are temporary : their descriptors (length and address) are on a stack of three, at $1B-$23, with TEMPPT ($18) pointing to the next free one. LASTPT ($19, $1A) points to the last one pushed. When a temporary is finished with, it is checked against LASTPT : if it is the last one, it is popped, and its string handed straight back to free string memory, rather than marked as garbage for the next garbage collection.

The three places that empty the stack (at start up, after an error, and when the stack is reset) set TEMPPT, and LASTPT's high byte at start up, but never its low byte. That keeps the value it had before (from loading the program, say). So a temporary can match it wrongly, and its string be handed back while it is still in use. That usually does no harm, as the statement ends and everything temporary goes with it. But if garbage collection runs before it ends, which with a lot of string work it does, it doesn't move that string, and the descriptor is left pointing at nothing. From then on, each garbage collection makes it worse : strings change or disappear, or the machine stops.

It is rare : Bit Shifter found it with a large program, through UBIK's "11 BASIC" preprocessor. The fix makes LASTPT right wherever the stack is emptied, as a pop leaves it when the stack empties.

Tested : BASIC's start up, error recovery in the middle of a string expression, and 24,000 random nested string expressions (`LEFT$`, `RIGHT$`, `MID$`, `STR$`, `CHR$`, `+`) with string memory nearly full, so garbage collection runs throughout, all right. With the emulator watching : after each of the three places, TEMPPT and LASTPT agree.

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

- **The DOS.** Fixes in the MEGA65 changelog to U1/U2, disk full, LOCK/UNLOCK and DS/DS$.

### Looked at, and left

- **Nested BEGIN ... BEND**, said to crash the machine in the same [post](https://c65gs.blogspot.com/2021/02/guest-post-from-bit-shifter-improving.html). Not seen : blocks nested two deep, run and skipped, inside FOR loops, worked. What was seen : with the IF false, `IF 0 THEN BEGIN ... BEND : PRINT "B"` skips the BEGIN block *and* the statements after BEND. That is intended : the rest of an IF's line belongs to THEN, up to an ELSE, which is looked for after BEND.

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
| $8000-$BFFF | $18000-$1BFFF | BASIC 10's graphics and maths (while BASIC runs) |
| $8000-$BFFF | $00000-$03FFF | The DOS (while the DOS runs) |
| $C000-$CFFF | $0C000-$0CFFF | Routines the DOS calls (mapped while it runs) |

A fix longer than the code it replaces needs room. The ROM has no spare bytes inside BASIC or the DOS, but there are some unused ($FF) close by, in reach while the code runs :

- **$7FFA-$7FFF** (ROM $17FFA), six bytes at the very end of BASIC.
- **$AC26-$AEFF** (ROM $1AC26), 730 bytes after BASIC's graphics code, which BASIC calls directly (`JSR $BE46` at $210D), so it is mapped with BASIC : the fixes use $AC28-$AC30.
- **$C376-$C3FF** (ROM $0C376), 138 bytes before the routine at $C400 : the fixes use $C376-$C3FB. The DOS runs with ROM $2C000 at $C000, as it calls routines there ($C0CB, $C1A7 and others). Nothing in the ROM refers to these bytes.

The drives (units 8-11) are not a fix and are made whatever `C65_ROM_PATCHES` says : `C65PatchDrives()` changes the kernals' serial routines to trap to the emulator (see `documents/components/c65.md`, Drives). With another ROM they aren't made, and there are no drives.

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

A file of only one sector doesn't follow the chain : $B4FB's `LDA $02 : BEQ $B509` skips it, and with it the fix above, and the block count was left at 1 (one too many). So that becomes a jump to $C3EA, which sets the count to 0 for one sector, or goes on to $C376 :

| Address | ROM | Was | Now |
| --- | --- | --- | --- |
| $B4FB | $034FB | `A5 02 F0` | `4C EA C3` |
| $C3EA | $0C3EA | 18 bytes of `FF` | `A5 02 F0 03 4C 76 C3 A6 04 A9 00 95 69 95 75 4C 09 B5` |

```
$B4FB   JMP $C3EA           ; was LDA $02 : BEQ $B509

$C3EA   LDA $02             ; the first sector's link
        BEQ one             ; 0 : there is only one
        JMP $C376           ; else follow the chain, as above
one     LDX $04             ; the channel
        LDA #$00            ; its block count := 0
        STA $69,X
        STA $75,X
        JMP $B509           ; and on, as before
```

CONCAT appends with this too (from $A6D3).

### CONCAT

The copy command (`C`, at $A522) first looks for the colon with $A3DC, which counts the commas before it in X, then for the "=" (twice : a second "=" gives a file type) with $A3E3, which goes on counting commas in the same X. At $A579 it calls $A372, which gives error 34 if X, meant to be the commas before the colon, isn't 0. After the "=", copying more than one file always has a comma. The fix keeps X, as $A3DC left it, on the stack while the "=" is looked for, and puts it back before $A372 :

```
$A545   JMP $C3B6           ; was PHY : JSR $A3E3
$A579   JMP $C3BE           ; was PLY : JSR $A372

$C3B6   PHX                 ; the commas before the colon
        PHY                 ; as before
        JSR $A3E3           ; as before : look for the "="
        JMP $A549           ; and on
$C3BE   PLY                 ; as before
        PLX                 ; the commas before the colon, again
        JSR $A372           ; as before : error if there are any
        JMP $A57D           ; and on
```

Then, at $A66F, the copy appends to the new file if it is the first old one, on the same drive : it sees that by where each file's directory entry was found ($0117 and $0121, by the file's number). But the directory search ($A105) gives each entry to only the first name that matches it, so with `ONE=ONE,TWO` the new file is never found, and the test never passes. It went on to copy, making a new ONE.

The fix compares the names, as they are in the command (in $0200 : the new file's from $0151, up to the "=", the first old one's from $0152, up to the ","). The append ($A691 on) uses the old file's entry, which was found, so the new file not being found doesn't matter.

```
$A681   JMP $C3C6           ; was LDA $0121 : CMP $0122 : BNE .. (and the same for $0117)

$C3C6   LDX $0151           ; the new file's name
        LDY $0152           ; the first old file's
loop    LDA $0200,X
        CMP #'='            ; the end of the new file's name ?
        BEQ end
        CMP $0200,Y
        BNE not
        INX
        INY
        BRA loop
end     LDA $0200,Y         ; does the old file's end there too ?
        CMP #','
        BNE not
        JMP $A691           ; the same file : append the others to it
not     JMP $A6DE           ; not : copy, as before
```

| Address | ROM | Was | Now |
| --- | --- | --- | --- |
| $A545 | $02545 | `5A 20 E3` | `4C B6 C3` |
| $A579 | $02579 | `7A 20 72` | `4C BE C3` |
| $A681 | $02681 | `AD 21 01` | `4C C6 C3` |
| $C3B6 | $0C3B6 | 51 bytes of `FF` | the code above |

```
DA 5A 20 E3 A3 4C 49 A5 7A FA 20 72 A3 4C 7D A5
AE 51 01 AC 52 01 BD 00 02 C9 3D F0 09 D9 00 02
D0 0E E8 C8 80 F0 B9 00 02 C9 2C D0 03 4C 91 A6
4C DE A6
```

### Temporary strings

Each of the three `LDX #$1B : STX $18` (TEMPPT to the bottom of the stack) becomes a call to code that sets LASTPT too. LASTPT's low byte becomes $18, which is where a pop leaves it when the stack empties, and which no temporary can be at. The code then does what it replaced, so X and the flags come back as they were, and the NOP fills the fourth byte.

| Address | ROM | Was | Now |
| --- | --- | --- | --- |
| $20B4 | $120B4 | `A2 1B 86 18` | `20 28 AC EA` (start up) |
| $2ED1 | $12ED1 | `A2 1B 86 18` | `20 28 AC EA` (after an error) |
| $354F | $1354F | `A2 1B 86 18` | `20 28 AC EA` (the stack reset) |
| $AC28 | $1AC28 | 9 bytes of `FF` | `A2 18 86 19 A2 1B 86 18 60` |

```
; at each of the three
        JSR  $AC28          ; was LDX #$1B : STX $18
        NOP

$AC28   LDX  #$18           ; LASTPT : as a pop leaves it
        STX  $19            ; ($1A, the high byte, is always 0)
        LDX  #$1B           ; TEMPPT : the stack is empty
        STX  $18
        RTS
```

### The version

The start up screen's `BASIC 10.0   V0.9B.911210` is text in BASIC's ROM : the twelve characters at ROM $12282 become `V0.9C.261211`. (The DOS's version, `V911203` at ROM $16, from which the DMA controller's revision is chosen, isn't changed.)
