; v32synth.inc: the V32SYNTH player for assembly programs (tone banks on the SPU)
;
; %tone includes this file the first time it is used; there is no need to include it by hand.
; V32SYNTH format 1 (V32SYNTH.md, shipped with v32lua, is the spec). The player is the same
; as the C one of v32cc (inc/v32synth.h): the same voices, the same float steps in the same
; order, so a cartridge sounds the same whichever tool built it.
;
;   %tone MUSIC "music.tone"      ; after the code, where data goes
;
; gives the bank of that file with a label per instrument, song and sfx (_MUSIC_lead,
; _MUSIC_theme ...) and adds one looped wavetable sound per waveform the file uses.
;
; The calls, each with `call` (every register but R0 is kept; R0 holds the result where there is one):
;
;   _synth_update          once per frame, before the wait: steps every voice and writes the SPU
;   _synth_play            R0 = a song: it plays on the music voices (what played there stops)
;   _synth_sfx             R0 = a sfx: each of its channels on the next sfx voice, in turn
;   _synth_stop            R0 = a song or sfx: every voice that plays it goes quiet; R0 = 0: the music voices
;   _synth_playing         R0 = a song or sfx (0: the music voices) -> R0 = 1 while it plays, else 0
;   _synth_note            R0 = voice 1..12, R1 = an instrument, R2 = note 1..127 (0 releases the voice),
;                          R3 = frames (0: held until the next note), R4 = volume 0..15
;   _synth_volume          R0 = master volume 0..15 (15, the start: full)
;   _synth_init            optional: everything silent and the volume back to 15 (RAM starts at zero,
;                          which is the same state)
;
; Voices are SPU channels 4 to 15: 8 for music, 4 for sound effects; channels 0 to 3 stay free
; for the program's own sounds. The player keeps 247 words of RAM at V32SYNTH_RAM (0x3F0000
; unless the program defines it before the first %tone).
;
%includeonce

%ifndef V32SYNTH_RAM
  %define V32SYNTH_RAM 0x3F0000
%endif

%assign V32SYNTH_SLOTS   V32SYNTH_RAM            ; 12 voices x 20 words
%assign V32SYNTH_QUIET   V32SYNTH_RAM + 240      ; 15 - master volume (0 at the start)
%assign V32SYNTH_SFXNEXT V32SYNTH_RAM + 241      ; next sfx voice, 0..3
%assign V32SYNTH_MASTERF V32SYNTH_RAM + 242      ; master volume as a float, this frame
%assign V32SYNTH_QUIETM  V32SYNTH_RAM + 243      ; 15 - music volume (0 at the start)
%assign V32SYNTH_QUIETS  V32SYNTH_RAM + 244      ; 15 - sfx volume
%assign V32SYNTH_MUSICF  V32SYNTH_RAM + 245      ; those two as floats, this frame: keep them
%assign V32SYNTH_SFXF    V32SYNTH_RAM + 246      ; together, music first

; Voice words: 0 next event (0: no track)  1 track end  2 loop point (0: none)  3 frames to the
; next event  4 frames to the release (0: none)  5 instrument record  6 note  7 event volume (f)
; 8 stage (0 off 1 attack 2 decay 3 sustain 4 release)  9 frames in the stage  10 level (f)
; 11 first level of the attack, then level at the release (f)  12 frames since the note-on  13 slide so far (f)  14 voice volume
; (15 - level)  15 owner (the cue it plays; 0: none)  16 the note's wave has yet
; to start  17 heights of the wave on the channel (0: a wave with jumps).  The channel is 4 + the voice number, passed in R2.

;-------------------------------------------------------------------------------------------------
; _synth_update: one frame of every voice
;-------------------------------------------------------------------------------------------------
_synth_update:
    push  R0
    push  R1
    push  R2
    push  R3
    push  R4
    push  R5
    push  R6
    push  R7
    push  R8
    push  R9
    push  R10
    mov   R0, 15
    mov   R1, [V32SYNTH_QUIET]
    isub  R0, R1
    cif   R0
    fdiv  R0, 15.0                      ; (15 - quiet) / 15: a division, as in every player
    mov   [V32SYNTH_MASTERF], R0
    mov   R0, 15
    mov   R1, [V32SYNTH_QUIETM]
    isub  R0, R1
    cif   R0
    fdiv  R0, 15.0
    mov   [V32SYNTH_MUSICF], R0         ; music voices
    mov   R0, 15
    mov   R1, [V32SYNTH_QUIETS]
    isub  R0, R1
    cif   R0
    fdiv  R0, 15.0
    mov   [V32SYNTH_SFXF], R0           ; sfx voices
    mov   R1, V32SYNTH_SLOTS
    mov   R2, 4
