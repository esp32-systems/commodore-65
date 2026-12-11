; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      helloworld.asm
;       Purpose :   Hello World, using the Kernal : a starting point for your own programs.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       This is the smallest useful C65 machine code program. It prints "HELLO WORLD" with
;       the Kernal's CHROUT routine (the same one as the C64's, at $FFD2), and goes back to
;       BASIC. Unlike the other demos, it doesn't take the machine over : BASIC, the screen
;       editor and the Kernal all keep working, so it can use them, and return.
;
;       To build it :       64tass -C -a --cbm-prg -o helloworld.prg helloworld.asm
;       (or make, with the Makefile here : make runtime loads and runs it too)
;
;       To run it :         DLOAD "HELLOWORLD" then RUN       (or RUN "HELLOWORLD")
;       or from the PC :    control.py load helloworld.prg ; control.py run
;
;       How it starts
;       -------------
;
;       A program on disk is a PRG file : two bytes, the address it loads at, then the
;       bytes. BASIC 10's programs start at $2001, so DLOAD (and RUN "name") put it there.
;       To make RUN work, the program starts with a BASIC line :
;
;           10 BANK 0 : SYS 8210
;
;       SYS calls machine code, at an address in the 64K "bank" BANK chose. BASIC's own
;       memory map (BANK 128, the default) has ROM at $2000-$7FFF, where this program is,
;       so BANK 0 is needed : the first 64K of RAM, as it is, where the program was loaded.
;
;       How it calls the Kernal
;       -----------------------
;
;       With BANK 0, the CPU sees only RAM : the Kernal (in ROM) isn't there. The 4510's
;       MAP instruction puts other memory into the CPU's 64K, in 8K blocks. A, X say what
;       happens to the lower 32K, Y, Z the upper 32K :
;
;           X and Z, the top four bits : which 8K blocks are mapped (bit 4 the lowest block
;                                        of that half, bit 7 the highest)
;           X and Z, the bottom four bits, with A and Y : the offset added to the address,
;                                        bits 8-19 (A or Y is bits 8-15)
;
;       Here the lower 32K is left alone (A = X = 0 : the program, and BASIC's zero page,
;       stay), and the upper 32K's blocks $8000, $A000 and $E000 (Z = $B0) are moved up by
;       $30000 (Z's low nibble = 3, Y = 0) : the ROM, which is at $20000-$3FFFF, so $E000
;       is the Kernal at $3E000. This is the upper half of BASIC's own map. ($C000-$DFFF is
;       left : the screen editor's ROM and the I/O are there already.)
;
;       EOM must follow MAP : interrupts are held off from MAP until then.
;
;       When the program returns (RTS), BASIC puts its own map back.
;
;       Text
;       ----
;
;       64tass's -a turns the text into PETSCII, the C65's own character codes. The C65
;       starts in its upper case set, where unshifted letters are capitals : so the text
;       is written in lower case here, and shows as capitals. (Capitals in the source would
;       be the shifted characters : graphics, in the upper case set.)
;
; *******************************************************************************************
; *******************************************************************************************

        .cpu    "4510"                              ; The C65's CPU : a 65CE02, with MAP

CHROUT      = $FFD2                                 ; Kernal : print the character in A
CR          = 13                                    ; RETURN : a new line

; *******************************************************************************************
;
;       The BASIC line : 10 BANK 0 : SYS <Start>
;
;       A BASIC line is : the address of the next line (2 bytes), the line number (2
;       bytes), the line itself (keywords as tokens), and a zero. After the last line,
;       a "next line" of 0 ends the program.
;
; *******************************************************************************************

        * = $2001                                   ; Where BASIC 10's programs load
        .word   _NextLine                           ; The next line
        .word   10                                  ; Line 10
        .byte   $FE,$02                             ; BANK (BASIC 10 keywords are two bytes)
        .text   "0:"                                ; 0 :
        .byte   $9E                                 ; SYS
        .text   format("%d",Start)                  ; The address, in decimal
        .byte   0                                   ; End of the line
_NextLine:
        .word   0                                   ; End of the program

; *******************************************************************************************
;
;                                       The program
;
; *******************************************************************************************

Start:
        lda     #$00                                ; Lower 32K : nothing mapped (RAM, as now)
        ldx     #$00
        ldy     #$00                                ; Upper 32K : $8000, $A000, $E000 (Z's top
        ldz     #$B3                                ; nibble), offset $30000 (Z's bottom nibble)
        map                                         ; Map it,
        eom                                         ; and let interrupts in again.

        ldx     #0                                  ; Print the message, a character at a time,
_Print:                                             ; until the zero at its end.
        lda     Message,x
        beq     _Done
        jsr     CHROUT                              ; (CHROUT keeps X.)
        inx
        bra     _Print                              ; (BRA : the 65CE02's branch always.)
_Done:
        ldz     #0                                  ; BASIC expects Z to be 0.
        rts                                         ; Back to BASIC.

Message:
        .text   "hello world",CR                    ; (Lower case : capitals on the screen.)
        .byte   0
