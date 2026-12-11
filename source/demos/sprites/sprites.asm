; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      sprites.asm
;       Purpose :   Sprites : multicolour, expanded, priority and collisions.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Eight balls bounce round the screen, over (and under) a screen of text :
;
;           Sprites 0-3     multicolour : 12 x 21 pixels, each twice as wide, in 3 colours
;           Sprites 4-5     expanded across ($D01D) : twice as wide
;           Sprites 6-7     expanded down ($D017) : twice as tall
;           Sprites 4-7     behind the text ($D01B) : the text's pixels show over them
;
;       The bottom of the screen shows the two collision registers, live (a * under each
;       sprite whose bit is set) :
;
;           $D01E   sprite to sprite : a bit for each sprite that touched another
;           $D01F   sprite to background : a bit for each that touched the text
;
;       A sprite that has touched another turns white for that frame.
;
;       Sprites
;       -------
;
;       The VIC-III has 8 sprites, each 24 x 21 pixels, anywhere on the screen. For sprite n :
;
;           $D000 + 2n      X, bits 0-7 ; bit 8 is bit n of $D010
;           $D001 + 2n      Y
;           $D027 + n       its colour
;           SCREEN+$3F8+n   its data's address / 64 (in the VIC's 16K bank)
;
;       and one bit each (bit n) in : $D015 on, $D017 expanded down, $D01B behind the
;       background, $D01C multicolour, $D01D expanded across.
;
;       A multicolour sprite has 2 bits a pixel : 00 transparent, 01 $D025, 10 its own
;       colour, 11 $D026. The collision registers are cleared when they are read, so they
;       are read once a frame.
;
;       Sprite positions are the VIC's : the text area starts at X 24, Y 50.
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

SPRITEDATA  = $0C00                                 ; Block 48 : the hires ball, 49 the multicolour

spriteHits  = $10                                   ; This frame's $D01E
backHits    = $11                                   ; and $D01F
msb         = $12                                   ; Building $D010

        .enc    "screen"

Main:
        ;
        ;       The two sprite shapes : copy them where the VIC sees them.
        ;
        ldx     #127
-       lda     Shapes,x
        sta     SPRITEDATA,x
        dex
        bpl     -

        ;
        ;       Text for them to go over and under : "C65 " again and again, in greys, on
        ;       rows 8-16 (the sprites touch it only some of the time).
        ;
        lda     #<(SCREEN + 8 * 40)
        sta     temp
        lda     #>(SCREEN + 8 * 40)
        sta     temp+1
        ldx     #0
        stx     FillCount
_Fill:
        txa                                         ; The character : "C65 " repeating,
        and     #3
        tay
        lda     Pattern,y
        sta     (temp),z
        lda     temp+1                              ; its colour, in the colour RAM.
        pha
        clc
        adc     #>(COLOURRAM - SCREEN)
        sta     temp+1
        txa
        lsr     a
        lsr     a
        and     #3
        tay
        lda     Greys,y
        sta     (temp),z
        pla
        sta     temp+1
        inw     temp
        inx
        bne     +
        inc     FillCount                           ; (9 rows : 360 characters.)
+       lda     FillCount
        cmp     #>360
        bne     _Fill
        cpx     #<360
        bne     _Fill
        #print  13,0,WHITE,Title
        #print  0,1,GREY,Help
        #print  22,22,WHITE,Numbers
        #print  0,23,LIGHTBLUE,SpriteRow
        #print  0,24,LIGHTBLUE,BackRow

        ;
        ;       The sprites : data, modes, colours.
        ;
        ldx     #7
-       lda     Block,x
        sta     SCREEN + $3F8,x
        lda     Colour,x
        sta     VIC+$27,x
        dex
        bpl     -
        lda     #$0F                                ; 0-3 multicolour
        sta     VIC+$1C
        lda     #YELLOW                             ; Their other two colours
        sta     VIC+$25
        lda     #WHITE
        sta     VIC+$26
        lda     #$30                                ; 4-5 expanded across,
        sta     VIC+$1D
        lda     #$C0                                ; 6-7 expanded down,
        sta     VIC+$17
        lda     #$F0                                ; 4-7 behind the text.
        sta     VIC+$1B
        lda     #$FF                                ; All on.
        sta     VIC+$15
        lda     VIC+$1E                             ; (Clear the collisions.)
        lda     VIC+$1F

; *******************************************************************************************
;
;                                       Each frame
;
; *******************************************************************************************

Loop:
        jsr     WaitFrame
        lda     VIC+$1E                             ; The collisions, since the last read
        sta     spriteHits
        lda     VIC+$1F
        sta     backHits
        ldx     #7                                  ; Move each,
-       jsr     MoveX
        jsr     MoveY
        dex
        bpl     -
        jsr     PlaceSprites                        ; put them there,
        jsr     ShowHits                            ; and show what they hit.
        jmp     Loop

;
;       Move sprite X across : add its speed (signed), and bounce off the sides.
;
MoveX:
        lda     DX,x                                ; The speed, sign extended to 16 bits
        sta     temp
        lda     #0
        bit     temp
        bpl     +
        lda     #$FF
+       sta     temp+1
        clc                                         ; X += speed
        lda     XLo,x
        adc     temp
        sta     XLo,x
        lda     XHi,x
        adc     temp+1
        sta     XHi,x
        bmi     _Left                               ; Off the left : below 24 ?
        bne     _Right
        lda     XLo,x
        cmp     #24
        bcs     _Right
_Left:  lda     #24                                 ; Yes : put it at 24, moving right.
        sta     XLo,x
        lda     #0
        sta     XHi,x
        lda     DX,x
        bpl     +
        neg     a
        sta     DX,x
