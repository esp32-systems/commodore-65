; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      c65.asm
;       Purpose :   Common code for the demos : start up, text, keys, DMA and timing.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Each demo includes this first. It does three things :
;
;       1.  It makes the program loadable and runnable from BASIC. A program on disk loads
;           at $2001 (where BASIC 10 keeps its programs), and starts with one BASIC line,
;           10 BANK 0 : SYS 8xxx, so that RUN starts the machine code that follows.
;
;           BANK 0 matters : SYS calls an address in the 64K "bank" BANK chose, and BASIC's
;           own (BANK 128) has ROM at $2000-$7FFF, not this program. BANK 0 is the first 64K
;           of RAM.
;
;       2.  It takes the machine over, so the demo has it to itself (and never goes back to
;           BASIC : reset to leave) :
;
;           -   MAP off : the CPU sees the first 64K of RAM, with the I/O chips at $D000
;               and no ROM at all. (The Kernal, BASIC and the screen editor are gone : see
;               helloworld.asm for a program that uses them.)
;           -   The VIC-III's extra registers unlocked, the CPU at 3.5MHz.
;           -   40 column text : the screen at $0400, the colour RAM at $D800 (as a C64),
;               the C64's character set, lower case.
;           -   No interrupts : the CIAs' and the VIC's are turned off, and the IRQ and NMI
;               vectors point to routines that do nothing. A demo can set its own.
;
;       3.  It has routines the demos share : printing, clearing the screen, the keyboard,
;           waiting for a frame, DMA.
;
;       The demo itself starts at Main, with the screen clear and Z = 0.
;
;       Zero page : $02-$0F is used here, $10-$7F is the demo's. (With MAP off, the zero
;       page is RAM at $0000. The 4510 can move it - the B register - but it is left at 0.)
;
;       A note on the 4510 (the C65's CPU) : it is a 65CE02, a 6502 with some extra :
;
;           Z       a third index register. (zp),Y has a twin, (zp),Z : with Z = 0, it is
;                   the "(zp)" that the 6502 lacks. Here, Z is always 0, so (zp),z can be
;                   used to read and write through a pointer without touching Y.
;           INW/DEW increment or decrement a 16 bit value in zero page.
;           BRA     branch always.
;           PHX/PHY/PLX/PLY, TSB/TRB, ASR (arithmetic shift right), NEG (negate A).
;           MAP     maps memory into the CPU's 64K (see Start, and helloworld.asm).
;
; *******************************************************************************************
; *******************************************************************************************

        .cpu    "4510"                              ; 64tass : allow the 4510's instructions

; *******************************************************************************************
;
;                                   Addresses and colours
;
; *******************************************************************************************

SCREEN      = $0400                                 ; 40 column text : 1000 screen codes
COLOURRAM   = $D800                                 ; and their colours (bits 0-3)

VIC         = $D000                                 ; The VIC-III : $D000-$D07F
SID0        = $D400                                 ; The right SID (voices 1-3)
SID1        = $D440                                 ; The left SID (voices 4-6)
CIA1        = $DC00                                 ; Keyboard and joysticks
CIA2        = $DD00                                 ; Serial bus, and the VIC's 16K bank
DMA         = $D700                                 ; The DMA controller (F018)

BLACK       = 0                                     ; The C64's 16 colours : the first 16
WHITE       = 1                                     ; entries of the VIC-III's palette.
RED         = 2
CYAN        = 3
PURPLE      = 4
GREEN       = 5
BLUE        = 6
YELLOW      = 7
ORANGE      = 8
BROWN       = 9
PINK        = 10
DARKGREY    = 11
GREY        = 12
LIGHTGREEN  = 13
LIGHTBLUE   = 14
LIGHTGREY   = 15

; *******************************************************************************************
;
;                                       Zero page
;
; *******************************************************************************************

cursor      = $02                                   ; Where the next character goes, on the
colourPtr   = $04                                   ; screen and in the colour RAM (2 bytes)
textColour  = $06                                   ; Its colour
source      = $07                                   ; The text being printed (2 bytes)
temp        = $09                                   ; Workspace (2 bytes)
frameCount  = $0B                                   ; Frames, counted by WaitFrame

; *******************************************************************************************
;
;                               The BASIC line : 10 BANK 0:SYS Start
;
;       A BASIC line in memory is : the address of the next line (2 bytes), its number (2
;       bytes), the line itself, with keywords as tokens, then a zero. A "next line" of 0
;       ends the program. BANK is a two byte token ($FE,$02), SYS one ($9E). The address
;       is in decimal, as typed.
;
; *******************************************************************************************

        * = $2001
        .word   (+),10                              ; Next line, line 10
        .null   $FE,$02,"0:",$9E,format("%d",Start) ; BANK 0 : SYS Start
+       .word   0                                   ; No more lines

; *******************************************************************************************
;
;                                       Start up
;
; *******************************************************************************************

Start:
        sei                                         ; No interrupts while this is done.

        ;
        ;       MAP : A, X are the lower 32K's mapping, Y, Z the upper 32K's. All zero : no
        ;       blocks mapped, so the CPU sees the first 64K of memory unchanged. EOM ends
        ;       the MAP (interrupts are held off until it), and is NOP otherwise.
        ;
        lda     #0
        tax
        tay
        taz
        map
        eom

        ;
        ;       The stack : the 65CE02's can be 16 bit (and BASIC's is). SEE makes it 8 bit,
        ;       the 6502's, at $0100-$01FF : the stack's page (SPH, set by TYS) is 1.
        ;
        see
        ldy     #1
        tys
        ldx     #$FF
        txs

        ;
        ;       $01 is the 6510's port, as on a C64 : $35 is RAM everywhere, but the I/O at
        ;       $D000-$DFFF. (With MAP off, there is no ROM there anyway.)
        ;
        lda     #$35
        sta     $01

        ;
        ;       The VIC-III starts as a VIC-II : its own registers ($D030 on) are locked.
        ;       Writing $A5 then $96 to $D02F (the "KEY" register) unlocks them.
        ;
        lda     #$A5
        sta     VIC+$2F
        lda     #$96
        sta     VIC+$2F

        lda     #0                                  ; $D030 : no ROMs mapped in by the VIC,
        sta     VIC+$30                             ; the C64's character set and colours.
        lda     #$40                                ; $D031 : bit 6, the CPU at 3.5MHz ; 40
        sta     VIC+$31                             ; columns, text, 200 lines.

        ;
        ;       Interrupts : writing $7F to a CIA's $0D turns all its interrupts off ;
        ;       reading it clears any waiting. The VIC's : $D01A is which are on (none),
        ;       $D019 those that have happened (writing 1s clears them).
        ;
        lda     #$7F
        sta     CIA1+$0D
        sta     CIA2+$0D
        lda     CIA1+$0D
        lda     CIA2+$0D
        lda     #0
        sta     VIC+$1A
        lda     #$FF
        sta     VIC+$19

        ;
        ;       With no ROM, the CPU takes its vectors from RAM : $FFFA the NMI (RESTORE),
        ;       $FFFE the IRQ. Both go to a routine that does nothing.
        ;
        lda     #<NullInterrupt
        sta     $FFFE
        sta     $FFFA
        lda     #>NullInterrupt
        sta     $FFFF
        sta     $FFFB

        ;
        ;       The VIC sees 16K at a time : CIA2 port A bits 0-1, inverted, choose which.
        ;       3 is bank 0, $0000-$3FFF, where the screen is.
        ;
        lda     #3
        sta     CIA2+2                              ; (Bits 0-1 outputs.)
        sta     CIA2

        ;
        ;       The keyboard (see ScanKeyboard) : CIA1 port A selects rows (outputs), port B
        ;       reads columns (inputs).
        ;
        lda     #$FF
        sta     CIA1+2
        lda     #0
        sta     CIA1+3

        ;
        ;       The screen. $D018 : bits 4-7 the screen's 1K block in the bank ($0400 is 1),
        ;       bits 1-3 the character set's 2K block (3 : the lower case set at $1800, which
        ;       the VIC sees as the character ROM).
        ;
        lda     #$16
        sta     VIC+$18
        lda     #$1B                                ; $D011 : text, screen on, 25 rows,
        sta     VIC+$11                             ; scrolled by 3 (as normal).
        lda     #$08                                ; $D016 : 40 columns, not multicolour.
        sta     VIC+$16
        lda     #0                                  ; $D015 : no sprites.
        sta     VIC+$15
        lda     #BLACK                              ; Border and background.
        sta     VIC+$20
        sta     VIC+$21

        ldz     #0                                  ; Z is always 0 : (zp),z is (zp)
        lda     #LIGHTGREY
        jsr     ClearScreen
        jmp     Main                                ; The demo.

