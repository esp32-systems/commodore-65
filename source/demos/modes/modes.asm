; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      modes.asm
;       Purpose :   The display modes, one after another.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Each mode is described, then shown (SPACE moves on) :
;
;           1   40 column text                  5   320 x 200, 256 colours (8 bitplanes)
;           2   80 column text                  6   640 x 200, 16 colours (4 bitplanes)
;           3   320 x 200 bitmap                7   640 x 400, interlaced (V400)
;           4   160 x 200 multicolour bitmap    8   1280 x 200 (H1280)
;
;       The C64's modes (1, 3, 4)
;       -------------------------
;
;       Text : 1000 screen codes (the matrix), each an 8 x 8 character from the character
;       set, with a colour from the colour RAM. Bitmap ($D011 bit 5) : 8000 bytes, a bit
;       for each pixel, in 8 x 8 cells of 8 bytes ; the matrix's byte for a cell is its two
;       colours (top nibble for 1 bits, bottom nibble for 0 bits). Multicolour bitmap
;       ($D016 bit 4) : pixels twice as wide, 2 bits each : 00 the background ($D021), 01
;       the matrix's top nibble, 10 its bottom nibble, 11 the colour RAM.
;
;       The VIC sees 16K at a time (CIA2 port A bits 0-1, inverted) : the bitmap modes use
;       bank 1, $4000-$7FFF, with the matrix at $4400 and the bitmap at $6000 ($D018 $18 :
;       matrix block 1, bitmap at 8K).
;
;       The C65's text (2)
;       ------------------
;
;       H640 ($D031 bit 7) : 80 columns, 2000 characters. The colour RAM is 2K : $D030
;       bit 0 makes all of it appear at $D800-$DFFF (else $DC00 is the CIAs).
;
;       Bitplanes (5-8)
;       ---------------
;
;       BPM ($D031 bit 4) : each pixel's colour is an index into the 256 colour palette,
;       one bit from each of up to 8 bitplanes ($D032 says which are on). Each plane is
;       8000 bytes (16000 in H640), at the address its register gives ($D033-$D03A : bits
;       1-3 of each, * 8K, even planes in the first 64K, odd in the second). A plane's
;       bytes go across, then down, like text characters : byte (line / 8) * columns * 8
;       + column * 8 + line & 7.
;
;       The palette ($D030 bit 2 : the VIC-III's, not the C64's colours) : 256 colours, red
;       at $D100 + n, green $D200 + n, blue $D300 + n, 0-15 each.
;
;       The bitplanes are drawn through the VIC-III's Display Address Translator (DAT) :
;       the column (byte) goes in $D03C, the line in $D03D (its bit 8 in $D03C bit 7), and
;       then $D040-$D047 are that byte of bitplanes 0-7, wherever they are in memory. So
;       the program needn't know the layout : it draws a byte at a time, column by line.
;       DrawPlanes does this for the whole screen, asking a routine (one for each mode)
;       for each byte's 8 planes.
;
;       V400 and INT ($D031 bits 3 and 0, 7) : 400 lines. The odd lines are another set of
;       bitplanes : the top nibble of $D033-$D03A. The DAT's line is then 0-399.
;
;       H1280 ($D031 bit 2, 8) : each of the 640 pixels is shown as two, the first with its
;       index's bit 7 clear, the second with it set : the palette chooses what each half
;       shows.
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

mode        = $10                                   ; The mode being shown, 0-7
column      = $11                                   ; Drawing : the column,
lineY       = $12                                   ; the line (2 bytes),
drawCols    = $14                                   ; columns,
drawLines   = $15                                   ; lines (2 bytes),
drawPlanes  = $17                                   ; bitplanes,
drawRoutine = $18                                   ; and what works out a byte (2 bytes)
pointer     = $1A                                   ; (2 bytes)
counter     = $1C                                   ; (2 bytes)

BITMAP      = $6000                                 ; The bitmap modes : VIC bank 1,
MATRIX      = $4400                                 ; with its matrix here

        .enc    "screen"

Main:
        lda     #0
        sta     mode
