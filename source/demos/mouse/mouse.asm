; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      mouse.asm
;       Purpose :   Mouse test : a 1351 in port 1.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       A 1351 mouse puts its position, mod 64, in the SID's paddle registers ($D419 X,
;       $D41A Y, in bits 1-6) : each frame, the change since the last is how far it has
;       moved (up to 31 either way). Its left button is the joystick's fire, its right
;       button up, in port 1 (CIA1 port B).
;
;       The pointer is sprite 0. The left button paints, the right button rubs out.
;
;       How the 1351 works
;       ------------------
;
;       The C64's mouse pretends to be a pair of paddles. A paddle is a knob : the SID
;       measures it, as a number 0-255, in $D419 (POT X) and $D41A (POT Y). The 1351
;       instead sends its position, counted as it moves, in bits 1-6 : 0-63, wrapping
;       round. So the mouse's position is never known, only how far it moved : the change
;       since the last read, taken mod 64, is the movement, -32 to +31. Read it at least
;       once a frame and it can't move more than that between reads.
;
;       Movement works it out : (new - old) & $7F, then sign extended (bit 6 is the sign)
;       and divided by 2 (ASR, to drop bit 0, which is noise on a real mouse).
;
;       The 1351's Y counts up as the mouse moves away (up), and the screen's Y counts
;       down, so it is negated (NEG : the 4510's negate A).
;
;       The buttons are read as a joystick (see joystick.asm) : left is fire (bit 4), right
;       is up (bit 0), in port 1 : CIA1 port B, with no keyboard row selected.
;
;       On the emulator, the board's (or PC's) mouse is the 1351, in port 1.
;
;       Positions are 2 bytes (X goes to 319), and are kept 0-319, 0-199 by Clamp. The
;       sprite is at X + 24, Y + 50 (where the VIC's sprite positions put the screen's
;       corner).
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

SPRITEDATA  = $0C00                                 ; Block 48

posX        = $10                                   ; Pointer : 0-319 (2 bytes)
posY        = $12                                   ; 0-199 (2 bytes)
oldPot      = $14                                   ; The paddles last time : X, Y
buttons     = $16                                   ; Bit 4 left, bit 0 right (1 : down)
cell        = $17                                   ; Screen address under the pointer (2 bytes)

        .enc    "screen"

Main:
        ldx     #63                                 ; The pointer
-       lda     Arrow,x
        sta     SPRITEDATA,x
        dex
        bpl     -
        lda     #SPRITEDATA / 64
        sta     SCREEN + $3F8
        lda     #WHITE
        sta     VIC+$27
        lda     #1
        sta     VIC+$15
        lda     #160                                ; In the middle
        sta     posX
        lda     #100
        sta     posY
        lda     #0
        sta     posX+1
        sta     posY+1
        lda     SID0+$19                            ; Where the mouse is now
        sta     oldPot
        lda     SID0+$1A
        sta     oldPot+1
        #print  14,0,WHITE,Title
        #print  0,2,GREY,Help1
        #print  0,3,GREY,Help2