;
;       An interrupt that does nothing, but tells the VIC its interrupt has been seen
;       (else a raster interrupt would happen again at once).
;
NullInterrupt:
        pha
        lda     #$FF
        sta     VIC+$19
        pla
        rti

; *******************************************************************************************
;
;                                           Text
;
;       The screen is 25 rows of 40 screen codes, from SCREEN, each with a colour in the
;       colour RAM at the same offset from COLOURRAM. Screen codes aren't PETSCII : with
;       .enc "screen", 64tass turns "a" into 1, "A" into $41 (in the lower case set, a
;       capital A) and so on. Bit 7 set is the character reversed.
;
; *******************************************************************************************

;
;       Print text : #print x,y,colour,label. The text is at label, ended with a zero
;       (.null "text").
;
print   .macro
        lda     #<(SCREEN + \2 * 40 + \1)           ; The screen address : row * 40 + column
        ldx     #>(SCREEN + \2 * 40 + \1)
        ldy     #\3
        jsr     SetCursor
        lda     #<\4
        ldx     #>\4
        jsr     PrintString
        .endm

;
;       Move the cursor : #at x,y,colour. Then PrintString, PrintCharacter, PrintHex and
;       PrintDecimal print from there.
;
at      .macro
        lda     #<(SCREEN + \2 * 40 + \1)
        ldx     #>(SCREEN + \2 * 40 + \1)
        ldy     #\3
        jsr     SetCursor
        .endm