_v32synth_update_voice:
    mov   R3, [R1]                      ; an idle voice costs three tests
    jt    R3, _v32synth_update_busy
    mov   R3, [R1+4]
    jt    R3, _v32synth_update_busy
    mov   R3, [R1+8]
    jf    R3, _v32synth_update_next
_v32synth_update_busy:
    call  _v32synth_track
    call  _v32synth_voice
_v32synth_update_next:
    iadd  R1, 20
    iadd  R2, 1
    mov   R3, R2
    ilt   R3, 16
    jt    R3, _v32synth_update_voice
    pop   R10
    pop   R9
    pop   R8
    pop   R7
    pop   R6
    pop   R5
    pop   R4
    pop   R3
    pop   R2
    pop   R1
    pop   R0
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_track: R1 = voice, R2 = channel. The release gate, then the events due.
; Clobbers R3-R9.
;-------------------------------------------------------------------------------------------------
_v32synth_track:
    mov   R4, [R1+4]                    ; frames to the release
    jf    R4, _v32synth_track_events
    isub  R4, 1
    mov   [R1+4], R4
    jt    R4, _v32synth_track_events
    call  _v32synth_release
_v32synth_track_events:
    mov   R3, [R1]
    jf    R3, _v32synth_track_done       ; no track
_v32synth_track_due:
    mov   R4, [R1+3]
    jt    R4, _v32synth_track_tick       ; frames to the next event
    mov   R3, [R1]
    mov   R5, [R1+1]
    mov   R6, R3
    ilt   R6, R5
    jt    R6, _v32synth_track_read
    mov   R3, [R1+2]                    ; past the end: the loop point, if it is in the track
    jf    R3, _v32synth_track_over
    mov   R6, R3
    ilt   R6, R5
    jf    R6, _v32synth_track_over
    mov   [R1], R3
_v32synth_track_read:
    mov   R5, [R3]                      ; w0 = note | instrument << 8 | volume << 16
    mov   R6, [R3+1]                    ; w1 = frames | gate << 16
    iadd  R3, 2
    mov   [R1], R3
    mov   R4, R6
    and   R4, 0xFFFF
    mov   [R1+3], R4
    shl   R6, -16
    and   R6, 0xFFFF
    mov   [R1+4], R6
    mov   R6, R5
    and   R6, 255
    jt    R6, _v32synth_track_note
    call  _v32synth_release              ; a rest
    jmp   _v32synth_track_due
_v32synth_track_note:
    mov   R7, [R1+15]                   ; the bank: owner - owner[0] ...
    mov   R8, [R7]
    isub  R7, R8
    mov   R8, [R7+2]                    ; ... + bank[2] + instrument * 20
    iadd  R7, R8
    mov   R8, R5
    shl   R8, -8
    and   R8, 255
    imul  R8, 20
    iadd  R7, R8
    call  _v32synth_note_on
    jmp   _v32synth_track_due
_v32synth_track_over:
    mov   R3, 0
    mov   [R1], R3                      ; the track is over, and so is its note
    call  _v32synth_release
    ret
_v32synth_track_tick:
    isub  R4, 1
    mov   [R1+3], R4
_v32synth_track_done:
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_note_on: R1 = voice, R2 = channel, R5 = event word 0, R7 = instrument record.
; Clobbers R8.
;-------------------------------------------------------------------------------------------------
_v32synth_note_on:
    mov   R8, R5
    and   R8, 255
    mov   [R1+6], R8                    ; note
    mov   [R1+5], R7                    ; instrument
    mov   R8, R5
    shl   R8, -16
    and   R8, 255
    cif   R8
    fdiv  R8, 15.0
    mov   [R1+7], R8                    ; volume / 15
    mov   R8, 1
    mov   [R1+8], R8                    ; attack
    mov   R8, 0
    mov   [R1+9], R8
    mov   [R1+10], R8                   ; level 0.0
    mov   [R1+12], R8
    mov   [R1+13], R8                   ; slide 0.0
    mov   R8, 1
    mov   [R1+16], R8                   ; _v32synth_voice starts the wave; until then what sounds
    ret                                 ; on the channel goes on

