; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      music.asm
;       Purpose :   Music : both SIDs, all six voices.
;       Date :      11th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       A short tune, four bars (A minor, F, C, G) again and again, on all six voices :
;
;           right SID ($D400)   1 melody (pulse)  2 bass (sawtooth)  3 drums (noise)
;           left SID ($D440)    4 harmony (triangle)  5 arpeggio (pulse)  6 kick (triangle)
;
;       The screen shows each voice's note, and its level as a bar ; and where the tune is.
;
;       How it plays
;       ------------
;
;       The tune is 64 steps (16 a bar), each TEMPO frames long. Each voice has 64 bytes,
;       one a step :
;
;           a note      (MIDI numbering : 60 is middle C, 69 the A at 440Hz) : play it
;           H           hold : the note before goes on
;           R           rest : release the note before
;
;       Once a frame (WaitFrame), PlayFrame :
;
;           on a step's first frame : for each voice, a note sets its frequency and turns its
;           gate on (the SID starts the note's attack) ; a rest turns the gate off (the SID
;           starts its release) ; a hold does nothing.
;
;           on a step's last frame : for each voice with a note in the next step, turns
;           the gate off. The SID only starts a note when the gate goes from off to on, so
;           for a note straight after another there must be a time with it off : here one
;           frame.
;
;       The SID's levels can't be read (only voice 3's, of each SID), so the bars are the
;       program's own guess : full when a note starts, falling to a level while it is held,
;       and to nothing after.
;
;       The notes in the data are worked out by 64tass from the chords, where they follow a
;       pattern : the bass, the harmony and the arpeggio.
;
; *******************************************************************************************
; *******************************************************************************************

        .include "c65.asm"

TEMPO       = 7                                     ; Frames a step : 16 steps, 2.24s, a bar
STEPS       = 64                                    ; at 50 frames a second.
H           = $FF                                   ; Hold
R           = 0                                     ; Rest
VOICES      = 6
FIRSTROW    = 6                                     ; The voices' rows on the screen.

step        = $10                                   ; The step being played (0-63)
tick        = $11                                   ; The frame in the step (0 to TEMPO-1)
song        = $12                                   ; A voice's data (2 bytes)
floor       = $14                                   ; Workspace
count       = $15

        .enc    "screen"

Main:
        ;
        ;       Each voice's sound : its envelope (attack/decay, sustain/release), its pulse
        ;       width (pulse waves only : $800 is a square wave), and its waveform, gate off.
        ;
        ldx     #VOICES-1
-       ldy     Register,x                          ; Its registers, from $D400
        lda     AttackDecay,x
        sta     SID0+5,y
        lda     SustainRelease,x
        sta     SID0+6,y
        lda     #<$0800
        sta     SID0+2,y
        lda     #>$0800
        sta     SID0+3,y
        lda     Wave,x
        sta     SID0+4,y
        lda     #0
        sta     Level,x
        sta     Playing,x
        sta     Gate,x
        dex
        bpl     -
        lda     #$0F                                ; Both SIDs at full volume,
        sta     SID0+$18
        sta     SID1+$18
        lda     #0                                  ; no filter.
        sta     SID0+$17
        sta     SID1+$17
        sta     step
        sta     tick

        ;
        ;       The screen : each voice's line is printed in its colour, so the note and the
        ;       bar, written over it, are in that colour too. (Its row is a number, not
        ;       FIRSTROW+n : #print puts it in row * 40 as text, so that would be
        ;       FIRSTROW+n*40.)
        ;
        #print  17,0,WHITE,Title
        #print  7,1,GREY,Help
        #print  0,4,LIGHTBLUE,Heading
        #print  0,6,YELLOW,Voice1
        #print  0,7,ORANGE,Voice2
        #print  0,8,LIGHTGREY,Voice3
        #print  0,9,LIGHTGREEN,Voice4
        #print  0,10,CYAN,Voice5
        #print  0,11,PINK,Voice6
        #print  0,14,WHITE,BarText
        #print  0,16,GREY,StepText

Loop:
        jsr     WaitFrame
        jsr     PlayFrame
        jsr     ShowFrame
        jmp     Loop

; *******************************************************************************************
;
;                                   Play the tune : a frame
;
; *******************************************************************************************

PlayFrame:
        lda     tick
        bne     _Release

        ;
        ;       A step's first frame : start notes, and release rests.
        ;
        ldx     #VOICES-1
_Voice:
        ldy     step                                ; The voice's byte for this step.
        jsr     ReadNote
        cmp     #H                                  ; Held : nothing to do.
        beq     _Next
        ldy     Register,x
        cmp     #R
        bne     _Start
        lda     Wave,x                              ; A rest : gate off.
        sta     SID0+4,y
        lda     #0
        sta     Gate,x
        bra     _Next
_Start:
        sta     Playing,x                           ; A note : its frequency,
        phy
        tay
        lda     NoteLo,y
        sta     temp
        lda     NoteHi,y
        sta     temp+1
        ply
        lda     temp
        sta     SID0,y
        lda     temp+1
        sta     SID0+1,y
        lda     Wave,x                              ; then gate on : it starts.
        ora     #1
        sta     SID0+4,y
        lda     #16                                 ; (Its bar full.)
        sta     Level,x
        lda     #1
        sta     Gate,x
_Next:
        dex
        bpl     _Voice
        bra     _Advance

        ;
        ;       A step's last frame : gate off for a voice starting a note in the next.
        ;
_Release:
        cmp     #TEMPO-1
        bne     _Advance
        ldx     #VOICES-1
_ReleaseVoice:
        lda     step                                ; The next step (0 after 63)
        inc     a
        and     #STEPS-1
        tay
        jsr     ReadNote
        cmp     #H
        beq     +
        cmp     #R
        beq     +
        ldy     Register,x
        lda     Wave,x
        sta     SID0+4,y
+       dex
        bpl     _ReleaseVoice

        ;
        ;       On a frame ; and on a step after TEMPO of them.
        ;
_Advance:
        inc     tick
        lda     tick
        cmp     #TEMPO
        bne     +
        lda     #0
        sta     tick
        lda     step
        inc     a
        and     #STEPS-1
        sta     step
+       rts

;
;       A = voice X's byte for step Y.
;
ReadNote:
        lda     SongLo,x
        sta     song
        lda     SongHi,x
        sta     song+1
        lda     (song),y
        rts

; *******************************************************************************************
;
;                                       Show it
;
; *******************************************************************************************

ShowFrame:
        ldx     #VOICES-1
_Voice:
        lda     RowLo,x                             ; temp : the voice's row on the screen.
        sta     temp
        lda     RowHi,x
        sta     temp+1

        ;
        ;       The note's name : letter, sharp (or -), octave, at column 19.
        ;
        ldy     Playing,x
        lda     NoteLetter,y
        pha
        lda     NoteSharp,y
        pha
        lda     NoteOctave,y
        ldy     #21
        sta     (temp),y
        pla
        dey
        sta     (temp),y
        pla
        dey
        sta     (temp),y

        ;
        ;       Its level : down by one a frame, to its "held" level while the gate is on,
        ;       or to 0.
        ;
        lda     #0
        ldy     Gate,x
        beq     +
        lda     Held,x
+       sta     floor
        lda     Level,x
        cmp     floor
        beq     +
        bcc     +
        dec     Level,x
+
        ;
        ;       The bar : 16 characters from column 24, solid (a reversed space) up to the
        ;       level, then dots.
        ;
        ldy     #24
        lda     #0
        sta     count
_Cell:
        lda     count
        cmp     Level,x
        lda     #$A0
        bcc     +
        lda     #'.'
+       sta     (temp),y
        iny
        inc     count
        lda     count
        cmp     #16
        bne     _Cell

        dex
        bpl     _Voice

        ;
        ;       Where the tune is : the bar's number and chord, and a * at the step.
        ;
        lda     step
        lsr     a                                   ; Bar = step / 16
        lsr     a
        lsr     a
        lsr     a
        tax
        clc
        adc     #'1'
        sta     SCREEN + 14 * 40 + 4
        lda     ChordName1,x
        sta     SCREEN + 14 * 40 + 13
        lda     ChordName2,x
        sta     SCREEN + 14 * 40 + 14
        ldx     #15                                 ; Step = step & 15
-       lda     #'.'
        sta     SCREEN + 16 * 40 + 6,x
        dex
        bpl     -
        lda     step
        and     #15
        tax
        lda     #'*'
        sta     SCREEN + 16 * 40 + 6,x
        rts

; *******************************************************************************************
;
;                                       The voices
;
; *******************************************************************************************

Register:                                           ; Their registers, from $D400
        .byte   0,7,14,$40,$47,$4E
Wave:                                               ; $10 triangle, $20 sawtooth, $40 pulse,
        .byte   $40,$20,$80,$10,$40,$10             ; $80 noise (bit 0, the gate, is added).
AttackDecay:                                        ; Attack (high 4 bits), decay (low)
        .byte   $09,$06,$05,$88,$04,$06
SustainRelease:                                     ; Sustain level (high), release (low)
        .byte   $A6,$A4,$00,$A9,$00,$00
Held:                                               ; The bar's level while held
        .byte   10,10,0,12,0,0
SongLo: .byte   <Melody,<Bass,<Drums,<Harmony,<Arpeggio,<Kick
SongHi: .byte   >Melody,>Bass,>Drums,>Harmony,>Arpeggio,>Kick
RowLo:  .byte   <(SCREEN + (FIRSTROW + range(VOICES)) * 40)
RowHi:  .byte   >(SCREEN + (FIRSTROW + range(VOICES)) * 40)

Level:  .fill   VOICES                              ; Each voice's bar,
Playing:.fill   VOICES                              ; the note it is playing,
Gate:   .fill   VOICES                              ; and whether its gate is on.

; *******************************************************************************************
;
;                                       The tune
;
; *******************************************************************************************

Roots       = [45,41,48,43]                         ; The chords : A2, F2, C3, G2,
Thirds      = [3,4,4,4]                             ; minor (3) or major (4).

;
;       The melody, written out (E5 is 76, C5 72, A4 69).
;
Melody:
        .byte   76,H,H,H, 72,H,74,H, 76,H,H,H, 69,H,H,R     ; Am
        .byte   77,H,H,H, 76,H,72,H, 69,H,H,H, 72,H,H,R     ; F
        .byte   79,H,H,H, 76,H,72,H, 76,H,79,H, 76,H,74,R   ; C
        .byte   74,H,H,H, 71,H,67,H, 71,H,74,H, H,H,H,R     ; G

;
;       The bass : a pattern on each chord's root. -1 is hold, -2 rest, others are added
;       to the root.
;
BassPattern = [0,-1,-2,12, -1,-2,0,-1, 0,-2,12,-1, 0,-1,7,-2]
Bass:
        .for    _b := 0, _b < 4, _b += 1
        .for    _s := 0, _s < 16, _s += 1
_p      := BassPattern[_s]
        .byte   _p == -1 ? H : _p == -2 ? R : Roots[_b] + _p
        .endfor
        .endfor

;
;       The drums : noise, high for a hi-hat (HAT), lower for a snare (SN).
;
HAT         = 100
SN          = 76
Drums:
        .rept   4
        .byte   R,R,HAT,R, SN,H,HAT,R, R,R,HAT,R, SN,H,HAT,HAT
        .endrept

;
;       The harmony : a long note a bar, the chord's third, an octave up.
;
Harmony:
        .for    _b := 0, _b < 4, _b += 1
        .byte   Roots[_b] + 12 + Thirds[_b]
        .fill   15,H
        .endfor

;
;       The arpeggio : the chord's notes in turn, root, third, fifth, octave, a step each.
;
Arpeggio:
        .for    _b := 0, _b < 4, _b += 1
        .for    _s := 0, _s < 16, _s += 1
        .byte   Roots[_b] + 12 + [0,Thirds[_b],7,12][_s % 4]
        .endfor
        .endfor

;
;       The kick : a low A, short.
;
K           = 33
Kick:
        .rept   4
        .byte   K,R,R,R, R,R,R,R, K,R,K,R, R,R,R,R
        .endrept

; *******************************************************************************************
;
;                                       Notes
;
;       The SID's frequency register is the frequency * 2^24 / its clock (985248Hz, a PAL
;       C64's) : 17.0284 per Hz. A note n (MIDI) is 440Hz * 2^((n - 69) / 12). The SID
;       goes up to about 3900Hz : note 107.
;
; *******************************************************************************************

Notes       = range(108)
NoteLo: .byte   <round(17.0284 * 440 * 2.0 ** ((Notes - 69) / 12.0))
NoteHi: .byte   >round(17.0284 * 440 * 2.0 ** ((Notes - 69) / 12.0))

NoteLetter:                                         ; Their names : note 0 (none yet) is ---.
        .text   "-"
        .for    _n := 1, _n < 108, _n += 1
        .text   "CCDDEFFGGAAB"[_n % 12]
        .endfor
NoteSharp:
        .text   "-"
        .for    _n := 1, _n < 108, _n += 1
        .text   "-#-#--#-#-#-"[_n % 12]
        .endfor
NoteOctave:                                         ; (Octave 4 starts at middle C, 60.)
        .text   "-"
        .for    _n := 1, _n < 108, _n += 1
        .text   format("%d", (_n / 12 + 9) % 10)
        .endfor

ChordName1:
        .text   "AFCG"
ChordName2:
        .text   "m   "

Title:  .null   "Music"
Help:   .null   "Both SIDs, all six voices"
Heading:.null   "Voice     SID      Note  Level"
Voice1: .null   "Melody    right 1  ---  ................"
Voice2: .null   "Bass      right 2  ---  ................"
Voice3: .null   "Drums     right 3  ---  ................"
Voice4: .null   "Harmony   left 1   ---  ................"
Voice5: .null   "Arpeggio  left 2   ---  ................"
Voice6: .null   "Kick      left 3   ---  ................"
BarText:.null   "Bar 1 of 4 :"
StepText:
        .null   "Step  ................"