;
;       Set the cursor to the screen address in XA, the colour to Y. The colour RAM
;       address is the screen address + (COLOURRAM - SCREEN) : the low bytes are the same,
;       as both start on a page boundary.
;
SetCursor:
        sta     cursor
        stx     cursor+1
        sty     textColour
        clc
        sta     colourPtr
        txa
        adc     #>(COLOURRAM - SCREEN)
        sta     colourPtr+1
        rts

;
;       Print the text at XA, ended with a zero.
;
PrintString:
        sta     source
        stx     source+1
_PSLoop:
        lda     (source),z                          ; The next character (Z is 0),
        beq     _PSExit                             ; a zero ends it.
        jsr     PrintCharacter
        inw     source                              ; (INW : 16 bit increment.)
        bra     _PSLoop
_PSExit:
        rts

;
;       Print a character (a screen code) at the cursor, in textColour, and move on. A is
;       kept. (No wrapping, no scrolling : the cursor just moves on through memory.)
;
PrintCharacter:
        sta     (cursor),z                          ; The character,
        pha
        lda     textColour                          ; its colour.
        sta     (colourPtr),z
        pla
        inw     cursor
        inw     colourPtr
        rts

;
;       Print A as 2 hex digits.
;
PrintHex:
        pha
        lsr     a                                   ; The top nibble first,
        lsr     a
        lsr     a
        lsr     a
        jsr     _PHDigit
        pla                                         ; then the bottom.
        and     #15