;-------------------------------------------------------------------------------------------------
; _v32synth_release: R1 = voice. A sounding note goes to its release. Clobbers R8.
;-------------------------------------------------------------------------------------------------
_v32synth_release:
    mov   R8, [R1+8]
    jf    R8, _v32synth_release_done     ; silent
    igt   R8, 3
    jt    R8, _v32synth_release_done     ; releasing already
    mov   R8, [R1+10]
    mov   [R1+11], R8
    mov   R8, 4
    mov   [R1+8], R8
    mov   R8, 0
    mov   [R1+9], R8
_v32synth_release_done:
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_silence: R1 = voice, R2 = channel. No track, no note, the channel at its end. Clobbers R8.
;-------------------------------------------------------------------------------------------------
_v32synth_silence:
    mov   R8, 0
    mov   [R1], R8
    mov   [R1+4], R8
    mov   [R1+8], R8
    mov   [R1+15], R8
    jmp   _v32synth_end

;-------------------------------------------------------------------------------------------------
; _v32synth_voice: R1 = voice, R2 = channel. Envelope and pitch for this frame, written to the
; SPU. Clobbers R3-R10.
;-------------------------------------------------------------------------------------------------
_v32synth_voice:
    mov   R3, [R1+8]                    ; stage
    jf    R3, _v32synth_voice_done
    mov   R4, [R1+5]                    ; instrument
    mov   R5, [R1+9]                    ; frames in the stage
    mov   R6, [R1+16]                   ; a note starts: from the level of what still sounds
    jf    R6, _v32synth_voice_stage
    mov   R6, R3
    ieq   R6, 1
    jf    R6, _v32synth_voice_stage
    mov   R6, 0.0
    mov   [R1+11], R6
    mov   R6, [R1+17]
    jf    R6, _v32synth_voice_stage
    mov   R6, [R4+19]
    shl   R6, -16
    jf    R6, _v32synth_voice_stage
    out   SPU_SelectedChannel, R2
    in    R6, SPU_ChannelState
    ieq   R6, 0x42
    jf    R6, _v32synth_voice_stage
    mov   R8, 1.0
    call  _v32synth_amp
    mov   R6, R8
    fgt   R6, 0.0001
    jf    R6, _v32synth_voice_stage
    in    R6, SPU_ChannelVolume
    fdiv  R6, R8
    fmin  R6, 1.0
    mov   [R1+11], R6
_v32synth_voice_stage:
    mov   R6, R3
    ieq   R6, 1
    jf    R6, _v32synth_voice_stage2
    ;; attack: level = F + (1 - F) * t / A, F the first level (0 from silence)
    mov   R6, [R4+2]
    mov   R7, R5
    ilt   R7, R6
    jf    R7, _v32synth_voice_attacked
    mov   R7, R5
    cif   R7
    cif   R6
    fdiv  R7, R6
    mov   R6, [R1+11]                   ; from the first level to 1
    mov   R8, 1.0
    fsub  R8, R6
    fmul  R7, R8
    fadd  R7, R6
    mov   [R1+10], R7
    jmp   _v32synth_voice_pitch
_v32synth_voice_attacked:
    mov   R3, 2                         ; attack done: the decay from its frame 0
    mov   [R1+8], R3
    mov   R5, 0
_v32synth_voice_stage2:
    mov   R6, R3
    ieq   R6, 2
    jf    R6, _v32synth_voice_stage3
    ;; decay: level = 1 - (1 - S) * t / D
    mov   R6, [R4+3]
    mov   R7, R5
    ilt   R7, R6
    jt    R7, _v32synth_voice_fall
    mov   R7, [R4+4]                    ; decay done: the sustain level ...
    mov   [R1+10], R7
    fgt   R7, 0.0
    jf    R7, _v32synth_voice_off        ; ... and a sustain of 0 ends the note
    mov   R3, 3
    mov   [R1+8], R3
    jmp   _v32synth_voice_pitch
_v32synth_voice_fall:
    mov   R7, 1.0
    mov   R8, [R4+4]
    fsub  R7, R8
    mov   R8, R5
    cif   R8
    fmul  R7, R8
    cif   R6
    fdiv  R7, R6
    mov   R8, 1.0
    fsub  R8, R7
    mov   [R1+10], R8
    jmp   _v32synth_voice_pitch
_v32synth_voice_stage3:
    mov   R6, R3
    ieq   R6, 3
    jf    R6, _v32synth_voice_stage4
    mov   R7, [R4+4]                    ; sustain
    mov   [R1+10], R7
    jmp   _v32synth_voice_pitch
