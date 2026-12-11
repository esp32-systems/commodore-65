; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      multiplex.asm
;       Purpose :   32 sprites from 8, by raster interrupts.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       The VIC-III has 8 sprites. But it draws the screen a line at a time, top to bottom,
;       and draws each sprite from its registers as they are when it gets to that line.
;       So once the VIC has drawn the last line of a sprite, the sprite can be moved further
;       down the screen, and the VIC draws it again there : the same 8 sprites, used more
;       than once a frame. This is "multiplexing".
;
;       Here there are 4 bands of 8 balls, 32 in all, each band waving across the screen.
;       The VIC interrupts the CPU at 4 lines (the raster interrupt), each just below a
;       band and above the next ; the interrupt routine copies the next band's 32 values
;       (X, Y and colour for 8 sprites, and the X bit 8s) into the sprite registers.
;
;           line 20     load band 0         (its balls are at lines 62-91)
;           line 92     load band 1         (110-139)
;           line 140    load band 2         (158-187)
;           line 188    load band 3         (206-235)
;
;       The main program works out where all 32 should be, once a frame, into tables : the
;       interrupts only copy them.
;
;       The interrupt routine changes the border colour while it runs, so each one shows
;       as a stripe in the border : how long it takes, and where on the screen it is.
;
;       Raster interrupts
;       -----------------
;
;           $D012       the line to interrupt at (bits 0-7 ; bit 8 is $D011 bit 7)
;           $D01A       which interrupts are on : bit 0 the raster's
;           $D019       which have happened : bit 0 the raster's ; writing 1s clears them,
;                       which must be done, else the interrupt happens again at once.
;
;       With no ROM mapped (as these demos run), the CPU finds its interrupt routine's
;       address at $FFFE (in RAM).
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

SPRITEDATA  = $0C00                                 ; Block 48 : the ball

band        = $10                                   ; The band the next interrupt loads (0-3)
phase       = $11                                   ; Moves the waves on, each frame
phase2      = $12                                   ; (Twice it : the bobbing up and down.)
msb         = $13                                   ; Building a band's X bit 8s

BANDS       = 4

        .enc    "screen"

Main:
        ldx     #63                                 ; The ball, where the VIC sees it.
-       lda     Ball,x
        sta     SPRITEDATA,x
        dex
        bpl     -
        ldx     #7                                  ; All 8 sprites show it ; all on.
        lda     #SPRITEDATA / 64
-       sta     SCREEN + $3F8,x
        dex
        bpl     -
        lda     #$FF
        sta     VIC+$15

        #print  15,0,WHITE,Title
        #print  0,1,GREY,Help1
        #print  0,24,GREY,Help2

        lda     #0
        sta     phase
        jsr     Positions                           ; Where they start.

        ;
        ;       The raster interrupt : at IrqLine[0] first, its routine at $FFFE. Interrupts
        ;       are off (Start did SEI) while it is set up.
        ;
        lda     #<Interrupt
        sta     $FFFE
        lda     #>Interrupt
        sta     $FFFF
        lda     #0
        sta     band
        lda     IrqLine                             ; The line (bit 8, $D011 bit 7, is 0 :
        sta     VIC+$12                             ; Start set $D011 to $1B).
        lda     #1                                  ; The raster interrupt on,
        sta     VIC+$1A
        lda     #$FF                                ; none waiting,
        sta     VIC+$19
        cli                                         ; and go.

Loop:
        jsr     WaitFrame                           ; (Line 251 : below the last band.)
        inc     phase
        lda     phase
        asl     a
        sta     phase2
        jsr     Positions
        jmp     Loop

; *******************************************************************************************
;
;                       The interrupt : load the next band into the sprites
;
; *******************************************************************************************

Interrupt:
        pha                                         ; The registers the routine uses : it
        phx                                         ; must leave them as they were.
        phy
        inc     VIC+$20                             ; The border : a stripe while it runs.
        lda     #$FF                                ; This interrupt has been seen.
        sta     VIC+$19

        ldx     band                                ; Y = band * 8 : its first sprite in
        lda     BandFirst,x                         ; the tables.
        tay
        .for    _n := 0, _n < 8, _n += 1            ; For each sprite (written out 8 times,
        lda     SpriteX + _n,y                      ; as there is no time to loop) : X,
        sta     VIC + _n * 2
        lda     SpriteY + _n,y                      ; Y,
        sta     VIC + _n * 2 + 1
        lda     SpriteColour + _n,y                 ; colour.
        sta     VIC + $27 + _n
        .endfor
        lda     SpriteMSB,x                         ; The 8 X bit 8s.
        sta     VIC+$10

        inx                                         ; The next band (0 after 3),
        txa
        and     #BANDS - 1
        sta     band
        tax
        lda     IrqLine,x                           ; and the line its interrupt is at.
        sta     VIC+$12

        dec     VIC+$20                             ; The border back.
        ply
        plx
        pla
        rti