_Next:
        jsr     TextMode                            ; Describe it,
        #print  12,0,WHITE,Title
        #at     2,3,YELLOW
        lda     #<ModeText
        ldx     #>ModeText
        jsr     PrintString
        lda     mode
        inc     a
        ora     #'0'
        jsr     PrintCharacter
        lda     #<OfText
        ldx     #>OfText
        jsr     PrintString
        #at     2,6,WHITE                           ; its name,
        lda     mode
        asl     a
        tax
        lda     Names,x
        pha
        lda     Names+1,x
        tax
        pla
        jsr     PrintString
        #at     2,8,GREY                            ; what it is (two lines).
        lda     mode
        asl     a
        asl     a
        tax
        phx
        lda     Descriptions,x
        pha
        lda     Descriptions+1,x
        tax
        pla
        jsr     PrintString
        #at     2,9,GREY
        plx
        lda     Descriptions+2,x
        pha
        lda     Descriptions+3,x
        tax
        pla
        jsr     PrintString
        #print  2,22,LIGHTBLUE,SpaceShow
        jsr     WaitSpace
        lda     mode                                ; Show it : call its routine, from the
        asl     a                                   ; table Modes. (JSR (abs,X) : a 65CE02
        tax                                         ; instruction.)
        jsr     (Modes,x)
        jsr     WaitSpace
        lda     mode                                ; and the next.
        inc     a
        and     #7
        sta     mode
        bra     _Next

Modes:  .word   Text40,Text80,Bitmap,MCMBitmap,Planes256,Planes640,Planes400,Planes1280
Names:  .word   Name1,Name2,Name3,Name4,Name5,Name6,Name7,Name8
Descriptions:                                       ; Two lines each
        .word   Text1,Text1b,Text2,Text2b,Text3,Text3b,Text4,Text4b
        .word   Text5,Text5b,Text6,Text6b,Text7,Text7b,Text8,Text8b

;
;       Back to 40 column text, the C64's colours, a clear screen.
;
TextMode:
        lda     #$1B
        sta     VIC+$11
        lda     #$08
        sta     VIC+$16
        lda     #$16
        sta     VIC+$18
        lda     #$40
        sta     VIC+$31
        lda     #0
        sta     VIC+$30
        sta     VIC+$32
        sta     VIC+$20
        sta     VIC+$21
        lda     #3
        sta     CIA2
        lda     #LIGHTGREY
        jmp     ClearScreen

; *******************************************************************************************
;
;                                       1 : 40 column text
;
; *******************************************************************************************

Text40:
        lda     #LIGHTGREY
        jsr     ClearScreen
        #print  4,1,WHITE,Text40Title
        ldx     #0                                  ; All 256 characters, from line 4,
-       txa
        sta     SCREEN + 4 * 40,x
        and     #15                                 ; in all 15 colours (not black).
        cmp     #15
        bne     +
        lda     #1
+       inc     a
        sta     COLOURRAM + 4 * 40,x
        inx
        bne     -
        #print  4,14,CYAN,Text40Words
        rts

; *******************************************************************************************
;
;                                       2 : 80 column text
;
; *******************************************************************************************

Text80:
        lda     #$C0                                ; 640 across, 3.5MHz
        sta     VIC+$31
        lda     #$26                                ; The matrix at $0800, the lower case set
        sta     VIC+$18
        lda     #<($0800)
        sta     pointer
        lda     #>($0800)
        sta     pointer+1
        lda     #<2000
        sta     counter
        lda     #>2000
        sta     counter+1
        ldy     #0                                  ; 2000 characters : the text, again and again
_T80:
        lda     Text80Words,y
        bne     +
        ldy     #0
        lda     Text80Words
+       sta     (pointer),z
        iny
        inw     pointer
        dew     counter
        lda     counter
        ora     counter+1
        bne     _T80
        lda     VIC+$30                             ; Colour RAM : $DC00 is colour RAM too,
        ora     #1                                  ; so all 2K is at $D800.
        sta     VIC+$30
        lda     #<COLOURRAM
        sta     pointer
        lda     #>COLOURRAM
        sta     pointer+1
        ldx     #0                                  ; A colour for each row of 80
_Row:
        txa
        and     #7
        tay
        lda     RowColours,y
        ldy     #80
-       sta     (pointer),z
        inw     pointer
        dey
        bne     -
        inx
        cpx     #25
        bne     _Row
        lda     VIC+$30
        and     #$FE
        sta     VIC+$30
        rts

RowColours:
        .byte   WHITE,YELLOW,LIGHTGREEN,CYAN,LIGHTBLUE,PURPLE,PINK,ORANGE

; *******************************************************************************************
;
;                                   3 : 320 x 200 bitmap
;
; *******************************************************************************************

Bitmap:
        jsr     BitmapMemory
        lda     #$3B                                ; Bitmap
        sta     VIC+$11
        ldx     #0                                  ; The bitmap : each cell an X, so that they
_BMCells:                                           ; join up into diagonal lines.
        ldy     #7