_v32synth_voice_stage4:
    ;; release: level = level at release * (1 - t / R)
    mov   R6, [R4+5]
    mov   R7, R5
    ilt   R7, R6
    jf    R7, _v32synth_voice_off
    mov   R7, R5
    cif   R7
    cif   R6
    fdiv  R7, R6
    mov   R8, 1.0
    fsub  R8, R7
    mov   R7, [R1+11]
    fmul  R7, R8
    mov   [R1+10], R7
_v32synth_voice_pitch:
    iadd  R5, 1
    mov   [R1+9], R5
    ;; semitones: (fixed note or note) + detune + slide + arpeggio + vibrato
    mov   R6, [R4+10]
    mov   R7, R6
    ilt   R7, 0
    jf    R7, _v32synth_voice_note
    mov   R6, [R1+6]
_v32synth_voice_note:
    cif   R6
    mov   R7, [R4+17]
    fadd  R6, R7
    mov   R7, [R1+13]
    fadd  R6, R7
    mov   R9, [R1+12]                   ; frames since the note-on
    mov   R7, [R4+11]                   ; arpeggio: + offset[(age / speed) % count]
    mov   R8, R7
    igt   R8, 0
    jf    R8, _v32synth_voice_vibrato
    mov   R8, R9
    mov   R10, [R4+12]
    idiv  R8, R10
    imod  R8, R7
    iadd  R8, R4
    mov   R8, [R8+13]
    cif   R8
    fadd  R6, R8
_v32synth_voice_vibrato:
    mov   R7, [R4+6]                    ; vibrato: + depth * sin(rate * (age - delay)), once age >= delay
    mov   R8, R7
    fne   R8, 0.0
    jf    R8, _v32synth_voice_speed
    mov   R8, R9
    mov   R10, [R4+8]
    isub  R8, R10
    mov   R10, R8
    ilt   R10, 0
    jt    R10, _v32synth_voice_speed
    cif   R8
    mov   R10, [R4+7]
    fmul  R8, R10
    sin   R8
    fmul  R8, R7
    fadd  R6, R8
_v32synth_voice_speed:
    mov   R7, [R1+13]                   ; slide += its rate
    mov   R8, [R4+9]
    fadd  R7, R8
    mov   [R1+13], R7
    iadd  R9, 1
    mov   [R1+12], R9
    ;; speed = speed of A4 * 2 ^ ((semitones - 69) / 12)
    fsub  R6, 69.0
    fmul  R6, 0.083333336
    mov   R7, 2.0
    pow   R7, R6
    mov   R8, [R4+18]
    fmul  R7, R8
    mov   R8, [R1+10]
    call  _v32synth_amp
    ;; a wave starts, or goes on after a large step of the volume, where it is as
    ;; high as what was heard last: a jump there is a click
    out   SPU_SelectedChannel, R2
    mov   R3, [R1+17]
    mov   R6, [R1+16]
    jt    R6, _v32synth_voice_start
    jf    R3, _v32synth_voice_write
    mov   R6, R8
    fgt   R6, 0.0001
    jf    R6, _v32synth_voice_write
    in    R5, SPU_ChannelVolume
    mov   R6, R8
    fsub  R6, R5
    fabs  R6
    fgt   R6, 0.03
    jf    R6, _v32synth_voice_write
    call  _v32synth_height
    jmp   _v32synth_voice_match
_v32synth_voice_start:
    mov   R5, 0
    mov   [R1+16], R5
    mov   R5, 0.0                       ; from silence: where the wave rises through zero
    mov   R6, 1
    jf    R3, _v32synth_voice_play
    mov   R9, [R4+19]
    shl   R9, -16
    jf    R9, _v32synth_voice_play
    in    R9, SPU_ChannelState
    ieq   R9, 0x42
    jf    R9, _v32synth_voice_play
    in    R5, SPU_ChannelVolume
    call  _v32synth_height
_v32synth_voice_play:
    out   SPU_Command, SPUCommand_StopSelectedChannel ; STOP, the wave looped (PLAY takes the loop from the sound), ASSIGN, PLAY
    mov   R3, [R4]
    out   SPU_SelectedSound, R3
    mov   R9, 1
    out   SPU_SoundPlayWithLoop, R9
    mov   R9, 0
    out   SPU_SoundLoopStart, R9
    mov   R9, [R4+19]
    and   R9, 0xFFFF
    out   SPU_SoundLoopEnd, R9
    out   SPU_ChannelAssignedSound, R3
    out   SPU_Command, SPUCommand_PlaySelectedChannel
    mov   R3, [R4+19]                   ; >> 16: where the wave's heights are, from the instrument
    shl   R3, -16
    jf    R3, _v32synth_voice_heights
    iadd  R3, R4
