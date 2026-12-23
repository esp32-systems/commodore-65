; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      hammer.asm
;       Purpose :   Everything at once : as much work for the machine as it can be given.
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       The other demos show one part each. This one uses them all, and never waits :
;
;       The VIC-III     1280 x 400 (H1280, V400 and INT), 4 bitplanes, the most it has to draw :
;                       its pictures change all the time, and so does its palette, so no line
;                       is ever as it was. On top are 32 sprites, the biggest there are
;                       (expanded both ways, 48 x 42), from the 8 it has, by raster interrupts
;                       (see multiplex.asm). The last three rows are 80 column text.
;       DMA             Copies the pictures from the expansion RAM, 16000 bytes each, as fast
;                       as they will go.
;       The CPU         Whenever the DMA lets it : a loop with something of everything (16 bit
;                       work, decimal, multiplying by shifts, the stack, MAP).
;       The SIDs        Both, all six voices, every waveform, and both filters.
;       The CIAs        All four timers, underflowing as often as they can.
;
;       The bottom of the screen says how it is doing :
;
;           Frames      drawn in the last second, by the CIA's clock. The C65 draws 50. The
;                       emulator sets that clock from the real one, so less than 50 is the
;                       emulator not keeping up (flat out, it is how fast it can go).
;           DMA         thousands of bytes copied in the last second.
;           CPU         times round the CPU's loop in the last second.
;
;       Keys 1, 2 and 3 turn the sprites, the DMA and the SIDs off and on, to see what each
;       costs. (They are looked at once a frame : if there are few frames, hold the key a moment.)
;
;       It needs the expansion RAM (768K of it) : the pictures are drawn once, to start with,
;       and kept there. It takes a few seconds. Reset to leave.
;
;       How the pictures are made
;
;       Each is a chessboard, bent : a pixel is set if its column is in an odd stripe or its
;       row is, but not both (exclusive or). The stripes' edges wander, as a sine wave, and
;       there are 24 pictures, a step of the wave each, so that they join up in a loop. Being
;       an exclusive or, a byte of the picture is (the column's byte) EOR (the row's byte), so
;       all it needs is 80 bytes for the columns, and 400 bits for the rows, each picture.
;
;       In V400, the even lines and the odd are different bitplanes : so a picture is two
;       "fields", 16000 bytes each. In memory (as a C64's bitmap) a field is 25 rows of 80
;       cells, each 8 bytes, one below the other.
;
;       Bitplane 0 shows one picture, and bitplane 1 another, going the other way at another
;       speed. Bitplanes 2 and 3 are the same memory, with the even and odd lines swapped : so
;       they differ only at edges, which get colours of their own.
;
;       Memory
;
;           $00800      the text, 80 columns                $04000  plane 0, even lines
;           $007F8      the sprite pointers (in bitplane    $08000  plane 0, odd lines
;                       modes ; the emulators' guess)       $14000  plane 1, even lines
;           $02001      this program, up to $3FFF           $18000  plane 1, odd lines
;           $400000     the expansion RAM, as the DMA controller sees it : 48 fields of 16K
;
; *******************************************************************************************

        .include "c65.asm"
        .enc    "screen"

TEXT        = $0800                                 ; The 80 column text,
TEXTROW     = TEXT + 22 * 80                        ; its last three rows, the ones shown.
POINTERS    = $07F8                                 ; Sprite pointers (bitplane modes)

PICTURES    = 24                                    ; How many, each 2 fields.
CHUNK       = 125                                   ; Bytes in a DMA job : 250 cycles, about a
CHUNKS      = 16000 / CHUNK                         ; line. (The CPU can't answer an interrupt
                                                    ; until a job is done : see Interrupt.)
MODE_PLANES = $DD                                   ; $D031 : H640, 3.5MHz, bitplanes, V400,
MODE_TEXT   = $C0                                   ; H1280, INT. And 80 column text.

BANDS       = 4                                     ; Sprites : 4 lots of 8,
BANDTOP     = 50                                    ; 44 lines apart (they are 42 high).
BANDGAP     = 44

;
;       Zero page. Those with irq in their names are the interrupt's.
;
from        = $10                                   ; Drawing : the columns' bytes (2 bytes)
rows        = $12                                   ; the rows' bits (2 bytes)
to          = $14                                   ; and the picture (2 bytes)
picture     = $16
field       = $17
cellRow     = $18
rowBytes    = $19                                   ; The 8 lines of a row of cells : 0 or $FF
fieldTo     = $21                                   ; The field being copied to, 0-3
chunksLeft  = $22
eighth      = $23                                   ; Counts 8 chunks : 1000 bytes
pictureA    = $24                                   ; The pictures bitplanes 0 and 1 show
pictureB    = $25
work        = $26                                   ; The CPU's loop : 8 bytes
decimal     = $2E

irqStep     = $40                                   ; Which of the interrupts is next
irqFrame    = $41                                   ; Counts frames
irqFrames   = $50                                   ; Frames this second (decimal, 3 bytes)
irqDMA      = $53                                   ; 1000s of bytes (decimal, 3 bytes)
irqCPU      = $56                                   ; Times round the loop (decimal, 3 bytes)
irqDrawn    = $59                                   ; Frames the emulator drew, and those it
irqSkipped  = $5C                                   ; didn't (decimal, 3 bytes each)
irqLast     = $5F                                   ; Its count of those drawn, last time
irqSecond   = $48                                   ; The clock's second, last time
irqTemp     = $49
irqBeat     = $4A                                   ; The tune : counts frames in a step,
irqNote     = $4B                                   ; and steps.
irqKick     = $4C                                   ; The drum's pitch, falling
irqKeys     = $4D                                   ; Keys 1-3 last time, in bits 0-2,
parts       = $4E                                   ; and what is on : these.

DRAWN       = $D6FE                                 ; The emulator's count of frames drawn

SPRITES_ON  = 1
DMA_ON      = 2
SIDS_ON     = 4

; *******************************************************************************************
;
;                                       The main program
;
; *******************************************************************************************

Main:
        #print  0,0,YELLOW,LoadingText
        jsr     DrawPictures
        jsr     Prepare
        cli                                         ; The interrupts do the rest of the work,
        ;
        ;       and this never stops : bitplane 0's even and odd lines, then bitplane 1's,
        ;       a chunk at a time, with a turn of the CPU's loop after each.
        ;
Hammer:
        ldx     #0
_Field: stx     fieldTo
        jsr     StartField
        lda     #CHUNKS
        sta     chunksLeft
_Chunk:
        lda     parts                               ; (Not if the DMA is off : only the CPU's
        and     #DMA_ON                             ; loop.)
        beq     _NoDMA
        lda     #<CopyJob                           ; Copy a chunk. The CPU stops here until
        ldx     #>CopyJob                           ; it is done.
        jsr     RunDMA
        clc                                         ; The next is CHUNK further on, in both.
        lda     CopyFrom
        adc     #CHUNK
        sta     CopyFrom
        bcc     +
        inc     CopyFrom+1
        clc
+       lda     CopyTo
        adc     #CHUNK
        sta     CopyTo
        bcc     +
        inc     CopyTo+1
+       dec     eighth                              ; Every 8 is another 1000 bytes.
        bne     +
        lda     #8
        sta     eighth
        ldx     #irqDMA
        jsr     Count
+
_NoDMA: jsr     Burn
        dec     chunksLeft
        bne     _Chunk
        ldx     fieldTo
        inx
        cpx     #4
        bne     _Field
        ;
        ;       All four done : the next pictures, forwards for one, backwards for the other.
        ;
        ldx     pictureA
        inx
        cpx     #PICTURES
        bcc     +
        ldx     #0
+       stx     pictureA
        lda     pictureB
        sec
        sbc     #2
        bcs     +
        adc     #PICTURES
+       sta     pictureB
        jmp     Hammer

;
;       Set up the copy of field X (0,1 bitplane 0, even and odd lines ; 2,3 bitplane 1).
;       Field f of picture p is at $400000 + (p * 2 + f) * $4000.
;
StartField:
        lda     pictureA
        cpx     #2
        bcc     +
        lda     pictureB
+       asl     a                                   ; p * 2
        sta     temp
        txa
        and     #1
        ora     temp                                ; + f
        jsr     FieldAddress
        sta     CopyFrom+1
        sty     CopyFrom+2
        lda     PlaneHigh,x
        sta     CopyTo+1
        lda     PlaneBank,x
        sta     CopyTo+2
        lda     #0
        sta     CopyFrom
        sta     CopyTo
        rts

PlaneHigh:  .byte   $40,$80,$40,$80
PlaneBank:  .byte   0,0,1,1

;
;       The expansion RAM address of field number A (0-47) : A the middle byte, Y the top.
;
FieldAddress:
        pha
        lsr     a                                   ; / 4 : the 64K bank,
        lsr     a
        ora     #$40
        tay
        pla
        and     #3                                  ; and the rest * $4000.
        lsr     a
        ror     a
        ror     a
        rts

CopyJob:
        .byte   $00                                 ; Copy (see c65.asm)
        .word   CHUNK
CopyFrom:
        .byte   0,0,0
CopyTo: .byte   0,0,0
        .byte   0
        .word   0

;
;       Add 1 to the decimal counter (3 bytes) at zero page X. The interrupt reads and clears
;       them, so not while it might.
;
Count:
        sei
        sed
        clc
        lda     0,x
        adc     #1
        sta     0,x
        lda     1,x
        adc     #0
        sta     1,x
        lda     2,x
        adc     #0
        sta     2,x
        cld
        cli
        rts

; *******************************************************************************************
;
;                       The CPU's loop : something of everything
;
; *******************************************************************************************

Burn:
        ;
        ;       Multiply two bytes, by shifting and adding : 16 bits into work+2.
        ;
        lda     work
        sta     work+4
        lda     #0
        sta     work+2
        .for    _i := 0, _i < 8, _i += 1
        lsr     work+4
        bcc     +
        clc
        adc     work+1
+       ror     a
        ror     work+2
        .endfor
        sta     work+3
        ;
        ;       The 4510's 16 bit instructions, and the 6502's read, change and write ones.
        ;
        inw     work
        asw     BurnWord
        row     BurnWord
        dew     work+4
        inc     BurnWord
        ror     BurnWord+1
        asr     work+5
        lda     work+2
        neg     a
        eor     BurnWord
        sta     BurnWord
        tsb     work+6
        trb     work+7
        ;
        ;       Decimal
        ;
        sed
        clc
        lda     decimal
        adc     #$37
        sta     decimal
        sbc     work+3
        cld
        ;
        ;       The stack, a subroutine and every register, and MAP (mapping nothing : it still
        ;       has to work out the whole of memory again).
        ;
        phw     #$1234
        pla
        plx
        jsr     _Return
        lda     #0
        tax
        tay
        taz
        map
        eom
        ldx     #irqCPU
        jmp     Count
_Return:
        phx
        phy
        phz
        plz
        ply
        plx
        rts

BurnWord:
        .word   $A55A

; *******************************************************************************************
;
;                       Drawing the pictures, into the expansion RAM
;
;       Each field is drawn at $4000, then copied. (The text screen shows meanwhile.)
;
; *******************************************************************************************

DrawPictures:
        lda     #0
        sta     picture
        lda     #<Columns                           ; The first picture's tables. (They move on
        sta     from                                ; as it goes.)
        lda     #>Columns
        sta     from+1
_Picture:
        ldx     picture                             ; A dot for each.
        lda     #'.'
        sta     SCREEN+80,x
        lda     #0
        sta     field
_Field: ldx     picture                             ; The rows' bits : 50 bytes a picture, a bit
        lda     RowsLow,x                           ; a line, so even lines are bits 7,5,3,1
        sta     rows
        lda     RowsHigh,x                          ; and odd ones 6,4,2,0.
        sta     rows+1
        lda     #0
        sta     to
        lda     #$40
        sta     to+1
        lda     #25
        sta     cellRow
_CellRow:
        jsr     RowBytes                            ; This row's 8 lines : 0 or $FF each,
        ldx     #0
_Cell:  txa                                         ; and its 80 cells.
        tay
        lda     (from),y
        sta     temp
        ldy     #0
        .for    _i := 0, _i < 8, _i += 1
        lda     temp
        eor     rowBytes + _i
        sta     (to),y
        iny
        .endfor
        clc
        lda     to
        adc     #8
        sta     to
        bcc     +
        inc     to+1
+       inx
        cpx     #80
        bne     _Cell
        dec     cellRow
        bne     _CellRow

        lda     picture                             ; Drawn : copy it out.
        asl     a
        ora     field
        jsr     FieldAddress
        sta     KeepTo+1
        sty     KeepTo+2
        lda     #<KeepJob
        ldx     #>KeepJob
        jsr     RunDMA
        inc     field
        lda     field
        cmp     #2
        bne     _Field

        clc                                         ; The next picture's columns.
        lda     from
        adc     #80
        sta     from
        bcc     +
        inc     from+1
+       inc     picture
        lda     picture
        cmp     #PICTURES
        bne     _Picture
        rts

KeepJob:
        .byte   $00                                 ; Copy
        .word   16000
        .word   $4000                               ; from $04000
        .byte   0
KeepTo: .byte   0,0,0                               ; to the expansion RAM
        .byte   0
        .word   0

;
;       The next 8 of this field's lines (16 of the picture's, so 2 bytes at rows) as 0 or $FF
;       in rowBytes.
;
RowBytes:
        ldx     #0
        ldy     #0
_RBByte:
        lda     (rows),y
        ldz     field                               ; (The odd lines are a bit further on.)
        beq     +
        asl     a
+       ldz     #4
_RBBit: asl     a                                   ; Bit 7 : this line
        pha
        lda     #0
        bcc     +
        lda     #$FF
+       sta     rowBytes,x
        pla
        asl     a                                   ; (Over the other field's.)
        inx
        dez
        bne     _RBBit
        iny
        cpy     #2
        bne     _RBByte
        inw     rows
        inw     rows
        rts                                         ; (Z is 0 again.)

; *******************************************************************************************
;
;                                       Setting up
;
; *******************************************************************************************

Prepare:
        ldx     #0                                  ; Zero page
        txa
-       sta     pictureA,x
        inx
        cpx     #$60-pictureA
        bne     -
        lda     #8
        sta     eighth
        lda     #$5B
        sta     work+1
        lda     #SPRITES_ON | DMA_ON | SIDS_ON
        sta     parts
        ;
        ;       The screen : off, while it is changed. The text's rows cleared, its colours by
        ;       DMA (the colour RAM is 2K, at $1F800 ; the CPU sees the first half).
        ;
        lda     #$0B
        sta     VIC+$11
        #fill   $00000 + TEXT,2000,' '
        #fill   $1F800,2000,WHITE
        #fill   $1F800 + 22 * 80,80,YELLOW
        #fill   $1F800 + 24 * 80,80,LIGHTBLUE
        ldx     #79
-       lda     Line1,x
        sta     TEXTROW,x
        lda     Line2,x
        sta     TEXTROW+80,x
        lda     Line3,x
        sta     TEXTROW+160,x
        dex
        bpl     -
        lda     #$26                                ; The text at $0800, lower case.
        sta     VIC+$18
        ;
        ;       The bitplanes : even lines' address bits 1-3, odd lines' 5-7 (* 8K). 0 and 1,
        ;       then 2 and 3 the other way about.
        ;
        lda     #$84
        sta     VIC+$33
        sta     VIC+$34
        lda     #$48
        sta     VIC+$35
        sta     VIC+$36
        lda     #$0F
        sta     VIC+$32
        lda     #0
        sta     VIC+$3B
        lda     VIC+$30                             ; The palette registers.
        ora     #4
        sta     VIC+$30
        ldx     #15                                 ; The first 16 colours, as a C64's (for the
-       lda     TextRed,x                           ; text). The bitplanes' are changed every
        sta     $D100,x                             ; frame : see Palette.
        lda     TextGreen,x
        sta     $D200,x
        lda     TextBlue,x
        sta     $D300,x
        dex
        bpl     -
        ;
        ;       The sprites : all 8, twice the size both ways ; half in front of the bitplanes'
        ;       foreground, half behind.
        ;
        ldx     #7
-       lda     #Ball / 64
        sta     POINTERS,x
        dex
        bpl     -
        lda     #$FF
        sta     VIC+$15
        sta     VIC+$17
        sta     VIC+$1D
        lda     #$AA
        sta     VIC+$1B
        lda     #0
        sta     VIC+$1C
        ;
        ;       The timers : all four, from 1, over and over. (No interrupts from them.)
        ;
        ldx     #1
        stx     CIA1+4
        stx     CIA1+6
        stx     CIA2+4
        stx     CIA2+6
        dex
        stx     CIA1+5
        stx     CIA1+7
        stx     CIA2+5
        stx     CIA2+7
        lda     #$11
        sta     CIA1+$0E
        sta     CIA1+$0F
        sta     CIA2+$0E
        sta     CIA2+$0F
        ;
        ;       The SIDs : the parts that don't change.
        ;
        ldx     #SIDSETUP-1
-       lda     Sid0Setup,x
        sta     SID0,x
        lda     Sid1Setup,x
        sta     SID1,x
        dex
        bpl     -

        jsr     Sprites
        jsr     Palette
        lda     #<Interrupt
        sta     $FFFE
        lda     #>Interrupt
        sta     $FFFF
        lda     StepLine
        sta     VIC+$12
        lda     #$1B                                ; The screen on (and the interrupt's line's
        sta     VIC+$11                             ; bit 8 is 0).
        lda     #MODE_PLANES
        sta     VIC+$31
        lda     #1
        sta     VIC+$1A
        lda     #$FF
        sta     VIC+$19
        rts