_PHDigit:
        cmp     #10                                 ; 0-9 : '0'-'9'. 10-15 : 'A'-'F', 7 on
        bcc     +                                   ; from where '9' + 1 is.
        adc     #6                                  ; (Carry is set : 7.)
+       adc     #'0'
        jmp     PrintCharacter

;
;       Print A as a decimal number, 0-255, 3 digits (leading zeros too).
;
PrintDecimal:
        ldx     #'0'-1                              ; Hundreds : count how many 100s can be
-       inx                                         ; taken away.
        sec
        sbc     #100
        bcs     -
        adc     #100                                ; (One too many : put it back.)
        pha
        txa
        jsr     PrintCharacter
        pla
        ldx     #'0'-1                              ; Tens, the same.
-       inx
        sec
        sbc     #10
        bcs     -
        adc     #10+'0'                             ; Units : what is left, as a digit.
        pha
        txa
        jsr     PrintCharacter
        pla
        jmp     PrintCharacter

;
;       Clear the text screen, with the colour A : spaces in the screen, A in the colour
;       RAM. Done by two DMA fills (see RunDMA), one after the other.
;
ClearScreen:
        sta     _CSColour                           ; The colour, into the second job.
        lda     #<_CSJobs
        ldx     #>_CSJobs
        jmp     RunDMA

;
;       A DMA job (the F018B's, 12 bytes : blitter.asm has more) :
;
;           command     bits 0-1 : 0 copy, 3 fill. Bit 2 : another job follows.
;           count       bytes (2 bytes)
;           source      address (3 bytes : bits 0-15, then 16-19). For a fill, its low
;                       byte is the fill value.
;           destination address (3 bytes)
;           sub command (unused here), modulo (2 bytes, unused here)
;
_CSJobs:
        .byte   $07                                 ; Fill, another job follows
        .word   1000                                ; 1000 bytes
        .byte   ' ',0,0                             ; of spaces
        .word   SCREEN                              ; to the screen,
        .byte   0,0                                 ; bank 0. (Sub command.)
        .word   0                                   ; (Modulo.)

        .byte   $03                                 ; Fill, the last job
        .word   1000                                ; 1000 bytes
_CSColour:
        .byte   0,0,0                               ; of the colour
        .word   $F800                               ; to the colour RAM. It is at $1F800 :
        .byte   1,0                                 ; $D800 is a window onto it.
        .word   0

; *******************************************************************************************
;
;                                           Sprites
;
;       A sprite is 24 x 21 pixels : 3 bytes a line, 63 bytes, padded to 64. Sprite n's
;       data is at (the byte at SCREEN + $3F8 + n) * 64, in the VIC's 16K bank.
;
; *******************************************************************************************

;
;       A sprite (64 bytes) : a filled circle, radius r (up to 11) : Label: #circle r
;       64tass works the bits out as it assembles.
;
circle  .macro
        .for _y := 0, _y < 21, _y += 1              ; Each line,
_row    := 0
        .for _x := 0, _x < 24, _x += 1              ; each pixel : set if it is inside.
        .if (_x - 11.5) ** 2 + (_y - 10) ** 2 < \1 ** 2
_row    := _row | (1 << (23 - _x))
        .endif
        .endfor
        .byte   _row >> 16, (_row >> 8) & 255, _row & 255
        .endfor
        .byte   0                                   ; (The 64th byte.)
        .endm

; *******************************************************************************************
;
;                                           DMA
;
;       The DMA controller copies or fills memory, anywhere in the 1M address space, far
;       faster than the CPU could. It is given the address of a list of jobs (see
;       _CSJobs) : writing the low byte of that address, last, starts it, and the CPU
;       stops until it has finished.
;
; *******************************************************************************************

;
;       Run the DMA job list at XA (in bank 0).
;
RunDMA:
        ldy     #0
        sty     DMA+2                               ; $D702 : the list's bank (bits 16-19)
        stx     DMA+1                               ; $D701 : bits 8-15
        sta     DMA                                 ; $D700 : bits 0-7. This starts it.
        rts

;
;       Fill memory : #fill address(20 bit),count,byte
;
fill    .macro
        .block                                      ; (So _job and _done are local.)
        lda     #<_job
        ldx     #>_job
        jsr     RunDMA
        bra     _done                               ; Over the job.
_job:   .byte   $03                                 ; Fill
        .word   \2                                  ; count
        .byte   \3,0,0                              ; the byte
        .word   (\1) & $FFFF                        ; the address,
        .byte   (\1) >> 16,0                        ; its bank
        .word   0
_done:
        .bend
        .endm

; *******************************************************************************************
;
;                                       Timing and keys
;
; *******************************************************************************************

;
;       Wait for the end of the frame, and count it. The VIC draws 50 or 60 frames a
;       second ; the raster line it is on is $D012, with bit 8 in $D011 bit 7. Line 251 is
;       just below the text, in the border : a good time to change things on the screen.
;       Calling this once a loop keeps a demo at one loop per frame.
;
WaitFrame:
-       lda     VIC+$12                             ; Out of line 251 first, in case it is
        cmp     #251                                ; there already (else a fast loop would
        beq     -                                   ; count it twice).