+       rts
_Right: sec                                         ; Off the right : over its largest X ?
        lda     MaxXLo,x
        sbc     XLo,x
        lda     MaxXHi,x
        sbc     XHi,x
        bcs     +                                   ; (No.)
        lda     MaxXLo,x                            ; Yes : put it there, moving left.
        sta     XLo,x
        lda     MaxXHi,x
        sta     XHi,x
        lda     DX,x
        bmi     +
        neg     a
        sta     DX,x
+       rts

;
;       Move sprite X down : the same, in 8 bits.
;
MoveY:
        lda     YPos,x
        clc
        adc     DY,x
        sta     YPos,x
        cmp     #50                                 ; Off the top ?
        bcs     _Bottom
        lda     #50
        sta     YPos,x
        lda     DY,x
        bpl     +
        neg     a
        sta     DY,x
+       rts
_Bottom:
        cmp     MaxY,x                              ; Off the bottom ?
        bcc     +
        beq     +
        lda     MaxY,x
        sta     YPos,x
        lda     DY,x
        bmi     +
        neg     a
        sta     DY,x
+       rts

;
;       Put the sprites where they are : X and Y, the X bit 8s, and the colours (white if
;       it touched another sprite).
;
PlaceSprites:
        ldx     #7
_Place:
        txa                                         ; Y = X * 2 : its registers
        asl     a
        tay
        lda     XLo,x
        sta     VIC,y
        lda     YPos,x
        sta     VIC+1,y
        lda     XHi,x                               ; Bit 8 of X : into msb, sprite 7 first,
        lsr     a                                   ; so it ends in bit 7.
        rol     msb
        lda     spriteHits                          ; The colour
        and     Bit,x
        beq     +
        lda     #WHITE
        bra     ++
+       lda     Colour,x
+       sta     VIC+$27,x
        dex
        bpl     _Place
        lda     msb
        sta     VIC+$10
        rts

;
;       Show the collision registers : a mark under each sprite's number if its bit is set.
;
ShowHits:
        lda     spriteHits
        ldx     #<(SCREEN + 23 * 40 + 22)
        jsr     _ShowBits
        lda     backHits
        ldx     #<(SCREEN + 24 * 40 + 22)
_ShowBits:
        stx     temp                                ; (Rows 23 and 24 are in the same page.)
        ldx     #>(SCREEN + 23 * 40 + 22)
        stx     temp+1
        ldy     #0
-       lsr     a                                   ; Bit 0 (sprite 0) first
        pha
        lda     #'.'
        bcc     +
        lda     #'*'                                ; (It hit.)
+       sta     (temp),y
        pla
        iny
        iny
        cpy     #16
        bne     -
        rts

; *******************************************************************************************
;
;                                           Data
;
; *******************************************************************************************

FillCount:
        .byte   0
Pattern:.text   "c65 "
Greys:  .byte   DARKGREY,GREY,DARKGREY,LIGHTGREY

Bit:    .byte   1,2,4,8,16,32,64,128
Block:  .byte   49,49,49,49,48,48,48,48             ; 0-3 the multicolour shape, 4-7 the hires
Colour: .byte   RED,GREEN,BLUE,PURPLE,CYAN,ORANGE,LIGHTGREEN,PINK

XLo:    .byte   <(40 + range(8) * 34)               ; Where they start,
XHi:    .byte   >(40 + range(8) * 34)
YPos:   .byte   60,90,120,150,180,70,100,130
DX:     .byte   1,2,$FF,$FE,1,$FF,2,$FE             ; and how fast they go (signed).
DY:     .byte   1,$FF,2,$FE,$FF,1,$FE,2

MaxXLo: .byte   <[320,320,320,320,296,296,320,320]  ; The furthest each can go : the right
MaxXHi: .byte   >[320,320,320,320,296,296,320,320]  ; edge, less its width,
MaxY:   .byte   229,229,229,229,229,229,208,208     ; and the bottom, less its height.

;
;       The shapes : a hires ball (24 x 21), and a multicolour one (12 x 21, 2 bits a pixel)
;       in rings : the outside 01 (yellow), then 10 (the sprite's colour), the middle 11
;       (white).
;
Shapes:
        .for _y := 0, _y < 21, _y += 1                  ; Hires : 1 bit a pixel, inside the
_row    := 0                                            ; circle.
        .for _x := 0, _x < 24, _x += 1
        .if (_x * 2 - 23) ** 2 + 4 * (_y - 10) ** 2 < 440
_row    := _row | (1 << (23 - _x))
        .endif
        .endfor
        .byte   _row >> 16, (_row >> 8) & 255, _row & 255
        .endfor
        .byte   0                                       ; (Each is 64 bytes : 63 and a spare.)

        .for _y := 0, _y < 21, _y += 1
_row    := 0
        .for _x := 0, _x < 12, _x += 1
_d      := (_x * 2 + 1 - 12) ** 2 + (_y - 10) ** 2
_c      := 0
        .if _d < 100
_c      := 1
        .endif
        .if _d < 64
_c      := 2
        .endif
        .if _d < 20
_c      := 3
        .endif
_row    := _row | (_c << (22 - _x * 2))
        .endfor
        .byte   _row >> 16, (_row >> 8) & 255, _row & 255
        .endfor
        .byte   0

Title:  .null   "Sprites"
Help:   .null   "0-3 multicolour, 4-7 expanded and behind"
Numbers:.null   "0 1 2 3 4 5 6 7"
SpriteRow:
        .null   "Sprite-sprite $D01E :"
BackRow:.null   "Sprite-text   $D01F :"