; *******************************************************************************************
;
;                                       The interrupts
;
;       Six a frame, at the lines in StepLine :
;
;           0-3     just before each band of sprites : give the 8 their new places
;           4       just before the text : from bitplanes to 80 columns
;           5       just after it : back, and the work that is done once a frame
;
;       An interrupt can be late by as long as a chunk of DMA takes, a little over a line. So
;       these come 2 or 3 lines early ; and where the line matters, wait for it.
;
; *******************************************************************************************

Interrupt:
        pha
        phx
        phy
        cld                                         ; (The loop may have been doing decimal.)
        lda     #$FF
        sta     VIC+$19
        ldx     irqStep
        cpx     #BANDS
        bcs     _NotBand
        ;
        ;       The sprites' Ys first : a sprite that is showing goes on as it was until its
        ;       last line. Then X, and the colours, which are changed at once.
        ;
        lda     BandY,x
        .for    _n := 0, _n < 8, _n += 1
        sta     VIC + _n * 2 + 1
        .endfor
        txa
        asl     a
        asl     a
        asl     a
        tay
        lda     BandLast,x                          ; (Not until the last band's last line.)
-       cmp     VIC+$12
        bcs     -
        .for    _n := 0, _n < 8, _n += 1
        lda     SpriteX + _n,y
        sta     VIC + _n * 2
        lda     SpriteColour + _n,y
        sta     VIC + $27 + _n
        .endfor
        lda     SpriteMSB,x
        sta     VIC+$10
        bra     _Next

_NotBand:
        bne     _Bottom
-       lda     VIC+$12                             ; Line 226 : the next is the text's first.
        cmp     #226
        bcc     -
        lda     #MODE_TEXT
        sta     VIC+$31
        bra     _Next

_Bottom:
-       lda     VIC+$12                             ; Line 251 : below the text.
        cmp     #251
        bcc     -
        lda     #MODE_PLANES
        sta     VIC+$31
        jsr     EveryFrame

_Next:  ldx     irqStep                             ; The next, and its line.
        inx
        cpx     #BANDS+2
        bcc     +
        ldx     #0
+       stx     irqStep
        lda     StepLine,x
        sta     VIC+$12
        ply
        plx
        pla
        rti

StepLine:                                           ; Each 3 before its band, then the text's.
        .byte   BANDTOP + range(BANDS) * BANDGAP - 3
        .byte   224,249
BandY:  .byte   BANDTOP + range(BANDS) * BANDGAP
BandLast:
        .byte   0,BANDTOP + range(1,BANDS) * BANDGAP - 3

;
;       Once a frame, below the text.
;
EveryFrame:
        inc     irqFrame
        jsr     Switches
        jsr     Palette
        lda     parts
        and     #SPRITES_ON
        beq     +
        jsr     Sprites
+       lda     parts
        and     #SIDS_ON
        beq     +
        jsr     Music
+
        ;
        ;       Count frames ; when the clock's second changes, show the counts and start again.
        ;       (Reading the hours holds the clock's registers still until the tenths are read.)
        ;
        ldx     #irqFrames
        jsr     CountFrame
        ldx     #irqDrawn                           ; $D6FE is the emulator's : it goes up when a
        lda     DRAWN                               ; frame is drawn, so if it hasn't, this one was
        cmp     irqLast                             ; skipped (it does that if it is behind).
        sta     irqLast
        bne     +
        ldx     #irqSkipped
+       jsr     CountFrame
        lda     CIA1+$0B
        lda     CIA1+$09
        ldx     CIA1+$08
        cmp     irqSecond
        beq     _EFExit
        sta     irqSecond
        ldx     #irqFrames
        ldy     #ATFRAMES
        jsr     ShowCount
        ldx     #irqDMA
        ldy     #ATDMA
        jsr     ShowCount
        ldx     #irqCPU
        ldy     #ATCPU
        jsr     ShowCount
        ldx     #irqDrawn
        ldy     #80+ATDRAWN
        jsr     ShowCount
        ldx     #irqSkipped
        ldy     #80+ATSKIPPED
        jsr     ShowCount
_EFExit:
        rts
;
;       Add 1 to the decimal counter at zero page X (the interrupt's : see Count).
;
CountFrame:
        sed
        clc
        lda     0,x
        adc     #1
        sta     0,x
        lda     1,x
        adc     #0
        sta     1,x
        cld
        rts

;
;       Keys 1, 2 and 3 : each turns its part over as it goes down.
;
Switches:
        jsr     ScanKeyboard
        ldy     #0                                  ; Those down now, in bits 0-2
        #keydown $70
        beq     +
        ldy     #SPRITES_ON
+       #keydown $73
        beq     +
        tya
        ora     #DMA_ON
        tay
+       #keydown $10
        beq     +
        tya
        ora     #SIDS_ON
        tay
+       lda     irqKeys                             ; and not before.
        eor     #$FF
        sty     irqKeys
        and     irqKeys
        beq     _SExit
        eor     parts
        sta     parts

        ldx     #0                                  ; The sprites : enabled, or not.
        lsr     a
        bcc     +
        dex
+       stx     VIC+$15
        ldx     #ATSPRITES
        jsr     _OnOff
        lda     parts
        lsr     a
        lsr     a
        ldx     #ATDMAON
        jsr     _OnOff
        lda     parts
        lsr     a
        lsr     a
        lsr     a
        php
        ldx     #ATSIDS
        jsr     _OnOff
        ldx     #0                                  ; The SIDs : the volume and the filter, or
        ldy     #0                                  ; none.
        plp
        bcc     +
        ldx     Sid0Setup+$18
        ldy     Sid1Setup+$18
+       stx     SID0+$18
        sty     SID1+$18
_SExit: rts
;
;       "on " or "off" in the top row at column X : carry set for on.
;
_OnOff:
        ldy     #0
        bcs     +
        ldy     #3
+       .for    _i := 0, _i < 3, _i += 1
        lda     OnOffText + _i,y
        sta     TEXTROW + _i,x
        .endfor
        rts
OnOffText:
        .text   "on off"

;
;       Show the counter at zero page X, on the second row, column Y (80 on for the third), and clear it.
;
ShowCount:
        lda     2,x                                 ; (5 digits)
        jsr     _SCDigit
        lda     1,x
        jsr     _SCByte
        lda     0,x
        jsr     _SCByte
        lda     #0
        sta     0,x
        sta     1,x
        sta     2,x
        rts
_SCByte:
        pha
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        jsr     _SCDigit
        pla
        and     #15
_SCDigit:
        ora     #'0'
        sta     TEXTROW+80,y
        iny
        rts

; *******************************************************************************************
;
;       Where the sprites are : 32 of them, along sine waves. Every sprite's X is Sine of its
;       own place in the wave ; each band goes at its own speed.
;
; *******************************************************************************************

Sprites:
        ldx     #BANDS*8-1
_Sprite:
        txa                                         ; Its band,
        lsr     a
        lsr     a
        lsr     a
        tay
        lda     irqFrame                            ; the frame, times the band's speed (1-4),
-       dey
        bmi     +
        clc
        adc     irqFrame
        bra     -
+       clc
        adc     SpritePhase,x                       ; and where it starts.
        tay
        lda     SineLow,y
        sta     SpriteX,x
        lda     SineHigh,y                          ; Bit 8 of X goes in with its band's others :
        lsr     a                                   ; the last sprite first, so 0 ends in bit 0.
        rol     irqTemp
        txa
        and     #7
        bne     +
        txa
        lsr     a
        lsr     a
        lsr     a
        tay
        lda     irqTemp
        sta     SpriteMSB,y
+       dex
        bpl     _Sprite
        rts

; *******************************************************************************************
;
;       The bitplanes' colours, moved on each frame. In H1280 each pixel is two : the first in
;       colour 0-15, the second in 128-143. The first 16 are the text's and the sprites' too, so
;       only their red changes (and never 0's, the border) ; the second 16 change altogether.
;
; *******************************************************************************************

Palette:
        ldx     #15
_Colour:
        txa                                         ; Red, green and blue are the same wave, a
        asl     a                                   ; third of it apart.
        asl     a
        asl     a
        clc
        adc     irqFrame
        adc     irqFrame
        tay
        lda     Wave,y
        sta     $D180,x
        cpx     #0
        beq     +
        sta     $D100,x
+       tya
        clc
        adc     #85
        tay
        lda     Wave,y
        sta     $D280,x
        tya
        clc
        adc     #85
        tay
        lda     Wave,y
        sta     $D380,x
        dex
        bpl     _Colour
        rts

; *******************************************************************************************
;
;       The music, if it is that : a step every 6 frames. SID 0 : a drum (a triangle, falling),
;       a bass through the filter, and noise. SID 1 : a chord, one voice after another, with
;       sync and ring modulation.
;
; *******************************************************************************************

Music:
        lda     irqKick                             ; The drum falls,
        sec
        sbc     #3
        bcs     +
        lda     #2
+       sta     irqKick
        sta     SID0+1
        lda     irqFrame                            ; the filters go up and down,
        asl     a
        tay
        lda     SineLow,y
        sta     SID0+$16
        eor     #$FF
        lsr     a
        ora     #$20
        sta     SID1+$16
        lda     irqFrame                            ; and the pulse waves' widths.
        sta     SID1+2
        sta     SID1+7+2
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        sta     SID1+3
        eor     #7
        sta     SID1+7+3

        dec     irqBeat
        bpl     _MExit
        lda     #5
        sta     irqBeat
        ldx     irqNote                             ; The next step, of 32.
        inx
        txa
        and     #31
        sta     irqNote
        tax
        and     #3                                  ; Every 4 : the drum.
        bne     +
        lda     #$10
        sta     SID0+4
        lda     #40
        sta     irqKick
        lda     #$11
        sta     SID0+4
+       lda     #$20                                ; The bass : the bar's note, an octave up
        sta     SID0+7+4                            ; every other step.
        txa
        lsr     a
        lsr     a
        lsr     a
        tay
        txa
        lsr     a
        lda     BassLow,y
        ldx     BassHigh,y
        bcc     +
        asl     a
        pha
        txa
        rol     a
        tax
        pla
+       sta     SID0+7
        stx     SID0+7+1
        lda     #$21
        sta     SID0+7+4
        lda     #$80                                ; Noise, every step.
        sta     SID0+14+4
        lda     #$81
        sta     SID0+14+4
        .for    _v := 0, _v < 3, _v += 1            ; The bar's chord, a note each.
        lda     ChordLow + _v * 4,y
        sta     SID1 + _v * 7
        lda     ChordHigh + _v * 4,y
        sta     SID1 + _v * 7 + 1
        .endfor
        lda     irqNote                             ; One of the three starts again each step.
        and     #3
        tax
        cpx     #3
        beq     _MExit
        ldy     VoiceAt,x
        lda     ChordWave,x
        and     #$FE
        sta     SID1+4,y
        lda     ChordWave,x
        sta     SID1+4,y
_MExit:
        rts

VoiceAt:    .byte   0,7,14
ChordWave:  .byte   $41,$43,$15                     ; Pulse ; pulse, sync ; triangle, ring
BASSNOTES = [55.0, 43.65, 65.41, 49.0]              ; A, F, C, G : SID frequency = Hz * 17.03
BassLow:    .for _n in BASSNOTES
        .byte   int(_n * 17.03) & 255
        .endfor
BassHigh:   .for _n in BASSNOTES
        .byte   int(_n * 17.03) >> 8
        .endfor

CHORDS = [220.0,174.61,261.63,196.0, 261.63,220.0,329.63,246.94, 329.63,261.63,392.0,293.66]
ChordLow:   .for _n in CHORDS                       ; A minor, F, C, G : the first note of each,
        .byte   int(_n * 17.03) & 255               ; the second of each, the third.
        .endfor
ChordHigh:  .for _n in CHORDS
        .byte   int(_n * 17.03) >> 8
        .endfor

SIDSETUP    = 25
Sid0Setup:
        .byte   0,0,0,8,$10,$08,$A8                 ; The drum : a long fall
        .byte   0,0,0,8,$20,$09,$88                 ; The bass
        .byte   0,$F0,0,8,$80,$03,$20               ; Noise, short
        .byte   0,$40,$A2,$1C                       ; The filter : the bass, low pass. Volume 12
Sid1Setup:
        .byte   0,0,0,8,$40,$0A,$59
        .byte   0,0,0,8,$42,$0A,$59
        .byte   0,0,0,8,$14,$0A,$59
        .byte   0,$40,$67,$3C                       ; Everything filtered, low and band pass

; *******************************************************************************************
;
;                                           Data
;
; *******************************************************************************************

LoadingText:.null   "Hammer : drawing the pictures"
            ;        0         1         2         3         4         5         6         7
            ;        01234567890123456789012345678901234567890123456789012345678901234567890123456789
Line1:      .text   " HAMMER, 1280 x 400   Keys : 1 32 sprites on    2 DMA on    3 both SIDs on      "
Line2:      .text   " Frames a second .....     DMA .....K a second     CPU loops a second .....     "
Line3:      .text   " Drawn on the display .....     Skipped, to keep up .....        Reset to leave."
ATSPRITES   = 42                                    ; Columns, in Line1
ATDMAON     = 54
ATSIDS      = 72
ATFRAMES    = 17                                    ; and in Line2
ATDMA       = 31
ATCPU       = 70
ATDRAWN     = 22                                    ; and in Line3
ATSKIPPED   = 52

TextRed:    .byte   0,15,15,0,15,0,0,15,15,10,15,5,8,9,9,11     ; The C64's colours
TextGreen:  .byte   0,15,0,15,0,15,0,15,6,4,7,5,8,15,9,11
TextBlue:   .byte   0,15,0,15,15,0,15,0,0,0,7,5,8,9,15,11

SpritePhase:                                        ; Spread along the wave
        .for    _s := 0, _s < BANDS * 8, _s += 1
        .byte   (_s % 8 * 32 + _s / 8 * 20) & 255
        .endfor
SpriteColour:
        .for    _s := 0, _s < BANDS * 8, _s += 1
        .byte   (_s * 5) % 15 + 1
        .endfor

SINEX = 160 + 136 * sin(range(256) * 6.283185307 / 256)     ; X : 24 to 296
SineLow:    .byte   int(SINEX) & 255
SineHigh:   .byte   int(SINEX) >> 8
Wave:       .byte   int(7.99 + 7.99 * sin(range(256) * 6.283185307 / 256))

SpriteX:    .fill   BANDS * 8,0                     ; This frame's, from Sprites
SpriteMSB:  .fill   BANDS,0

        .align  64
Ball:   #circle 10.8

;
;       The pictures' columns : 80 bytes each, a bit a pixel. Stripes 40 pixels wide, whose
;       places move by a sine wave across the screen (and with the picture).
;
Columns:
        .for    _p := 0, _p < PICTURES, _p += 1
        .for    _c := 0, _c < 80, _c += 1
_byte   := 0
        .for    _b := 0, _b < 8, _b += 1
_x      := _c * 8 + _b
_byte   := (_byte << 1) | (int((_x + 1000 + 45 * sin((_x / 320.0 + _p * 1.0 / PICTURES) * 6.283185307)) / 40) & 1)
        .endfor
        .byte   _byte
        .endfor
        .endfor

;
;       And their rows : 50 bytes, a bit a line, the same way.
;
Rows:
        .for    _p := 0, _p < PICTURES, _p += 1
        .for    _c := 0, _c < 50, _c += 1
_byte   := 0
        .for    _b := 0, _b < 8, _b += 1
_y      := _c * 8 + _b
_byte   := (_byte << 1) | (int((_y + 1000 + 35 * sin((_y / 200.0 + _p * 1.0 / PICTURES) * 6.283185307)) / 32) & 1)
        .endfor
        .byte   _byte
        .endfor
        .endfor
RowsLow:    .byte   <(Rows + range(PICTURES) * 50)
RowsHigh:   .byte   >(Rows + range(PICTURES) * 50)

        .cerror * > $4000, "Too long : it runs into the bitplanes"