-       lda     VIC+$12                             ; Then wait for it.
        cmp     #251
        bne     -
        bit     VIC+$11                             ; (Not line 507 : bit 8 must be 0.)
        bmi     -
        inc     frameCount
        rts

;
;       Read the keyboard into KeyMatrix : 9 bytes, a bit clear for a key that is down.
;
;       The keys are wired in a grid, 8 rows by 8 columns (as a C64). Writing a byte to
;       CIA1 port A with one bit clear selects that row ; port B then reads its columns,
;       a bit clear for each key in that row that is down. The C65's extra keys (ESC, TAB,
;       ALT, HELP, NO SCROLL, F9-F13) are a ninth row, selected by bit 1 of $D607 instead.
;       The keys are listed in keyboard.asm.
;
;       (The joysticks are wired across the same lines : see joystick.asm.)
;
ScanKeyboard:
        ldx     #0                                  ; Row 0 first
        lda     #$FE                                ; Bit 0 low : row 0
-       sta     CIA1                                ; Select a row,
        pha
        lda     CIA1+1                              ; read its columns.
        sta     KeyMatrix,x
        pla
        sec                                         ; Move the 0 left : the next row.
        rol     a
        inx
        cpx     #8
        bne     -
        lda     #$FF                                ; The C65's own keys : no C64 row,
        sta     CIA1
        lda     #$FD                                ; but $D607 bit 1 low.
        sta     $D607
        lda     CIA1+1
        sta     KeyMatrix+8
        lda     #$FF                                ; (And deselect it.)
        sta     $D607
        rts

KeyMatrix:
        .fill   9,$FF

;
;       Is a key down : #keydown $RC (row R, column C : as in keyboard.asm). Z is clear
;       (BNE) if it is, set (BEQ) if it is not. Call ScanKeyboard first.
;
keydown .macro
        lda     KeyMatrix + (\1 >> 4)               ; The row,
        eor     #$FF                                ; 1 now means down,
        and     #1 << (\1 & 7)                      ; the column.
        .endm

;
;       Wait for SPACE (row 7, column 4) to be pressed, and let go.
;
WaitSpace:
        jsr     WaitFrame                           ; Until it is down,
        jsr     ScanKeyboard
        #keydown $74
        beq     WaitSpace
-       jsr     WaitFrame                           ; then until it is up.
        jsr     ScanKeyboard
        #keydown $74
        bne     -
        rts

;
;       Is SPACE down : Z clear if it is (and wait for it to be let go). Doesn't wait if
;       it isn't.
;
SpacePressed:
        jsr     ScanKeyboard
        #keydown $74
        beq     +
-       jsr     WaitFrame
        jsr     ScanKeyboard
        #keydown $74
        bne     -
        lda     #1                                  ; (Z clear.)
+       rts
