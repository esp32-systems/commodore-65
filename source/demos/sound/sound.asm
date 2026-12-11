; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      sound.asm
;       Purpose :   Sound test : the six voices of the two SIDs.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Keys 1-3 play the right SID's voices ($D400), 4-6 the left SID's ($D440), each on
;       its own note (a C major chord, over two octaves), for as long as they are held. W
;       changes the waveform : triangle, sawtooth, pulse, noise.
;
;       The SID
;       -------
;
;       The C65 has two SIDs, the C64's sound chip : one at $D400 (the right), one at
;       $D440 (the left). Each has three voices. A voice has 7 registers (voice 1 at +0,
;       voice 2 at +7, voice 3 at +14) :
;
;           +0, +1      frequency, 16 bits. The note's frequency in Hz is
;                       value * clock / 16777216 : about value / 17.03 on a 1MHz PAL C64,
;                       so value = Hz * 17.03. (NoteLo/Hi are worked out from MIDI note
;                       numbers by 64tass : 440Hz is note 69, A.)
;           +2, +3      pulse width, 12 bits : 2048 ($0800) is a square wave
;           +4          control : bit 0 the gate, bits 4-7 the waveform (triangle $10,
;                       sawtooth $20, pulse $40, noise $80)
;           +5          attack (bits 4-7), decay (bits 0-3)
;           +6          sustain (bits 4-7), release (bits 0-3)
;
;       The gate starts and stops a note : set, the envelope rises to full (attack), falls
;       to the sustain level (decay), and stays ; cleared, it falls to silence (release).
;       So holding a key here holds the gate on.
;
;       $18 is the volume (bits 0-3) and filter mode ; $17 the filter routing (none here).
;
;       The SID's registers can't be read back (except a few) : the program keeps its own
;       copy of what the gates are, in Gates.
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

wave        = $10                                   ; 0-3
playing     = $11                                   ; Voices playing, bit 0 the first

        .enc    "screen"

Main:
        lda     #0
        sta     wave
        sta     playing
        ldx     #5                                  ; Each voice : its note, the envelope,
_Setup:
        ldy     VoiceRegister,x                     ; the pulse width. (Y : the voice's first
                                                    ; register, from $D400. The left SID's
                                                    ; voices are at $40 on.)
        lda     NoteLo,x
        sta     SID0,y
        lda     NoteHi,x
        sta     SID0+1,y
        lda     #0
        sta     SID0+2,y
        lda     #8
        sta     SID0+3,y
        lda     #$09                                ; Attack 0, decay 9
        sta     SID0+5,y
        lda     #$C8                                ; Sustain 12, release 8
        sta     SID0+6,y
        lda     #0
        sta     SID0+4,y
        dex
        bpl     _Setup
        lda     #$0F                                ; Both SIDs loud, no filter
        sta     SID0+$18
        sta     SID1+$18
        lda     #0
        sta     SID0+$17
        sta     SID1+$17
        #print  14,0,WHITE,Title
        #print  0,2,GREY,Help1
        #print  0,3,GREY,Help2
        #print  0,4,GREY,Help3
        #print  2,7,LIGHTBLUE,RightText
        #print  2,15,LIGHTBLUE,LeftText
;
;       Each frame : W changes the waveform (once each time it is pressed), and each voice's
;       gate follows its key.
;
Loop:
        jsr     WaitFrame
        jsr     ScanKeyboard
        #keydown $11                                ; W : the next waveform
        beq     _NotW
        lda     WaitW
        bne     _Keys
        inc     WaitW
        lda     wave
        inc     a
        and     #3
        sta     wave
        bra     _Keys
_NotW:
        lda     #0
        sta     WaitW
_Keys:
        ldx     #5                                  ; Each voice : its key, down or up,
_Voice:
        ldy     KeyRow,x
        lda     KeyMatrix,y
        eor     #$FF
        and     KeyBit,x
        beq     +
        lda     #1
+       sta     Gates,x                             ; is its gate.
        ldy     wave
        lda     WaveControl,y
        ora     Gates,x
        ldy     VoiceRegister,x
        sta     SID0+4,y
        dex
        bpl     _Voice
        jsr     ShowVoices
        jmp     Loop

WaitW:  .byte   0                                   ; W is down, already counted

;
;       Show each voice (lit while it plays) and the waveform.
;
ShowVoices:
        ldx     #0
_Show:
        lda     #DARKGREY
        ldy     Gates,x
        beq     +
        lda     #WHITE
+       sta     textColour
        lda     VoiceLo,x
        sta     cursor
        sta     colourPtr
        lda     VoiceHi,x
        sta     cursor+1
        clc
        adc     #>(COLOURRAM - SCREEN)
        sta     colourPtr+1
        phx
        lda     NameHi,x
        pha
        lda     NameLo,x
        plx
        jsr     PrintString
        plx
        inx
        cpx     #6
        bne     _Show
        #at     2,23,YELLOW
        lda     #<WaveText
        ldx     #>WaveText
        jsr     PrintString
        lda     wave                                ; (Each name is 9 bytes.)
        asl     a
        asl     a
        asl     a
        clc
        adc     wave
        clc
        adc     #<WaveNames
        ldx     #>WaveNames
        bcc     +
        inx
+       jmp     PrintString

Gates:  .fill   6,0

VoiceRegister:
        .byte   0,7,14,$40,$47,$4E                  ; From $D400
KeyRow: .byte   7,7,1,1,2,2                         ; 1 2 3 4 5 6 : their rows and columns
                                                    ; in the key matrix (keyboard.asm)
KeyBit: .byte   1,8,1,8,1,8

Notes := [60,64,67,72,76,79]                        ; C E G, C E G
NoteLo: .byte   <round(17.0284 * 440 * 2.0 ** ((Notes - 69) / 12.0))
NoteHi: .byte   >round(17.0284 * 440 * 2.0 ** ((Notes - 69) / 12.0))

WaveControl:
        .byte   $10,$20,$40,$80                     ; Triangle, sawtooth, pulse, noise

VoiceRows := [9,11,13,16,18,20]
VoiceLo:.byte   <(SCREEN + VoiceRows * 40 + 4)
VoiceHi:.byte   >(SCREEN + VoiceRows * 40 + 4)
NameLo: .byte   <Name1,<Name2,<Name3,<Name4,<Name5,<Name6
NameHi: .byte   >Name1,>Name2,>Name3,>Name4,>Name5,>Name6

Name1:  .null   "1  Voice 1   C4"
Name2:  .null   "2  Voice 2   E4"
Name3:  .null   "3  Voice 3   G4"
Name4:  .null   "4  Voice 1   C5"
Name5:  .null   "5  Voice 2   E5"
Name6:  .null   "6  Voice 3   G5"

WaveNames:
        .null   "Triangle"
        .null   "Sawtooth"
        .null   "Pulse   "
        .null   "Noise   "
WaveText:
        .null   "Waveform (W) : "

Title:  .null   "Sound Test"
Help1:  .null   "Hold 1-6 to play the six voices : 1-3"
Help2:  .null   "the right SID ($D400), 4-6 the left"
Help3:  .null   "($D440). W changes the waveform."
RightText:
        .null   "Right SID ($D400)"
LeftText:
        .null   "Left SID ($D440)"