-       lda     CrossLines,y
        sta     (pointer),y
        dey
        bpl     -
        jsr     NextCell
        bne     _BMCells
        lda     #<MATRIX                            ; The colours : a cell's, from the matrix
        sta     pointer
        lda     #>MATRIX
        sta     pointer+1
        jsr     ColourCells
        rts

CrossLines:
        .byte   $81,$42,$24,$18,$18,$24,$42,$81

; *******************************************************************************************
;
;                               4 : 160 x 200 multicolour bitmap
;
; *******************************************************************************************

MCMBitmap:
        jsr     BitmapMemory
        lda     #$3B                                ; Bitmap,
        sta     VIC+$11
        lda     #$18                                ; multicolour
        sta     VIC+$16
_MCells:
        ldy     #7                                  ; Each cell : the four colours, in bands
-       lda     Bands,y                             ; which slope.
        sta     (pointer),y
        dey
        bpl     -
        jsr     NextCell
        bne     _MCells
        lda     #<MATRIX                            ; Colours 01 and 10 : the matrix,
        sta     pointer
        lda     #>MATRIX
        sta     pointer+1
        jsr     ColourCells
        lda     #<COLOURRAM                         ; 11 : the colour RAM,
        sta     pointer
        lda     #>COLOURRAM
        sta     pointer+1
        jsr     ColourCells
        lda     #BLUE                               ; 00 : the background.
        sta     VIC+$21
        rts

Bands:  .byte   %00011011,%00011011,%01101100,%01101100
        .byte   %10110001,%10110001,%11000110,%11000110

;
;       The bitmap's memory : VIC bank 1 ($4000), the matrix at $4400, the bitmap at $6000.
;       pointer is set to the bitmap, counter to its 1000 cells.
;
BitmapMemory:
        lda     #2
        sta     CIA2
        lda     #$18
        sta     VIC+$18
        lda     #<BITMAP
        sta     pointer
        lda     #>BITMAP
        sta     pointer+1
        lda     #<1000
        sta     counter
        lda     #>1000
        sta     counter+1
        rts

;
;       Move pointer on a cell (8 bytes), count it : Z set when all 1000 are done.
;
NextCell:
        clc
        lda     pointer
        adc     #8
        sta     pointer
        bcc     +
        inc     pointer+1
+       dew     counter
        lda     counter
        ora     counter+1
        rts

;
;       Colour 1000 cells from pointer : (column + row), with the next colour in the top
;       nibble.
;
ColourCells:
        ldx     #0                                  ; Row
_CCRow:
        ldy     #0                                  ; Column
-       tya
        stx     temp
        clc
        adc     temp
        and     #15
        sta     temp
        asl     a
        asl     a
        asl     a
        asl     a
        ora     temp
        eor     #$10
        sta     (pointer),y
        iny
        cpy     #40
        bne     -
        clc
        lda     pointer
        adc     #40
        sta     pointer
        bcc     +
        inc     pointer+1
+       inx
        cpx     #25
        bne     _CCRow
        rts

; *******************************************************************************************
;
;                       The bitplane modes : drawing through the DAT
;
; *******************************************************************************************

;
;       Set up the bitplanes : A the $D031 mode, X the enabled planes. Bitplane addresses :
;       Y (16 bytes) from the table there.
;
BitplaneMode:
        sta     VIC+$31
        stx     VIC+$32
        ldx     #0
-       lda     PlaneAddresses,y
        sta     VIC+$33,x
        iny
        inx
        cpx     #8
        bne     -
        lda     VIC+$30                             ; The palette registers
        ora     #4
        sta     VIC+$30
        lda     #0
        sta     VIC+$20
        sta     VIC+$3B                             ; (None complemented.)
        rts

PlaneAddresses:
Addresses320:                                       ; Even planes in bank 0, odd in bank 1 : 8K
        .byte   $04,$04,$06,$06,$08,$08,$0A,$0A     ; blocks $4000-$BFFF
Addresses640:                                       ; 16K blocks : $4000 and $8000
        .byte   $04,$04,$08,$08,0,0,0,0
Addresses400:                                       ; Even lines $4000, odd lines $8000
        .byte   $84,$84,0,0,0,0,0,0

;
;       Draw every byte of the bitplanes : drawCols across, drawLines down, drawPlanes
;       planes, each byte's planes from drawRoutine (into PlaneBytes, from column and lineY).
;
DrawPlanes:
        lda     #0
        sta     lineY
        sta     lineY+1
_DPLine:
        lda     #0
        sta     column