;
;       Each frame : move the pointer, read the buttons, paint or rub out.
;
Loop:
        jsr     WaitFrame
        lda     SID0+$19                            ; X : add the change
        ldx     #0
        jsr     Movement
        ldx     #posX
        jsr     AddSigned
        lda     SID0+$1A                            ; Y : take it away (the 1351's Y is up)
        ldx     #1
        jsr     Movement
        neg     a
        ldx     #posY
        jsr     AddSigned
        ldx     #posX                               ; Keep it on the screen.
        ldy     #>319
        lda     #<319
        jsr     Clamp
        ldx     #posY
        ldy     #0
        lda     #199
        jsr     Clamp
        jsr     PlaceSprite
        lda     #$FF                                ; The buttons : no keyboard row
        sta     CIA1
        lda     CIA1+1
        eor     #$FF
        and     #$11
        sta     buttons
        jsr     ShowStatus
        jsr     FindCell                            ; Paint, or rub out : the character
                                                    ; under the pointer.
        lda     buttons
        and     #$10
        beq     +
        lda     #$A0                                ; (A reversed space : a block.)
        sta     (cell),z
        lda     cell+1
        clc
        adc     #>(COLOURRAM - SCREEN)
        sta     cell+1
        lda     frameCount                          ; In changing colours : 8-15, a new one
                                                    ; every 4 frames.
        lsr     a
        lsr     a
        and     #7
        ora     #8
        sta     (cell),z
+       lda     buttons
        and     #$01
        beq     +
        jsr     FindCell
        lda     #' '
        sta     (cell),z
+       jmp     Loop

;
;       A paddle register (A) : how far the mouse has moved on axis X since last time.
;
Movement:
        pha
        sec
        sbc     oldPot,x                            ; The change, 7 bits
        and     #$7F
        cmp     #$40                                ; Negative : sign extend.
        bcc     +
        ora     #$80
+       asr     a                                   ; (Bit 0 isn't the position.)
        sta     temp
        pla
        sta     oldPot,x
        lda     temp
        rts

;
;       Add A, signed, to the 2 byte value at zero page X.
;
AddSigned:
        ldy     #0                                  ; Its top byte
        cmp     #$80
        bcc     +
        dey
+       clc
        adc     0,x
        sta     0,x
        tya
        adc     1,x
        sta     1,x
        rts

;
;       Keep the 2 byte value at zero page X from 0 to YA.
;
Clamp:
        sta     temp
        sty     temp+1
        lda     1,x                                 ; Below 0 : 0.
        bpl     +
        lda     #0
        sta     0,x
        sta     1,x
        rts
+       lda     temp                                ; Above : the top.
        cmp     0,x
        lda     temp+1
        sbc     1,x
        bcs     +
        lda     temp
        sta     0,x
        lda     temp+1
        sta     1,x
+       rts

;
;       Put the sprite at the pointer : the display starts at X 24, Y 50.
;
PlaceSprite:
        clc
        lda     posX
        adc     #24
        sta     VIC
        lda     posX+1
        adc     #0
        sta     VIC+$10                             ; (Bit 0 : sprite 0's X bit 8.)
        lda     posY
        clc
        adc     #50
        sta     VIC+1
        rts

;
;       The screen address under the pointer, in cell : row (Y / 8) * 40 + column (X / 8).
;       The row's address is from a table (64tass makes it : range(25) is 0-24), to save
;       multiplying by 40.
;
FindCell:
        lda     posX+1                              ; Column : X / 8
        lsr     a
        lda     posX
        ror     a
        lsr     a
        lsr     a
        sta     temp
        lda     posY                                ; Row : Y / 8
        lsr     a
        lsr     a
        lsr     a
        tax
        clc
        lda     RowLo,x
        adc     temp
        sta     cell
        lda     RowHi,x
        adc     #0
        sta     cell+1
        rts

RowLo:  .byte   <(SCREEN + range(25) * 40)
RowHi:  .byte   >(SCREEN + range(25) * 40)

;
;       Show where it is, and the buttons.
;
ShowStatus:
        #at     0,24,LIGHTBLUE
        lda     #<XText
        ldx     #>XText
        jsr     PrintString
        lda     posX+1
        jsr     PrintHex
        lda     posX
        jsr     PrintHex
        lda     #<YText
        ldx     #>YText
        jsr     PrintString
        lda     posY
        jsr     PrintHex
        #at     22,24,DARKGREY                      ; The buttons, lit while down
        lda     buttons
        and     #$10
        beq     +
        lda     #WHITE
        sta     textColour
+       lda     #<LeftText
        ldx     #>LeftText
        jsr     PrintString
        lda     #DARKGREY
        sta     textColour
        lda     buttons
        and     #$01
        beq     +
        lda     #WHITE
        sta     textColour
+       lda     #<RightText
        ldx     #>RightText
        jmp     PrintString

;
;       The pointer : an arrow.
;
Arrow:
        .byte   %11000000,0,0
        .byte   %11100000,0,0
        .byte   %11110000,0,0
        .byte   %11111000,0,0
        .byte   %11111100,0,0
        .byte   %11111110,0,0
        .byte   %11111111,0,0
        .byte   %11111111,%10000000,0
        .byte   %11111100,0,0
        .byte   %11011100,0,0
        .byte   %10001110,0,0
        .byte   %00001110,0,0
        .byte   %00000111,0,0
        .fill   64 - 13 * 3,0

Title:  .null   "Mouse Test"
Help1:  .null   "A 1351 mouse in port 1. The left button"
Help2:  .null   "paints, the right button rubs out."
XText:  .null   "X $"
YText:  .null   "  Y $"
LeftText:
        .null   "LEFT "
RightText:
        .null   "RIGHT"