; *******************************************************************************************
;
;           Positions : where all 32 are, this frame, into SpriteX/Y and SpriteMSB.
;
;       Sprite s (0-31) is number s & 7 of band s / 8. Across, it is at its place in the
;       band, plus a sine wave (which moves along as phase goes up) ; down, at its band's
;       line, plus a smaller, faster, wave.
;
; *******************************************************************************************

Positions:
        ldx     #31                                 ; Last first : so a band's sprite 0 is
_Sprite:                                            ; done last, its X bit 8 in bit 0.
        ;
        ;       X = BaseX[s] + Sine[s * 8 + phase] : 16 bits, the sine sign extended.
        ;
        txa
        asl     a
        asl     a
        asl     a
        clc
        adc     phase
        tay
        lda     Sine,y
        sta     temp
        lda     #0
        bit     temp
        bpl     +
        lda     #$FF
+       sta     temp+1
        clc
        lda     BaseXLo,x
        adc     temp
        sta     SpriteX,x
        lda     BaseXHi,x
        adc     temp+1
        lsr     a                                   ; Bit 8 into carry, and into msb.
        rol     msb
        ;
        ;       Y = the band's line + Bob[s * 16 + phase * 2].
        ;
        txa
        asl     a
        asl     a
        asl     a
        asl     a
        clc
        adc     phase2
        tay
        lda     Bob,y
        clc
        adc     BaseY,x
        sta     SpriteY,x
        ;
        ;       The band's first sprite (s & 7 = 0) : its 8 X bit 8s are done.
        ;
        txa
        and     #7
        bne     +
        txa
        lsr     a
        lsr     a
        lsr     a
        tay
        lda     msb
        sta     SpriteMSB,y
+       dex
        bpl     _Sprite
        rts

; *******************************************************************************************
;
;                                           Data
;
; *******************************************************************************************

IrqLine:.byte   20,92,140,188                       ; Where each band is loaded,
BandFirst:
        .byte   0,8,16,24                           ; and its first sprite.

BaseXLo:                                            ; Each sprite's place across : 8 in a
        .for    _s := 0, _s < 32, _s += 1           ; band, 34 apart (the sine adds -20 to
        .byte   <(46 + (_s % 8) * 34)               ; 20 : 26 to 324, on the screen).
        .endfor
BaseXHi:
        .for    _s := 0, _s < 32, _s += 1
        .byte   >(46 + (_s % 8) * 34)
        .endfor
BaseY:                                              ; Its band's line : the bob adds -4 to 4.
        .for    _s := 0, _s < 32, _s += 1
        .byte   66 + (_s / 8) * 48
        .endfor

SpriteColour:                                       ; Each band in its own colours.
        .byte   RED,ORANGE,YELLOW,LIGHTGREEN,GREEN,CYAN,LIGHTBLUE,PURPLE
        .byte   PINK,RED,PINK,RED,PINK,RED,PINK,RED
        .byte   LIGHTGREY,GREY,DARKGREY,GREY,LIGHTGREY,WHITE,LIGHTGREY,WHITE
        .byte   BLUE,LIGHTBLUE,CYAN,LIGHTBLUE,BLUE,LIGHTBLUE,CYAN,LIGHTBLUE

Sine:                                               ; 256 steps of a sine wave, -20 to 20,
        .for    _i := 0, _i < 256, _i += 1          ; as signed bytes,
        .char   round(20 * sin(_i * 2.0 * pi / 256))
        .endfor
Bob:                                                ; and -4 to 4.
        .for    _i := 0, _i < 256, _i += 1
        .char   round(4 * sin(_i * 2.0 * pi / 256))
        .endfor

Ball:                                               ; A ball : 24 x 21, 1 bit a pixel.
        .for _y := 0, _y < 21, _y += 1
_row    := 0
        .for _x := 0, _x < 24, _x += 1
        .if (_x * 2 - 23) ** 2 + 4 * (_y - 10) ** 2 < 440
_row    := _row | (1 << (23 - _x))
        .endif
        .endfor
        .byte   _row >> 16, (_row >> 8) & 255, _row & 255
        .endfor
        .byte   0

Title:  .null   "Multiplex"
Help1:  .null   "32 sprites : 8, moved down 4 times"
Help2:  .null   "The border shows each raster interrupt"

;
;       This frame's positions, worked out by Positions, copied by the interrupts.
;
SpriteX:.fill   32
SpriteY:.fill   32
SpriteMSB:
        .fill   BANDS