_DPColumn:
        jsr     _DPCall                             ; The bytes,
        lda     lineY+1                             ; where they go,
        lsr     a
        lda     column
        bcc     +
        ora     #$80
+       sta     VIC+$3C
        lda     lineY
        sta     VIC+$3D
        ldx     #0                                  ; and there.
-       lda     PlaneBytes,x
        sta     VIC+$40,x
        inx
        cpx     drawPlanes
        bne     -
        inc     column
        lda     column
        cmp     drawCols
        bne     _DPColumn
        inw     lineY
        lda     lineY
        cmp     drawLines
        bne     _DPLine
        lda     lineY+1
        cmp     drawLines+1
        bne     _DPLine
        rts
_DPCall:
        jmp     (drawRoutine)

PlaneBytes:
        .fill   8,0

;
;       Set up a drawing : drawing cols,lines,planes,routine
;
drawing .macro
        lda     #\1
        sta     drawCols
        lda     #<\2
        sta     drawLines
        lda     #>\2
        sta     drawLines+1
        lda     #\3
        sta     drawPlanes
        lda     #<\4
        sta     drawRoutine
        lda     #>\4
        sta     drawRoutine+1
        jsr     DrawPlanes
        .endm

;
;       A colour index (A) to the planes' bytes : $FF in each plane whose bit is set.
;
IndexToPlanes:
        ldx     #0
-       lsr     a
        pha
        lda     #0
        bcc     +
        lda     #$FF
+       sta     PlaneBytes,x
        pla
        inx
        cpx     #8
        bne     -
        rts

; *******************************************************************************************
;
;                               5 : 320 x 200, 256 colours
;
; *******************************************************************************************

Planes256:
        ldx     #0                                  ; The palette : red down, green across,
-       txa                                         ; (index : red in the top nibble, green
        lsr     a                                   ; the bottom), blue a little.
        lsr     a
        lsr     a
        lsr     a
        sta     $D100,x
        txa
        and     #15
        sta     $D200,x
        lda     #6
        sta     $D300,x
        inx
        bne     -
        lda     #$50                                ; Bitplanes, 320 across
        ldx     #$FF                                ; All 8 planes
        ldy     #Addresses320 - PlaneAddresses
        jsr     BitplaneMode
        #drawing 40,200,8,Pixel256
        rts

Pixel256:
        ldx     lineY                               ; Red : the line / 12.5,
        lda     RedFromLine,x
        ldx     column                              ; green : the column / 2.5
        ora     GreenFromColumn,x
        jmp     IndexToPlanes

RedFromLine:
        .byte   (range(200) * 16 / 200) << 4
GreenFromColumn:
        .byte   range(40) * 16 / 40

; *******************************************************************************************
;
;                               6 : 640 x 200, 16 colours
;
; *******************************************************************************************

Planes640:
        jsr     Palette16
        lda     #$D0                                ; Bitplanes, 640 across
        ldx     #$0F                                ; 4 planes
        ldy     #Addresses640 - PlaneAddresses
        jsr     BitplaneMode
        #drawing 80,200,4,Pixel16
        rts

Pixel16:
        lda     column                              ; Diagonal bands, 16 colours
        lsr     a
        lsr     a
        sta     temp
        lda     lineY
        lsr     a
        lsr     a
        lsr     a
        clc
        adc     temp
        and     #15
        jmp     IndexToPlanes

;
;       A rainbow palette in 0-15.
;
Palette16:
        ldx     #15
-       lda     RainbowRed,x
        sta     $D100,x
        lda     RainbowGreen,x
        sta     $D200,x
        lda     RainbowBlue,x
        sta     $D300,x
        dex
        bpl     -
        rts

RainbowRed:     .byte   0,15,15,15,15,10, 5, 0, 0, 0, 0, 0, 5,10,15,15
RainbowGreen:   .byte   0, 0, 5,10,15,15,15,15,15,15,10, 5, 0, 0, 0,15
RainbowBlue:    .byte   0, 0, 0, 0, 0, 0, 0, 0, 5,10,15,15,15,15,15,15

; *******************************************************************************************
;
;                               7 : 640 x 400, interlaced
;
; *******************************************************************************************

Planes400:
        jsr     Palette4
        lda     #$D9                                ; Bitplanes, 640 across, V400 and INT
        ldx     #$03                                ; 2 planes
        ldy     #Addresses400 - PlaneAddresses
        jsr     BitplaneMode
        #drawing 80,400,2,Pixel400
        rts

