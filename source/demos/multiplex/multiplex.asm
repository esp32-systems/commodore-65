; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      multiplex.asm
;       Purpose :   24 balls from 8 sprites, by raster interrupts.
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
;       Here there are 3 bands of 8 balls, 24 in all, each ball bouncing round its band
;       like the ball in Pong. The VIC interrupts the CPU at 3 lines (the raster
;       interrupt), each just below a band and above the next ; the interrupt routine
;       copies the next band's 25 values (X, Y and colour for 8 sprites, and the X bit 8s)
;       into the sprite registers.
;
;           line 20     load band 0         (its balls' tops are at lines 50-92 : they
;           line 114    load band 1         116-158              are 21 lines high, so
;           line 180    load band 2         182-224              the last line of a band
;                                                                is 62 below its top)
;
;       An interrupt must come after the band above has been drawn, and before the band
;       it loads starts : so a ball can't go lower in its band than 42 lines (63 lines,
;       with its height), leaving 2 lines for the interrupt. (BANDS can be changed : the
;       rest follows, as long as BANDDROP leaves those lines.)
;
;       The main program moves all 24, once a frame : each has a position and a speed,
;       across and down ; at the screen's sides, or the top or bottom of its band, it
;       turns round. The interrupts only copy where they are.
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
msb         = $13                                   ; Building a band's X bit 8s

BANDS       = 3
BALLS       = BANDS * 8
BANDTOP     = 50                                    ; The first band's top line,
BANDGAP     = 200 / BANDS                           ; the lines from band to band (66),
BANDDROP    = BANDGAP - 21 - 3                      ; and how far down its band a ball goes.
LEFT        = 24                                    ; The screen's edges, for a sprite's X :
RIGHT       = 320                                   ; 24 to 343, less its width.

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
        jsr     Move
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

        inx                                         ; The next band (0 after the last),
        cpx     #BANDS
        bcc     +
        ldx     #0
+       stx     band
        lda     IrqLine,x                           ; and the line its interrupt is at.
        sta     VIC+$12

        dec     VIC+$20                             ; The border back.
        ply
        plx
        pla
        rti

; *******************************************************************************************
;
;           Move : each ball on by its speed ; turned round at an edge, as a Pong ball.
;
;       X is 16 bits (XLo, XHi), the speeds are signed bytes.
;
; *******************************************************************************************

Move:
        ldx     #BALLS-1
_Ball:
        ;
        ;       Across : X += DX, the speed sign extended to 16 bits.
        ;
        lda     DX,x
        sta     temp
        lda     #0
        bit     temp
        bpl     +
        lda     #$FF
+       sta     temp+1
        clc
        lda     XLo,x
        adc     temp
        sta     XLo,x
        lda     XHi,x
        adc     temp+1
        sta     XHi,x
        lda     DX,x                                ; Going left : past the left edge ?
        bpl     _Right
        sec
        lda     XLo,x
        sbc     #<LEFT
        lda     XHi,x
        sbc     #>LEFT
        bcs     _Down                               ; (No.)
        lda     #<LEFT                              ; Yes : at the edge, turned round.
        sta     XLo,x
        lda     #>LEFT
        sta     XHi,x
        bra     _TurnX
_Right:                                             ; Going right : past the right edge ?
        sec
        lda     #<RIGHT
        sbc     XLo,x
        lda     #>RIGHT
        sbc     XHi,x
        bcs     _Down                               ; (No.)
        lda     #<RIGHT
        sta     XLo,x
        lda     #>RIGHT
        sta     XHi,x
_TurnX: lda     DX,x                                ; DX = -DX
        neg     a
        sta     DX,x
        ;
        ;       Down : Y += DY, inside its band, Top to Top + BANDDROP.
        ;
_Down:
        txa                                         ; Y : its band (s / 8).
        lsr     a
        lsr     a
        lsr     a
        tay
        clc
        lda     YPos,x
        adc     DY,x
        sta     YPos,x
        cmp     BandTop,y                           ; Above the top ?
        bcs     +
        lda     BandTop,y
        bra     _TurnY
+       cmp     BandBottom,y                        ; Below the bottom ?
        bcc     _Next
        beq     _Next
        lda     BandBottom,y
_TurnY: sta     YPos,x
        lda     DY,x                                ; DY = -DY
        neg     a
        sta     DY,x
_Next:
        dex
        bpl     _Ball
        rts

; *******************************************************************************************
;
;           Positions : where all 24 are, into SpriteX/Y and SpriteMSB, for the interrupts.
;
;       Sprite s (0-23) is number s & 7 of band s / 8. The VIC wants X's bit 8 in $D010,
;       a bit a sprite : so each band's 8 are put together into SpriteMSB.
;
; *******************************************************************************************

Positions:
        ldx     #BALLS-1                            ; Last first : so a band's sprite 0 is
_Sprite:                                            ; done last, its X bit 8 in bit 0.
        lda     XLo,x
        sta     SpriteX,x
        lda     XHi,x
        lsr     a                                   ; Bit 8 into carry, and into msb.
        rol     msb
        lda     YPos,x
        sta     SpriteY,x
        txa                                         ; The band's first sprite (s & 7 = 0) :
        and     #7                                  ; its 8 X bit 8s are done.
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

IrqLine:.byte   20                                  ; Where each band is loaded : band 0
        .for    _b := 1, _b < BANDS, _b += 1        ; in the top border, the others 2 lines
        .byte   BANDTOP + _b * BANDGAP - 2          ; above their tops,
        .endfor
BandFirst:
        .byte   range(BANDS) * 8                    ; its first sprite,
BandTop:                                            ; and how high and low its balls go.
        .byte   BANDTOP + range(BANDS) * BANDGAP
BandBottom:
        .byte   BANDTOP + range(BANDS) * BANDGAP + BANDDROP

;
;       Where the balls start, and their speeds, across (2 to 4 a frame, signed) and down
;       (1 or 2) : different for each, so they spread out. These change as they move.
;
XLo:    .byte   <(32 + range(BALLS) % 8 * 36)
XHi:    .byte   >(32 + range(BALLS) % 8 * 36)
YPos:
        .for    _s := 0, _s < BALLS, _s += 1
        .byte   BANDTOP + (_s / 8) * BANDGAP + (_s * 7) % BANDDROP
        .endfor
DX:
        .for    _s := 0, _s < BALLS, _s += 1
        .char   [2,-3,4,-2,3,-4,2,-3][(_s + _s / 8) % 8]
        .endfor
DY:
        .for    _s := 0, _s < BALLS, _s += 1
        .char   [1,-2,2,-1,-2,1,-1,2][(_s + 3 * (_s / 8)) % 8]
        .endfor

SpriteColour:                                       ; Each band in its own colours.
        .byte   RED,ORANGE,YELLOW,LIGHTGREEN,GREEN,CYAN,LIGHTBLUE,PURPLE
        .byte   PINK,RED,PINK,RED,PINK,RED,PINK,RED
        .byte   BLUE,LIGHTBLUE,CYAN,LIGHTBLUE,BLUE,LIGHTBLUE,CYAN,LIGHTBLUE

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
Help1:  .null   "24 balls : 8 sprites, moved down 3 times"
Help2:  .null   "The border shows each raster interrupt"

;
;       This frame's positions, worked out by Positions, copied by the interrupts.
;
SpriteX:.fill   BALLS
SpriteY:.fill   BALLS
SpriteMSB:
        .fill   BANDS
