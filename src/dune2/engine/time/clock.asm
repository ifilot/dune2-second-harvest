; The clock of the program: a timer callback that counts ticks for several
; purposes, and its counters.
;
; Resident segment 29FD (directory row 98), 0006..0051, data DS:6DB6..6DC9.
; One original source file, written in assembly; the names are assigned, not
; historical.
;
; driver_initialize (sounddrv.c) registers clock_advance as a timer callback
; with a rate of 60 hertz.
;
; Build: TASM.
.8086

_DATA segment word public 'DATA'
public _recording_ticks, _clock_ticks
public _clock_ui_ticks, _clock_game_ticks
public _clock_countdown, _clock_flags
_recording_ticks    dw 0                ; [DS:6DB6] every tick (keyboard.asm)
_clock_ticks        dd 0                ; [DS:6DB8] every tick
_clock_ui_ticks     dd 0                ; [DS:6DBC] ticks while flag bit 0 set
_clock_game_ticks   dd 0                ; [DS:6DC0] ticks while flag bit 1 set
_clock_countdown    dd 0                ; [DS:6DC4] down to 0, set by callers
_clock_flags        dw 0                ; [DS:6DC8] bits set by clock_flag_set
_DATA ends
DGROUP group _DATA

ROW098_TEXT segment byte public 'CODE'
assume cs:ROW098_TEXT
public _clock_start_noop, _clock_stop_noop, _clock_advance

; [29FD:0006] void far clock_start_noop(void)
; Does nothing. Called at the start of the program (startup.c).
_clock_start_noop proc far
    retf
_clock_start_noop endp

; [29FD:0007] void far clock_stop_noop(void)
; Does nothing. Called at the end of the program (shutdown.c).
_clock_stop_noop proc far
    retf
_clock_stop_noop endp

; [29FD:0008] void far clock_advance(void)
; Count one tick. As a timer callback it runs inside the timer interrupt. It
; keeps all registers, but not the flags.
assume ds:DGROUP
_clock_advance proc far
    push   ds
    push   ax
    mov    ax,seg _clock_flags
    mov    ds,ax

    ; The two clocks that can be stopped. Each shift moves the next flag
    ; bit into the carry.
    mov    ax,_clock_flags
    shr    ax,1                         ; bit 0: the clock of the screen
    jnc    ui_done
    add    word ptr _clock_ui_ticks,1
    adc    word ptr _clock_ui_ticks+2,0
ui_done:
    shr    ax,1                         ; bit 1: the clock of the game
    jnc    game_done
    add    word ptr _clock_game_ticks,1
    adc    word ptr _clock_game_ticks+2,0
game_done:

    ; The clocks that always run.
    inc    _recording_ticks
    add    word ptr _clock_ticks,1
    adc    word ptr _clock_ticks+2,0

    ; The countdown stops at 0.
    mov    ax,word ptr _clock_countdown
    or     ax,word ptr _clock_countdown+2
    jz     countdown_done
    sub    word ptr _clock_countdown,1
    sbb    word ptr _clock_countdown+2,0
countdown_done:
    pop    ax
    pop    ds
    retf
_clock_advance endp
ROW098_TEXT ends
end