_v32synth_voice_heights:
    mov   [R1+17], R3
    jf    R3, _v32synth_voice_write
    mov   R9, R8
    fgt   R9, 0.0001
    jf    R9, _v32synth_voice_write
_v32synth_voice_match:
    call  _v32synth_place
_v32synth_voice_write:
    out   SPU_ChannelSpeed, R7
    out   SPU_ChannelVolume, R8
    ret
_v32synth_voice_off:
    mov   R3, 0
    mov   [R1+8], R3
    jmp   _v32synth_end
_v32synth_voice_done:
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_amp: R1 = voice, R2 = channel, R4 = instrument, R8 = level -> R8 = the volume:
; level * instrument volume * event volume * master * group * voice (in this order, as in every
; player: the same float from all of them). Clobbers R9, R10.
;-------------------------------------------------------------------------------------------------
_v32synth_amp:
    mov   R9, [R4+1]
    fmul  R8, R9
    mov   R9, [R1+7]
    fmul  R8, R9
    mov   R9, [V32SYNTH_MASTERF]
    fmul  R8, R9
    mov   R9, R2                        ; channel 4..11 music, 12..15 sfx
    ige   R9, 12
    iadd  R9, V32SYNTH_MUSICF
    mov   R9, [R9]
    fmul  R8, R9
    mov   R9, [R1+14]
    mov   R10, 15
    isub  R10, R9
    cif   R10
    fdiv  R10, 15.0
    fmul  R8, R10
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_end: R1 = slot, R2 = channel. The channel at the end of a note: a wave without
; jumps runs to the end of its period, a zero, and stops there by itself;
; any other is stopped. Clobbers R8.
;-------------------------------------------------------------------------------------------------
_v32synth_end:
    mov   R8, 0
    mov   [R1+16], R8
    out   SPU_SelectedChannel, R2
    mov   R8, [R1+17]
    jf    R8, _v32synth_end_stop
    mov   R8, 0
    out   SPU_ChannelLoopEnabled, R8
    ret
_v32synth_end_stop:
    out   SPU_Command, SPUCommand_StopSelectedChannel
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_height: R3 = heights of the selected channel's wave, R5 = its volume
; -> R5 = how high the wave is, R6 = 1 if it rises there. Clobbers R9, R10.
;-------------------------------------------------------------------------------------------------
_v32synth_height:
    push  R4
    in    R9, SPU_ChannelPosition
    mov   R10, R9
    shl   R10, -2                       ; a height every 4 samples
    mov   R4, R10
    igt   R4, 63
    jf    R4, _v32synth_height_place
    mov   R10, 63
_v32synth_height_place:
    mov   R6, R3
    iadd  R6, R10
    shl   R10, 2
    isub  R9, R10
    cif   R9
    fmul  R9, 0.25                      ; how far to the next one
    mov   R4, [R6]
    cif   R4
    mov   R10, [R6+1]
    cif   R10
    mov   R6, R10
    fge   R6, R4
    fsub  R10, R4
    fmul  R10, R9
    fadd  R4, R10
    fmul  R5, R4
    pop   R4
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_place: R3 = heights of the selected channel's wave, R5 = a height,
; R6 = 1 to rise there, R7 = the speed, R8 = the volume. Puts the channel where
; its wave is that high, going the same way if it can, else the other way. If it
; is nowhere as high, the volume falls only so far that its crest is; and when
; the frame would end high again, where the volume could hardly fall further, it
; goes a little faster, to the next place where the wave is low. Changes R7 and R8.
; Clobbers R3-R6, R9, R10.
;-------------------------------------------------------------------------------------------------
_v32synth_place:
    fdiv  R5, R8                        ; the height to find in the table
    push  R0
    push  R1
    push  R2
    push  R7
    push  R8
    mov   R4, 0                         ; position
    mov   R7, [R3]
    cif   R7
    fsub  R7, R5                        ; the height there, from the one wanted
    mov   R10, R7
    fabs  R10                           ; the nearest so far, at R1
    mov   R1, 0
    mov   R9, -1                        ; a place that goes the other way
