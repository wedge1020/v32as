; play.asm: a song, a sound effect and a note with the V32SYNTH player (tests/tone_tests.sh)
%title "tone test"
%sound SND_OWN "own.wav"

_main:
    call  _synth_init
    mov   R0, _t_tune
    call  _synth_play
    mov   R0, _t_coin
    call  _synth_sfx
    mov   R0, 12
    mov   R1, _t_lead
    mov   R2, 72
    mov   R3, 30
    mov   R4, 12
    call  _synth_note
    mov   R0, 8
    call  _synth_volume
    mov   R0, 0
    call  _synth_playing
    mov   R0, 1
    mov   R1, 0
    call  _synth_volume_voice
    mov   R0, 1
    mov   R1, 15
    call  _synth_volume_voice
_loop:
    call  _synth_update
    wait
    jmp   _loop

%tone t "test.tone"
%tone t2 "test.tone"