;
;       Every fourth line (of 400) is colour 1, and a diagonal line every 16 pixels is
;       colour 2 : only 400 lines show them all.
;
Pixel400:
        lda     #0                                  ; Plane 0 : the lines
        sta     PlaneBytes
        lda     lineY
        and     #3
        bne     +
        lda     #$FF
        sta     PlaneBytes
+       lda     column                              ; Plane 1 : the diagonal. Pixel X is on if
        asl     a                                   ; (X - line) mod 16 is 0 : in this byte,
        asl     a                                   ; bit (line - column * 8) mod 16, if
        asl     a                                   ; that is under 8.
        sta     temp
        lda     lineY
        sec
        sbc     temp
        and     #15
        tax
        lda     #0
        cpx     #8
        bcs     +
        lda     BitFromLeft,x
+       sta     PlaneBytes+1
        rts

BitFromLeft:
        .byte   $80,$40,$20,$10,$08,$04,$02,$01

;
;       4 colours : black, white, cyan, yellow.
;
Palette4:
        ldx     #3
-       lda     Four,x
        sta     $D100,x
        lda     Four+4,x
        sta     $D200,x
        lda     Four+8,x
        sta     $D300,x
        dex
        bpl     -
        rts

Four:   .byte   0,15,0,15                           ; Red
        .byte   0,15,15,15                          ; Green
        .byte   0,15,15,0                           ; Blue

; *******************************************************************************************
;
;                               8 : 1280 x 200 (H1280)
;
; *******************************************************************************************

;
;       In H1280, each 640 pixel is two : the first with its colour index, the second with
;       index + 128. So the palette decides which plane each half shows : here, 0-127 show
;       plane 0 (white if set), 128-255 show plane 1.
;
Planes1280:
        ldx     #0
-       lda     #0                                  ; First half : plane 0
        cpx     #128
        bcs     _Late
        txa
        and     #1
        bra     _Colour
_Late:  txa                                         ; Second half : plane 1
        and     #2
_Colour:
        beq     +
        lda     #15
+       sta     $D100,x
        sta     $D200,x
        sta     $D300,x
        inx
        bne     -
        lda     #$D4                                ; Bitplanes, 640 across, H1280
        ldx     #$03                                ; 2 planes
        ldy     #Addresses640 - PlaneAddresses
        jsr     BitplaneMode
        #drawing 80,200,2,Pixel1280
        rts

;
;       Bands of 16 lines : in one, plane 0 set (the first half of each pixel white : 1280
;       pixel stripes), in the next plane 1 (the second half), then both, then neither.
;
Pixel1280:
        lda     lineY
        lsr     a
        lsr     a
        lsr     a
        lsr     a
        and     #3
        tax
        lda     Early,x
        sta     PlaneBytes
        lda     Late,x
        sta     PlaneBytes+1
        rts

Early:  .byte   $FF,$00,$FF,$AA
Late:   .byte   $00,$FF,$FF,$55

; *******************************************************************************************
;
;                                           Text
;
; *******************************************************************************************

Title:  .null   "Display Modes"
ModeText:
        .null   "Mode "
OfText: .null   " of 8"
SpaceShow:
        .null   "SPACE : show it, then SPACE : the next"

Name1:  .null   "40 column text"
Name2:  .null   "80 column text"
Name3:  .null   "320 x 200 bitmap"
Name4:  .null   "160 x 200 multicolour bitmap"
Name5:  .null   "320 x 200, 256 colours"
Name6:  .null   "640 x 200, 16 colours"
Name7:  .null   "640 x 400, interlaced"
Name8:  .null   "1280 x 200"

Text1:  .null   "The C64's text screen : all 256"
Text1b: .null   "characters, in 15 colours."
Text2:  .null   "The C65's 80 column screen (H640),"
Text2b: .null   "with 2K of colour RAM."
Text3:  .null   "Hires bitmap : two colours in"
Text3b: .null   "each 8 x 8 cell."
Text4:  .null   "Four colours in each cell, the"
Text4b: .null   "pixels twice as wide."
Text5:  .null   "Eight bitplanes : a palette of"
Text5b: .null   "256 from 4096 colours."
Text6:  .null   "Four bitplanes, 640 pixels across"
Text6b: .null   "(H640)."
Text7:  .null   "V400 and INT : the odd lines are"
Text7b: .null   "another set of bitplanes."
Text8:  .null   "H1280 : each pixel is split in"
Text8b: .null   "two by the palette."

Text40Title:
        .null   "40 columns : the character set"
Text40Words:
        .null   "Lower case, Upper Case, 0123456789"
Text80Words:
        .null   "The Commodore 65 has an 80 column text mode : H640, bit 7 of $D031. "
