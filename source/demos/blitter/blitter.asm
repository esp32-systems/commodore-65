; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      blitter.asm
;       Purpose :   The blitter : the DMA controller's fills and copies.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       The C65's "blitter" is its DMA controller (the F018, "DMAgic") : it fills and
;       copies memory, a byte a cycle or so, while the CPU waits. Here, each frame :
;
;           Rows 3-12   colour bars : 10 fills of the colour RAM, a row each, in one list
;                       of jobs (chained), moving down the colours each frame.
;           Row 14      a scrolling message : the row copied one character left (a copy
;                       forward), and the next character put at its end.
;           Rows 16-20  rain : the rows copied one row down (a copy backward, as they
;                       overlap), and a new row of drops put at the top. The colours stay,
;                       so the drops fade as they fall.
;           A window    16 x 5, moving over the colour bars : rectangles, by modulo
;                       addressing (below). A fill puts back the bars where it was, a copy
;                       puts its characters where it is now, and another its colours.
;
;       and at the start, it times a fill of 1000 bytes, by the DMA controller and by the
;       CPU, in raster lines (each 64 microseconds). (The emulator's DMA timing is
;       approximate, about a byte a cycle : documents/limits.md.)
;
;       Starting a job
;       --------------
;
;       The jobs are in memory, as a list. Writing the list's address to $D702 (bits 16-19),
;       $D701 (bits 8-15), then $D700 (bits 0-7) starts it : the CPU stops until the
;       controller has done the list (see RunDMA in c65.asm).
;
;       A job
;       -----
;
;       The F018B's (the C65's last ROMs use it) is 12 bytes :
;
;           +0      command     bits 0-1 : 0 copy, 3 fill (1 mix, 2 swap)
;                               bit 2 : another job follows ("chained")
;                               bit 4 : the source goes backwards (down in memory)
;                               bit 5 : the destination goes backwards
;           +1      count       bytes (2 bytes : 0 is 65536)
;           +3      source      address (3 bytes : bits 0-15, then 16-22). For a fill, its
;                               low byte is the byte to fill with.
;           +6      destination address (3 bytes)
;           +9      sub command bit 0 : the source is in modulo mode (rectangles)
;                               bit 1 : the source stays at one address ("hold")
;                               bit 2 : the destination is in modulo mode
;                               bit 3 : the destination stays at one address
;           +10     modulo      (2 bytes : the step between rows, in modulo mode)
;
;       The addresses are physical : the 1MB (or 8MB) of memory, not what the CPU sees.
;       The screen at $0400 is $00400 ; the colour RAM, which the CPU sees at $D800, is
;       $1F800. Bit 23 set is the I/O registers, $D000-$DFFF.
;
;       Copies that overlap
;       -------------------
;
;       A copy goes a byte at a time. Copying up in memory (to a higher address) over the
;       source would copy bytes it has already written : again and again. So a copy up
;       starts at the end, and goes backwards (bits 4 and 5). A copy down goes forwards.
;
;       Rectangles : modulo addressing
;       ------------------------------
;
;       A rectangle on the screen is rows of bytes with gaps between them : a job in modulo
;       mode does it in one go. The count is then two bytes : columns (the low byte, the
;       width) and rows (the high byte, the height), 0 being 256. A side in modulo mode
;       (sub command bit 0 for the source, bit 2 the destination) steps by 1 along a row ;
;       from the last byte of a row to the first of the next, it steps by the modulo
;       instead. So a rectangle C wide on a screen W wide has a modulo of W - C + 1 (as the
;       C65 specification's example has) : here 40 - 16 + 1 = 25. The other side can be
;       linear, a byte after a byte : the window's picture is 80 bytes, one after another.
;
;       (The MEGA65 ignores modulo mode : on one, this window would be drawn as 80 bytes in
;       a line.)
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

BARTOP      = 3                                     ; The colour bars' rows,
BARS        = 10
SCROLLROW   = 14                                    ; the message's,
RAINTOP     = 16                                    ; the rain's.
RAINROWS    = 5

phase       = $10                                   ; The colour bars' first colour
message     = $11                                   ; The next character of the message (2)
seed        = $13                                   ; Random numbers (2 bytes)
start       = $15                                   ; Timing : the line it started on
fineScroll  = $16                                   ; Frames to the next scroll
windowX     = $17                                   ; The window : where it is,
windowY     = $18
windowDX    = $19                                   ; and which way it is going (1 or -1).
windowDY    = $1A

WINDOWW     = 16                                    ; Its size,
WINDOWH     = 5
WINDOWSIZE  = WINDOWW + WINDOWH * 256               ; as a modulo job's count,
WINDOWMOD   = 40 - WINDOWW + 1                      ; and the step from row to row.
MODULO      = 4                                     ; Sub command : destination modulo

COLOURRAM_PHYSICAL = $1F800                         ; The colour RAM, as the DMA sees it.

        .enc    "screen"

;
;       A DMA job : #job command, count, source, destination, sub command [,modulo]. The
;       addresses are physical (20 bits or more) ; for a fill, the source is the byte.
;
job     .macro command,count,source,target,subcommand,modulo=0
        .byte   \1                                  ; Command
        .word   \2                                  ; Count
        .word   (\3) & $FFFF                        ; Source,
        .byte   (\3) >> 16                          ; its bank
        .word   (\4) & $FFFF                        ; Destination,
        .byte   (\4) >> 16                          ; its bank
        .byte   \5                                  ; Sub command
        .word   \6                                  ; Modulo
        .endm

FILL        = 3
COPY        = 0
CHAIN       = 4                                     ; (Another job follows.)
BACKWARDS   = $30                                   ; (Source and destination.)

Main:
        #print  6,0,WHITE,Title
        #print  0,1,GREY,Help

        ;
        ;       Colour bars : a block of solid characters (reversed spaces). One fill.
        ;
        lda     #<FillBars
        ldx     #>FillBars
        jsr     RunDMA

        ;
        ;       The rain's colours : white at the top to dark grey, a fill a row, chained.
        ;
        lda     #<RainColours
        ldx     #>RainColours
        jsr     RunDMA

        ;
        ;       The message's row : yellow. (#fill is a fill job, from c65.asm.)
        ;
        #fill   COLOURRAM_PHYSICAL + SCROLLROW * 40,40,YELLOW

        lda     #<Message
        sta     message
        lda     #>Message
        sta     message+1
        lda     #$E1
        sta     seed
        sta     seed+1
        lda     #0
        sta     phase
        sta     fineScroll
        lda     #3                                  ; The window : at 3,BARTOP+2, going
        sta     windowX                             ; right and down.
        lda     #BARTOP+2
        sta     windowY
        lda     #1
        sta     windowDX
        sta     windowDY
        jsr     WindowAddress                       ; (Where it starts : the first erase.)

        jsr     Timing

Loop:
        jsr     WaitFrame
        jsr     Bars                                ; (Before the window : they set the
        jsr     Window                              ; bars' colours, the window its own.)
        jsr     Scroll
        jsr     Rain
        jmp     Loop

; *******************************************************************************************
;
;           The colour bars : set each row's fill colour, in the list, and run it.
;
; *******************************************************************************************

Bars:
        inc     phase                               ; Down a colour every 4 frames.
        lda     phase
        lsr     a
        lsr     a
        sta     temp
        ldx     #0                                  ; X : the job's offset in the list
        ldy     #0                                  ; Y : the row
-       tya                                         ; The row's colour : Rainbow[row -
        sec                                         ; phase / 4], mod 16.
        sbc     temp
        and     #15
        phy
        tay
        lda     Rainbow,y
        ply
        sta     BarJobs+3,x                         ; The fill byte : the source's low byte.
        txa                                         ; The next job : 12 on.
        clc
        adc     #12
        tax
        iny
        cpy     #BARS
        bne     -
        lda     #<BarJobs
        ldx     #>BarJobs
        jmp     RunDMA

; *******************************************************************************************
;
;           The window : every 2 frames, move it a character, bouncing off the edges of the
;           bars. Each frame, one list of jobs : the bars put back where it was (a fill),
;           its characters and its colours where it is (copies). The fill and copies are
;           rectangles : the screen side is in modulo mode.
;
; *******************************************************************************************

Window:
        lda     WindowDraw+6                        ; Where it was : the bars go back there.
        sta     WindowErase+6
        lda     WindowDraw+7
        sta     WindowErase+7
        lda     fineScroll                          ; Move it every other frame.
        and     #1
        bne     _Draw
        clc                                         ; Across : back at either edge.
        lda     windowX
        adc     windowDX
        sta     windowX
        beq     _TurnX
        cmp     #40 - WINDOWW
        bne     +
_TurnX: lda     #0
        sec
        sbc     windowDX
        sta     windowDX
+       clc                                         ; Down, the same : inside the bars.
        lda     windowY
        adc     windowDY
        sta     windowY
        cmp     #BARTOP
        beq     _TurnY
        cmp     #BARTOP + BARS - WINDOWH
        bne     _Draw
_TurnY: lda     #0
        sec
        sbc     windowDY
        sta     windowDY
_Draw:
        jsr     WindowAddress
        lda     #<WindowJobs
        ldx     #>WindowJobs
        jmp     RunDMA

;
;       Put where the window is into its jobs : the screen address, SCREEN + Y * 40 + X,
;       and the colour RAM's, $1F800 + the same.
;
WindowAddress:
        ldy     windowY
        clc
        lda     RowLo,y
        adc     windowX
        sta     temp
        lda     RowHi,y
        adc     #0
        sta     temp+1
        clc
        lda     temp
        adc     #<SCREEN
        sta     WindowDraw+6
        lda     temp+1
        adc     #>SCREEN
        sta     WindowDraw+7
        clc
        lda     temp
        adc     #<COLOURRAM_PHYSICAL
        sta     WindowPaint+6
        lda     temp+1
        adc     #>COLOURRAM_PHYSICAL
        sta     WindowPaint+7
        rts

; *******************************************************************************************
;
;           The message : every 4 frames, copy the row left a character (39 bytes, from
;           column 1 to column 0 : down in memory, so forwards), and put the next
;           character at the end.
;
; *******************************************************************************************

Scroll:
        inc     fineScroll
        lda     fineScroll
        and     #3
        bne     _Done
        lda     #<ScrollJob
        ldx     #>ScrollJob
        jsr     RunDMA
        lda     (message),z                         ; The next character (Z is 0)
        bne     +
        lda     #<Message                           ; The end : from the start again.
        sta     message
        lda     #>Message
        sta     message+1
        lda     (message),z
+       sta     SCREEN + SCROLLROW * 40 + 39
        inw     message
_Done:
        rts

; *******************************************************************************************
;
;           The rain : every 2 frames, copy rows 16-19 down a row, to 17-20 : up in
;           memory, over themselves, so backwards (from the last byte). Then a new row 16 :
;           spaces, and a few drops.
;
; *******************************************************************************************

Rain:
        lda     fineScroll
        and     #1
        bne     _Done
        lda     #<RainJobs
        ldx     #>RainJobs
        jsr     RunDMA                              ; (Down a row, then row 16 cleared.)
        ldx     #4                                  ; 4 drops, where the random number says.
-       jsr     Random
        and     #63
        cmp     #40
        bcs     +                                   ; (Not on the screen : no drop.)
        tay
        lda     #"'"                                ; (A drop.)
        sta     SCREEN + RAINTOP * 40,y
+       dex
        bne     -
_Done:
        rts

;
;       A random number, in A : a 16 bit "linear feedback shift register".
;
Random:
        lsr     seed+1
        ror     seed
        bcc     +
        lda     seed+1
        eor     #$B4
        sta     seed+1
+       lda     seed
        rts

; *******************************************************************************************
;
;       Timing : fill 1000 bytes (at $4000 : out of sight) with the DMA controller, then
;       with the CPU, counting the raster lines each takes. Each starts at line 10 (so the
;       count can't pass line 255, where $D012 starts again).
;
; *******************************************************************************************

Timing:
        jsr     WaitLine10
        lda     #<TimedJob
        ldx     #>TimedJob
        jsr     RunDMA                              ; The CPU stops while it runs.
        jsr     LinesTaken
        pha
        #at     0,22,LIGHTBLUE
        lda     #<DMAText
        ldx     #>DMAText
        jsr     PrintString
        pla
        jsr     PrintDecimal
        lda     #<LinesText
        ldx     #>LinesText
        jsr     PrintString

        jsr     WaitLine10
        lda     #<$4000                             ; The CPU : a byte at a time.
        sta     temp
        lda     #>$4000
        sta     temp+1
        ldx     #>1000                              ; X : pages left, Y : bytes in the page.
        ldy     #0
        lda     #$55
-       sta     (temp),y
        iny
        cpy     #<1000                              ; (The last page : only 1000 & 255.)
        bne     +
        cpx     #0
        beq     _CPUDone
+       cpy     #0
        bne     -
        inc     temp+1
        dex
        bra     -
_CPUDone:
        jsr     LinesTaken
        pha
        #at     0,23,LIGHTBLUE
        lda     #<CPUText
        ldx     #>CPUText
        jsr     PrintString
        pla
        jsr     PrintDecimal
        lda     #<LinesText
        ldx     #>LinesText
        jmp     PrintString

;
;       Wait for line 10, and note it.
;
WaitLine10:
-       lda     VIC+$12
        cmp     #10
        bne     -
        bit     VIC+$11                             ; (Not line 266 : bit 8 must be 0.)
        bmi     -
        sta     start
        rts

;
;       A = the lines since then.
;
LinesTaken:
        lda     VIC+$12
        sec
        sbc     start
        rts

; *******************************************************************************************
;
;                                       The jobs
;
; *******************************************************************************************

FillBars:                                           ; The bars' characters : solid.
        #job    FILL,BARS*40,$A0,SCREEN+BARTOP*40,0

                                                    ; (JobRow, not _r : a _ label in a .for
                                                    ; can't be seen inside the macro.)
BarJobs:                                            ; Their colours : a fill a row, the
        .for    JobRow := 0, JobRow < BARS, JobRow += 1         ; colour set each frame. All but the
        #job    FILL | (JobRow < BARS-1 ? CHAIN : 0),40,0,COLOURRAM_PHYSICAL+(BARTOP+JobRow)*40,0
        .endfor                                     ; last have CHAIN : one list.

RainColours:
        .for    JobRow := 0, JobRow < RAINROWS, JobRow += 1
        #job    FILL | (JobRow < RAINROWS-1 ? CHAIN : 0),40,[WHITE,LIGHTGREY,GREY,DARKGREY,BLUE][JobRow],COLOURRAM_PHYSICAL+(RAINTOP+JobRow)*40,0
        .endfor

ScrollJob:                                          ; Left a character : forwards.
        #job    COPY,39,SCREEN+SCROLLROW*40+1,SCREEN+SCROLLROW*40,0

RainJobs:                                           ; Down a row : backwards, from the
        #job    COPY | BACKWARDS | CHAIN,(RAINROWS-1)*40,SCREEN+(RAINTOP+RAINROWS-1)*40-1,SCREEN+(RAINTOP+RAINROWS)*40-1,0
        #job    FILL,40,' ',SCREEN+RAINTOP*40,0     ; last byte. Then the top row cleared.

WindowJobs:                                         ; (The addresses are set by Window.)
WindowErase:                                        ; The bars back : a rectangle of solid
        #job    FILL | CHAIN,WINDOWSIZE,$A0,SCREEN,MODULO,WINDOWMOD
WindowDraw:                                         ; The picture, 80 bytes in a line, to a
        #job    COPY | CHAIN,WINDOWSIZE,WindowText,SCREEN,MODULO,WINDOWMOD
WindowPaint:                                        ; rectangle ; and its colours.
        #job    COPY,WINDOWSIZE,WindowColours,COLOURRAM_PHYSICAL,MODULO,WINDOWMOD

TimedJob:
        #job    FILL,1000,$AA,$4000,0

RowLo:  .byte   <(range(25) * 40)                   ; Each row's offset on the screen.
RowHi:  .byte   >(range(25) * 40)

WindowText:                                         ; The window : 16 x 5, a row after a row,
        .byte   $70                                 ; framed by the character set's line
        .fill   14,$40
        .byte   $6E
        .byte   $5D                                 ; graphics ($40 across, $5D down, the
        .text   " DMA modulo : "                    ; corners $70 $6E $6D $7D).
        .byte   $5D,$5D
        .text   " a rectangle  "
        .byte   $5D,$5D
        .text   " in one job   "
        .byte   $5D
        .byte   $6D
        .fill   14,$40
        .byte   $7D
WindowColours:                                      ; Its colours : the border cyan, the
        .for    _y := 0, _y < WINDOWH, _y += 1      ; inside white.
        .for    _x := 0, _x < WINDOWW, _x += 1
        .byte   (_y == 0 || _y == WINDOWH-1 || _x == 0 || _x == WINDOWW-1) ? CYAN : WHITE
        .endfor
        .endfor

Rainbow:.byte   RED,ORANGE,YELLOW,LIGHTGREEN,GREEN,CYAN,LIGHTBLUE,BLUE
        .byte   PURPLE,PINK,RED,ORANGE,YELLOW,LIGHTGREEN,CYAN,LIGHTBLUE

Title:  .null   "Blitter : the DMA controller"
Help:   .null   "Fills, chains, modulo, copies both ways"
DMAText:.null   "DMA fill, 1000 bytes : "
CPUText:.null   "CPU fill, 1000 bytes : "
LinesText:
        .null   " lines"
Message:.null   "The DMA controller copies and fills memory while the CPU waits : this row is copied one character left, the rain one row down, and the colour bars are ten fills.         "