_v32synth_place_step:
    iadd  R3, 1
    mov   R8, [R3]
    cif   R8
    fsub  R8, R5
    mov   R2, R7
    fmul  R2, R8
    fle   R2, 0.0
    jf    R2, _v32synth_place_near
    mov   R2, R7
    fne   R2, R8
    jf    R2, _v32synth_place_near
    mov   R0, R7                        ; it is between these two
    mov   R2, R7
    fsub  R2, R8
    fdiv  R0, R2
    fmul  R0, 4.0
    cfi   R0
    iadd  R0, R4
    mov   R2, R8
    fgt   R2, R7
    ieq   R2, R6
    jt    R2, _v32synth_place_found
    mov   R2, R9
    ilt   R2, 0
    jf    R2, _v32synth_place_near
    mov   R9, R0
_v32synth_place_near:
    mov   R2, R8
    fabs  R2
    mov   R0, R2
    flt   R0, R10
    jf    R0, _v32synth_place_next
    mov   R10, R2
    mov   R1, R4
    iadd  R1, 4
_v32synth_place_next:
    mov   R7, R8
    iadd  R4, 4
    mov   R0, R4
    ilt   R0, 256
    jt    R0, _v32synth_place_step
    mov   R0, R9
    ilt   R0, 0
    jf    R0, _v32synth_place_done
    mov   R0, R1                        ; nowhere: the crest, and as loud as that takes
    shl   R1, -2
    iadd  R1, R3
    mov   R7, [R1-64]                   ; (R3 is at the last height)
    cif   R7
    mov   R9, R5
    fdiv  R9, R7
    mov   R4, R0
    jmp   _v32synth_place_set
_v32synth_place_done:
    mov   R0, R9
_v32synth_place_found:
    mov   R9, 1.0
    mov   R4, -1
_v32synth_place_set:
    out   SPU_ChannelPosition, R0
    pop   R8
    pop   R7
    pop   R2
    pop   R1
    pop   R0
    fmul  R8, R9
    mov   R5, R4
    ilt   R5, 0
    jt    R5, _v32synth_place_end
    mov   R5, R7                        ; how high the wave is where the frame ends
    fmul  R5, 735.0
    mov   R6, R4
    cif   R6
    fadd  R5, R6
    cfi   R5
    and   R5, 255
    shl   R5, -2
    isub  R3, 64                        ; the first height
    shl   R4, -2
    iadd  R4, R3
    mov   R6, [R4]
    iabs  R6                            ; the crest
    mov   R4, R5
    iadd  R4, R3
    mov   R4, [R4]
    iabs  R4
    imul  R4, 2
    igt   R4, R6                        ; over half of it: on to where it is under a third
    jf    R4, _v32synth_place_end
    mov   R9, 0
_v32synth_place_low:
    mov   R4, R5
    iadd  R4, R9
    and   R4, 63
    iadd  R4, R3
    mov   R4, [R4]
    iabs  R4
    imul  R4, 3
    igt   R4, R6
    jf    R4, _v32synth_place_faster
    iadd  R9, 1
    mov   R4, R9
    ilt   R4, 64
    jt    R4, _v32synth_place_low
_v32synth_place_faster:
    imul  R9, 4
    cif   R9
    fdiv  R9, 735.0
    fadd  R7, R9
_v32synth_place_end:
    ret

;-------------------------------------------------------------------------------------------------
; _v32synth_start: R0 = cue, R1 = voice, R2 = channel, R3 = the cue's channel k. The voice is
; silenced, then plays channel k of the cue if it has one. Clobbers R4, R5, R8.
;-------------------------------------------------------------------------------------------------
_v32synth_start:
    call  _v32synth_silence
    mov   R4, [R0+1]
    mov   R5, R3
    ilt   R5, R4
    jf    R5, _v32synth_start_done       ; the cue has fewer channels
    mov   R4, R3
    imul  R4, 3
    iadd  R4, R0                        ; R4 + 3 = this channel's (start, end, loop)
    mov   R5, [R4+3]
    jf    R5, _v32synth_start_done       ; an empty channel
    iadd  R5, R0
    mov   [R1], R5
    mov   R5, [R4+4]
    iadd  R5, R0
    mov   [R1+1], R5
    mov   R5, [R4+5]
    jf    R5, _v32synth_start_loop
    iadd  R5, R0
_v32synth_start_loop:
    mov   [R1+2], R5
    mov   R5, 0
    mov   [R1+3], R5
    mov   [R1+15], R0
_v32synth_start_done:
    ret

;-------------------------------------------------------------------------------------------------
; _synth_play: R0 = a song, on the music voices
;-------------------------------------------------------------------------------------------------
_synth_play:
    push  R1
    push  R2
    push  R3
    push  R4
    push  R5
    push  R8
    mov   R1, V32SYNTH_SLOTS
    mov   R2, 4
    mov   R3, 0
