; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      joystick.asm
;       Purpose :   Joystick test : both ports.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Shows the five switches of each port (up, down, left, right, fire), and moves a
;       ball (a sprite) with each : the red one by port 1, the green one by port 2. Fire
;       makes the ball white.
;
;       How joysticks are read
;       ----------------------
;
;       A C64/C65 joystick is five switches : up, down, left, right, fire. Each joins a
;       line to ground, so a switch that is closed (pushed) reads as 0. They are wired to
;       the same CIA1 lines as the keyboard :
;
;           Port 1 : CIA1 port B ($DC01), bits 0-4      (the keyboard's columns)
;           Port 2 : CIA1 port A ($DC00), bits 0-4      (the keyboard's rows)
;
;           bit 0 up, bit 1 down, bit 2 left, bit 3 right, bit 4 fire
;
;       Port 1 shares port B with the keyboard's columns, so with a keyboard row selected
;       a key could look like the joystick (and the joystick like keys : on a real C64,
;       pushing port 1 types). Writing $FF to port A first selects no row : then port B
;       is only the joystick. Port A is the keyboard's outputs, but the joystick pulls its
;       lines low too, and reading port A sees that.
;
;       Here : EOR #$FF turns "0 is pushed" into "1 is pushed", AND #$1F keeps the 5
;       switches.
;
;       On the emulator, the board's gamepads (or the PC's) are the joysticks, and the
;       keypad is port 2 (see gettingstarted.md).
;
;       Sprites
;       -------
;
;       Each ball is a sprite : 24 x 21 pixels, anywhere on the screen. A sprite has :
;
;           its data        64 bytes (here at $0C00), chosen by the byte at SCREEN+$3F8+n
;                           (the data's address / 64)
;           its position    $D000 + 2n (X, bits 0-7), $D001 + 2n (Y). X can be 0-511 :
;                           bit 8 of sprite n's X is bit n of $D010.
;           its colour      $D027 + n
;           turned on       bit n of $D015
;
;       Positions are the VIC's : the text area starts at X 24, Y 50.
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

SPRITEDATA  = $0C00                                 ; Block 48

ports       = $10                                   ; Switches on (1) : port 1, port 2
ballX       = $12                                   ; Ball positions : X (2 bytes each), Y
ballY       = $16

        .enc    "screen"

Main:
        ldx     #63                                 ; The ball : copy its 64 bytes to where
                                                    ; the VIC can see them (its 16K bank).
-       lda     Ball,x
        sta     SPRITEDATA,x
        dex
        bpl     -
        lda     #SPRITEDATA / 64                    ; Sprites 0 and 1 both use it.
        sta     SCREEN + $3F8
        sta     SCREEN + $3F9
        lda     #160                                ; Both in the middle
        sta     ballX
        lda     #200
        sta     ballX+2
        lda     #0
        sta     ballX+1
        sta     ballX+3
        lda     #140
        sta     ballY
        sta     ballY+1
        lda     #3                                  ; Sprites 0 and 1 on.
        sta     VIC+$15
        #print  12,0,WHITE,Title
        #print  0,2,GREY,Help
        #print  0,3,GREY,Help2
        #print  2,5,PINK,Port1
        #print  2,12,LIGHTGREEN,Port2
;
;       Each frame : read both ports, then for each, show its switches and move its ball.
;
Loop:
        jsr     WaitFrame
        lda     #$FF                                ; No keyboard row,
        sta     CIA1
        lda     CIA1+1                              ; port 1,
        eor     #$FF
        and     #$1F
        sta     ports
        lda     CIA1                                ; port 2.
        eor     #$FF
        and     #$1F
        sta     ports+1
        ldx     #0                                  ; Each port
_Port:
        jsr     ShowSwitches
        jsr     MoveBall
        inx
        cpx     #2
        bne     _Port
        jmp     Loop

;
;       Show port X's switches : 5 names, lit if on.
;
ShowSwitches:
        lda     ports,x
        sta     temp
        lda     RowLo,x                             ; The row
        sta     cursor
        sta     colourPtr
        lda     RowHi,x
        sta     cursor+1
        clc
        adc     #>(COLOURRAM - SCREEN)
        sta     colourPtr+1
        ldy     #0                                  ; 5 names of 7 characters
_Name:
        lsr     temp                                ; This switch (bit 0 first) into carry :
        php
        lda     #DARKGREY
        plp
        bcc     +
        lda     #WHITE
+       sta     textColour
        phy
        lda     #7                                  ; Its name : 7 characters
        sta     temp+1
        lda     NameOffset,y
        tay
_Char:
        lda     Names,y
        jsr     PrintCharacter
        iny
        dec     temp+1
        bne     _Char
        ply
        iny
        cpy     #5
        bne     _Name
        rts

NameOffset:
        .byte   0,7,14,21,28
RowLo:  .byte   <(SCREEN + 7 * 40 + 4),<(SCREEN + 14 * 40 + 4)
RowHi:  .byte   >(SCREEN + 7 * 40 + 4),>(SCREEN + 14 * 40 + 4)
Names:  .text   "UP     DOWN   LEFT   RIGHT  FIRE   "

;
;       Move port X's ball, and put its sprite there. Each switch that is on moves it 2
;       pixels that way, unless it is at the edge. ballX is 2 bytes (X goes past 255), so
;       Y = X * 2 indexes it ; ballY is 1 byte, indexed by X.
;
MoveBall:
        txa                                         ; Y : X * 2, for the 2 byte X positions
        asl     a
        tay
        lda     ports,x
        and     #1                                  ; Up
        beq     +
        lda     ballY,x
        cmp     #52
        bcc     +
        dec     ballY,x
        dec     ballY,x
+       lda     ports,x
        and     #2                                  ; Down
        beq     +
        lda     ballY,x
        cmp     #228
        bcs     +
        inc     ballY,x
        inc     ballY,x
+       lda     ports,x
        and     #4                                  ; Left
        beq     +
        lda     ballX+1,y
        bne     _Left
        lda     ballX,y
        cmp     #26
        bcc     +
_Left:  sec
        lda     ballX,y
        sbc     #2
        sta     ballX,y
        lda     ballX+1,y
        sbc     #0
        sta     ballX+1,y
+       lda     ports,x
        and     #8                                  ; Right
        beq     +
        lda     ballX+1,y
        beq     _Right
        lda     ballX,y
        cmp     #<318
        bcs     +
_Right: clc
        lda     ballX,y
        adc     #2
        sta     ballX,y
        lda     ballX+1,y
        adc     #0
        sta     ballX+1,y
+       lda     ballX,y                             ; The sprite (sprite X : $D000 + X * 2) : X,
        sta     VIC,y
        lda     ballY,x                             ; Y,
        sta     VIC+1,y
        lda     VIC+$10                             ; X's top bit : clear this sprite's bit
                                                    ; in $D010, set it again if X > 255,
        and     NotBit,x
        sta     temp
        lda     ballX+1,y
        beq     +
        lda     Bit,x
        tsb     temp
+       lda     temp
        sta     VIC+$10
        lda     BallColour,x                        ; colour : white while fire is down.
        sta     temp
        lda     ports,x
        and     #$10
        beq     +
        lda     #WHITE
        sta     temp
+       lda     temp
        sta     VIC+$27,x
        rts

Bit:    .byte   1,2
NotBit: .byte   $FE,$FD
BallColour:
        .byte   PINK,LIGHTGREEN

Ball:   #circle 10                                  ; A filled circle

Title:  .null   "Joystick Test"
Help:   .null   "Port 1 moves the red ball, port 2 the"
Help2:  .null   "green one. Fire makes it white."
Port1:  .null   "Port 1 (the second gamepad)"
Port2:  .null   "Port 2 (the first gamepad, the keypad)"
