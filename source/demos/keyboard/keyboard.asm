; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      keyboard.asm
;       Purpose :   Keyboard test : the matrix, live.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Shows the C64's 8 by 8 key matrix (CIA1), and the C65's ninth row of keys, as on
;       the chip : a key lights up while it is down. RESTORE isn't in the matrix ; it is
;       the NMI, which is counted.
;
;       How the keyboard is read
;       ------------------------
;
;       The keys aren't read one at a time : they are wired in a grid. Each key joins a
;       "row" line (CIA1 port A, $DC00) to a "column" line (CIA1 port B, $DC01). To read
;       a row, its bit in port A is made 0 (the others 1) ; then in port B, each key in
;       that row that is down pulls its column's bit to 0. ScanKeyboard (in c65.asm) does
;       this for all 8 rows, and for the C65's extra row (chosen by $D607 bit 1), leaving
;       9 bytes in KeyMatrix.
;
;       So a key is known by its row and column : $RC in these demos, as #keydown $74
;       for SPACE (row 7, column 4). The table at Names is the whole grid : row 0 is
;       DEL, RETURN, CRSR RIGHT, F7, F1, F3, F5, CRSR DOWN, in columns 0-7, and so on.
;
;       Things to notice :
;
;       -   SHIFT LOCK is the left SHIFT, held down. The cursor keys are each one key, with
;           SHIFT for up and left (CRSR UP is shown as the C64's ↑ key, a character).
;       -   Holding three keys that form three corners of a square in the grid makes the
;           fourth corner look down too ("ghosting") : the real keyboard does this.
;       -   RESTORE is wired to the CPU's NMI, not the grid : here, it counts.
;
;       What is on screen
;       -----------------
;
;       The grid, 9 rows of 8 keys, each key 4 characters wide. While a key is down, its
;       name is reversed and white ; else it is dark grey. The program redraws every key
;       every frame : simple, and fast enough.
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

namePtr     = $10                                   ; The cell's name
restores    = $12                                   ; RESTOREs seen

        .enc    "screen"

Main:
        ;
        ;       RESTORE : c65.asm pointed the NMI vector at a routine that does nothing.
        ;       Point it at CountRestore instead.
        ;
        lda     #<CountRestore                      ; RESTORE is the NMI.
        sta     $FFFA
        lda     #>CountRestore
        sta     $FFFB
        lda     #0
        sta     restores
        #print  11,0,WHITE,Title
        #print  0,2,GREY,Help1
        #print  0,3,GREY,Help2
        #print  0,23,LIGHTBLUE,RestoreText
;
;       Each frame : read the keys, then draw them all.
;
Loop:
        jsr     WaitFrame                           ; Once a frame,
        jsr     ScanKeyboard                        ; read the grid into KeyMatrix.

        ;
        ;       X is the key, 0-71 : row X / 8, column X & 7 (the same numbering as
        ;       Names, and as the tables CellLo/Hi and NameLo/Hi).
        ;
        ldx     #0                                  ; Each of the 72 keys
_Cell:
        txa                                         ; Its row's bits,
        lsr     a
        lsr     a
        lsr     a
        tay
        lda     KeyMatrix,y
        sta     temp
        txa                                         ; its own bit : temp+1 is 0 if it is down.
        and     #7
        tay
        lda     temp
        and     BitMask,y
        sta     temp+1
        lda     CellLo,x                            ; Where it goes,
        ldy     CellHi,x
        sta     cursor
        sta     colourPtr
        sty     cursor+1
        tya
        clc
        adc     #>(COLOURRAM - SCREEN)
        sta     colourPtr+1
        lda     NameLo,x                            ; and its name.
        sta     namePtr
        lda     NameHi,x
        sta     namePtr+1
        ;
        ;       Its 4 characters. Z is the key's state (Z is otherwise always 0 : it is put
        ;       back after the loop), Y the character.
        ;
        ldy     #0
_Character:
        lda     (namePtr),y
        ldz     temp+1
        bne     _Up
        ora     #$80                                ; Down : reversed, white.
        sta     (cursor),y
        lda     #WHITE
        bra     _Colour
_Up:
        sta     (cursor),y                          ; Up : dark grey.
        lda     #DARKGREY
_Colour:
        sta     (colourPtr),y
        iny
        cpy     #4
        bne     _Character
        ldz     #0                                  ; (Z back to 0.)
        inx
        cpx     #72
        bne     _Cell
        #at     21,23,WHITE                         ; RESTOREs
        lda     restores
        jsr     PrintDecimal
        jmp     Loop

;
;       The NMI : RESTORE was pressed. (An NMI can't be turned off, so it must be quick,
;       and change nothing the main program is using : INC on memory changes no register.)
;
CountRestore:
        inc     restores
        rti

;
;       Column n's bit, in a row's byte.
;
BitMask:
        .byte   1,2,4,8,16,32,64,128

;
;       Each key : 4 characters, 5 apart, on every other line from line 5. These tables
;       are worked out by 64tass : range(72) is the list 0,1,..,71, and an expression with a
;       list in it makes a list, so each .byte line here is 72 bytes. CellLo/Hi are the
;       screen address of each key, NameLo/Hi the address of its name.
;
CellLo: .byte   <(SCREEN + (5 + (range(72) >> 3) * 2) * 40 + (range(72) & 7) * 5)
CellHi: .byte   >(SCREEN + (5 + (range(72) >> 3) * 2) * 40 + (range(72) & 7) * 5)
NameLo: .byte   <(Names + range(72) * 4)
NameHi: .byte   >(Names + range(72) * 4)

;
;       The names, 4 characters each, in matrix order : 8 to a row. (Screen codes : with
;       .enc "screen", these capitals show as capitals.) LSH and RSH are the SHIFTs, CRT and
;       CDN the cursor right and down keys, C= the Commodore key, LARR the ← key, PND the
;       pound. The last row is the C65's : NO SCROLL, TAB, ALT, HELP, F9, F11, F13, ESC.
;
Names:
        .text   "DEL RET CRT F7  F1  F3  F5  CDN "         ; Row 0 (columns 0-7)
        .text   "3   W   A   4   Z   S   E   LSH "         ; Row 1
        .text   "5   R   D   6   C   F   T   X   "         ; Row 2
        .text   "7   Y   G   8   B   H   U   V   "         ; Row 3
        .text   "9   I   J   0   M   K   O   N   "         ; Row 4
        .text   "+   P   L   -   .   :   @   ,   "         ; Row 5
        .text   "PND *   ;   HOMERSH =   UP  /   "         ; Row 6
        .text   "1   LARRCTRL2   SPC C=  Q   STOP"         ; Row 7
        .text   "NSCRTAB ALT HELPF9  F11 F13 ESC "         ; Row 8 : the C65's own

Title:  .null   "C65 Keyboard Test"
Help1:  .null   "Keys light up while they are held down."
Help2:  .null   "The last row is the C65's own keys."
RestoreText:
        .null   "RESTORE (the NMI) :"