_v32synth_play_voice:
    call  _v32synth_start
    iadd  R1, 20
    iadd  R2, 1
    iadd  R3, 1
    mov   R4, R3
    ilt   R4, 8
    jt    R4, _v32synth_play_voice
    pop   R8
    pop   R5
    pop   R4
    pop   R3
    pop   R2
    pop   R1
    ret

;-------------------------------------------------------------------------------------------------
; _synth_sfx: R0 = a sfx; each of its channels on the next sfx voice (in turn over voices 9..12)
;-------------------------------------------------------------------------------------------------
_synth_sfx:
    push  R1
    push  R2
    push  R3
    push  R4
    push  R5
    push  R6
    push  R8
    mov   R3, 0
_v32synth_sfx_channel:
    mov   R4, [R0+1]
    mov   R5, R3
    ilt   R5, R4
    jf    R5, _v32synth_sfx_done
    mov   R6, [V32SYNTH_SFXNEXT]
    mov   R1, R6
    iadd  R1, 8
    mov   R2, R1
    iadd  R2, 4                         ; channel
    imul  R1, 20
    iadd  R1, V32SYNTH_SLOTS
    call  _v32synth_start
    iadd  R6, 1
    mov   R5, R6
    ilt   R5, 4
    jt    R5, _v32synth_sfx_turn
    mov   R6, 0
_v32synth_sfx_turn:
    mov   [V32SYNTH_SFXNEXT], R6
    iadd  R3, 1
    jmp   _v32synth_sfx_channel
_v32synth_sfx_done:
    pop   R8
    pop   R6
    pop   R5
    pop   R4
    pop   R3
    pop   R2
    pop   R1
    ret

;-------------------------------------------------------------------------------------------------
; _synth_stop: R0 = a song or sfx (0: the music voices)
;-------------------------------------------------------------------------------------------------
_synth_stop:
    push  R1
    push  R2
    push  R3
    push  R8
    mov   R1, V32SYNTH_SLOTS
    mov   R2, 4
_v32synth_stop_voice:
    jf    R0, _v32synth_stop_music
    mov   R3, [R1+15]
    ieq   R3, R0
    jf    R3, _v32synth_stop_next
    call  _v32synth_silence
    jmp   _v32synth_stop_next
_v32synth_stop_music:
    mov   R3, R2
    ilt   R3, 12                        ; voices 1..8: channels 4..11
    jf    R3, _v32synth_stop_done
    call  _v32synth_silence
_v32synth_stop_next:
    iadd  R1, 20
    iadd  R2, 1
    mov   R3, R2
    ilt   R3, 16
    jt    R3, _v32synth_stop_voice
_v32synth_stop_done:
    pop   R8
    pop   R3
    pop   R2
    pop   R1
    ret

;-------------------------------------------------------------------------------------------------
; _synth_playing: R0 = a song or sfx (0: the music voices) -> R0 = 1 while it plays, else 0
;-------------------------------------------------------------------------------------------------
_synth_playing:
    push  R1
    push  R2
    push  R3
    mov   R1, V32SYNTH_SLOTS
    mov   R2, 0
_v32synth_playing_voice:
    jt    R0, _v32synth_playing_owner
    mov   R3, R2
    ilt   R3, 8                         ; the music voices only
    jf    R3, _v32synth_playing_no
    jmp   _v32synth_playing_busy
_v32synth_playing_owner:
    mov   R3, [R1+15]
    ieq   R3, R0
    jf    R3, _v32synth_playing_next
_v32synth_playing_busy:
    mov   R3, [R1]
    jt    R3, _v32synth_playing_yes
    mov   R3, [R1+8]
    jt    R3, _v32synth_playing_yes
_v32synth_playing_next:
    iadd  R1, 20
    iadd  R2, 1
    mov   R3, R2
    ilt   R3, 12
    jt    R3, _v32synth_playing_voice
_v32synth_playing_no:
    mov   R0, 0
    jmp   _v32synth_playing_done
_v32synth_playing_yes:
    mov   R0, 1
_v32synth_playing_done:
    pop   R3
    pop   R2
    pop   R1
    ret

;-------------------------------------------------------------------------------------------------
; _synth_note: R0 = voice 1..12, R1 = instrument, R2 = note (0: release), R3 = frames, R4 = volume
;-------------------------------------------------------------------------------------------------
_synth_note:
    push  R0
    push  R1
    push  R2
    push  R3
    push  R4
    push  R5
    push  R7
    push  R8
    push  R9
    mov   R5, R0
    ilt   R5, 1
    jt    R5, _v32synth_note_done
    mov   R5, R0
    igt   R5, 12
    jt    R5, _v32synth_note_done
    mov   R7, R1                        ; the instrument
    mov   R5, R2                        ; the note
    mov   R1, R0
    isub  R1, 1
    mov   R2, R1
    iadd  R2, 4                         ; channel
    imul  R1, 20
    iadd  R1, V32SYNTH_SLOTS            ; voice
    mov   R8, 0
    mov   [R1], R8                      ; it leaves its track
    mov   [R1+15], R8
    mov   R8, R5
    ilt   R8, 1
    jf    R8, _v32synth_note_play
    call  _v32synth_release
    jmp   _v32synth_note_done
_v32synth_note_play:
    mov   R8, R5
    igt   R8, 127
    jt    R8, _v32synth_note_done
    mov   R8, R4                        ; volume 0..15
    ilt   R8, 0
    jf    R8, _v32synth_note_loud
    mov   R4, 0
_v32synth_note_loud:
    mov   R8, R4
    igt   R8, 15
    jf    R8, _v32synth_note_on_it
    mov   R4, 15
_v32synth_note_on_it:
    shl   R4, 16
    or    R5, R4
    call  _v32synth_note_on
    mov   R8, R3
    ilt   R8, 0
    jf    R8, _v32synth_note_gate
    mov   R3, 0
_v32synth_note_gate:
    mov   [R1+4], R3
    mov   R8, 0
    mov   [R1+3], R8
_v32synth_note_done:
    pop   R9
    pop   R8
    pop   R7
    pop   R5
    pop   R4
    pop   R3
    pop   R2
    pop   R1
    pop   R0
    ret

;-------------------------------------------------------------------------------------------------
; _synth_volume, _synth_volume_music, _synth_volume_sfx: R0 = 0..15
;-------------------------------------------------------------------------------------------------
_synth_volume:
    push  R0
    push  R1
    imax  R0, 0
    imin  R0, 15
    mov   R1, 15
    isub  R1, R0
    mov   [V32SYNTH_QUIET], R1
    pop   R1
    pop   R0
    ret
_synth_volume_music:
    push  R0
    push  R1
    imax  R0, 0
    imin  R0, 15
    mov   R1, 15
    isub  R1, R0
    mov   [V32SYNTH_QUIETM], R1
    pop   R1
    pop   R0
    ret
_synth_volume_sfx:
    push  R0
    push  R1
    imax  R0, 0
    imin  R0, 15
    mov   R1, 15
    isub  R1, R0
    mov   [V32SYNTH_QUIETS], R1
    pop   R1
    pop   R0
    ret
_synth_volume_voice:
    push  R0
    push  R1
    push  R2
    mov   R2, R0
    ilt   R2, 1
    jt    R2, _v32synth_volume_voice_done
    mov   R2, R0
    igt   R2, 12
    jt    R2, _v32synth_volume_voice_done
    imax  R1, 0
    imin  R1, 15
    mov   R2, 15
    isub  R2, R1
    isub  R0, 1
    imul  R0, 20
    iadd  R0, V32SYNTH_SLOTS
    mov   [R0+14], R2
_v32synth_volume_voice_done:
    pop   R2
    pop   R1
    pop   R0
    ret

;-------------------------------------------------------------------------------------------------
; _synth_init: every voice silent, the volume back to 15
;-------------------------------------------------------------------------------------------------
_synth_init:
    push  R1
    push  R2
    push  R3
    push  R8
    mov   R1, V32SYNTH_SLOTS
    mov   R2, 4
_v32synth_init_voice:
    call  _v32synth_silence
    out   SPU_Command, SPUCommand_StopSelectedChannel
    mov   R8, 0
    mov   [R1+14], R8
    mov   [R1+17], R8
    iadd  R1, 20
    iadd  R2, 1
    mov   R3, R2
    ilt   R3, 16
    jt    R3, _v32synth_init_voice
    mov   R3, 0
    mov   [V32SYNTH_QUIET], R3
    mov   [V32SYNTH_QUIETM], R3
    mov   [V32SYNTH_QUIETS], R3
    mov   [V32SYNTH_SFXNEXT], R3
    pop   R8
    pop   R3
    pop   R2
    pop   R1
    ret
