; Timers and sound drivers: up to sixteen periodic callbacks on the timer
; interrupt, a host for sound drivers loaded from files, and a driver of its
; own for VOC files and sound buffers.
;
; Resident segment 258B (directory row 76), 000E..18EA. One original source
; file, written in assembly; the names are assigned, not historical.
;
; Main data (all of it in the code segment, in front of the code)
;   timer_...       the timer slots: callback, its DS, state, elapsed time and
;                   period. Slots 0 to 15 are for the program; slot 16 calls
;                   the handler of IRQ 0 that was there before.
;   driver_...      the driver slots: command table, service timer, and
;                   whether the driver was initialized. The number of a slot
;                   is the handle that the callers use.
;   digi_...        the built-in driver, its description, and the player it
;                   works with: a resident program entered through INT 66h
;                   whose file has "DIGPAK" in its header
;   buffer_..., voc_..., transfer, remaining
;                   what the built-in driver is playing
;
; How the routines relate
;   Timers. timer_register installs timer_irq with the first timer. Every
;   change of a period goes through timer_set_period_raw to timer_recompute,
;   which makes the shortest period the period of the interrupt; timer_irq
;   counts it for each slot and calls the slots that are due.
;   Drivers. audio_driver_register enters a driver file in a slot. A driver
;   has a table of numbered commands. Most public routines audio_... only
;   load the number of a command and jump to audio_engine_dispatch, which
;   jumps to the routine of the driver.
;   Built-in driver. Its commands are the routines from digi_describe on, and
;   digi_stop and digi_shutdown. A sound is played in pieces of at most 32768
;   bytes: the player calls digi_voc_callback or digi_buffer_callback at the
;   end of a piece, and these start the next one. A player may need IRQ 0
;   for itself; then digi_release_timer gives it away before each piece and
;   digi_reclaim_timer takes it back afterwards.
;
; Build: TASM.
;
; PROC C with USES and arguments makes the stack frame and saves the
; registers; "call x c,a,b" pushes b, then a, and removes them after the
; call. The 8086 cannot push a constant: TASM writes PUSH AX, PUSH BP,
; MOV BP,SP, MOV [BP+2],constant, POP BP instead.
.8086
public _digi_version,_digi_command_table,_digi_description
public _audio_engine_lookup,_audio_engine_dispatch
public _timer_irq,_timer_reset,_timer_chain
public _timer_install_irq,_timer_restore_irq
public _timer_program_pit,_timer_set_tick,_timer_divide_u32
public _timer_recompute,_timer_initialize,_timer_release
public _digi_set_callback,_timer_get_divisor
public _digi_reclaim_timer,_digi_stop,_digi_shutdown
public _audio_driver_stop,_timer_release_all
public _audio_engine_shutdown,_timer_set_period_raw
public _timer_start,_timer_register,_timer_start_all
public _timer_pause,_timer_pause_all,_timer_set_frequency
public _timer_set_interval,_audio_engine_info
public _audio_driver_register,_audio_driver_unregister
public _audio_driver_initialize,_digi_release_timer
public _digi_buffer_distance,_digi_voc_block_type
public _digi_voc_marker,_digi_voc_sample_rate,_digi_convert
public _digi_play_chunk,_digi_voc_next_block,_digi_play_long
public _digi_voc_play_block,_digi_voc_callback
public _digi_buffer_ready,_digi_buffer_play
public _digi_buffer_callback,_digi_describe,_digi_detect
public _digi_open,_digi_voc_find,_digi_buffer_register
public _digi_buffer_get_state,_digi_voc_select
public _digi_voc_convert,_digi_buffer_convert
public _digi_play_start,_digi_get_play_state

SLOTS           equ 16                  ; timer slots, and also driver slots
CHAIN_SLOT      equ 16                  ; timer slot for the old handler
BIOS_PERIOD     equ 54925               ; microseconds for 65536 PIT counts
NO_TIMER        equ -1                  ; in place of the number of a slot
MILLION_LOW     equ 4240h               ; the two words of 1000000
MILLION_HIGH    equ 0Fh

; Values of timer_states.
TIMER_FREE      equ 0
TIMER_STOPPED   equ 1
TIMER_RUNNING   equ 2

; Hardware: the interrupt controller and the interval timer.
IRQ0_VECTOR         equ 8*4             ; address of the vector of INT 8
PIC_COMMAND         equ 20h
PIC_END_INTERRUPT   equ 20h
PIT_CHANNEL0        equ 40h
PIT_CONTROL         equ 43h
PIT_CHANNEL0_MODE3  equ 36h             ; two bytes, square wave, binary

; The first argument in the stack frame of a far routine, seen from SP on
; entry.
arg_slot        equ 4

; The driver commands that this file uses by number itself. The others appear
; only in the list of entries below.
COMMAND_DESCRIBE        equ 64h         ; return the description
COMMAND_DETECT          equ 65h
COMMAND_OPEN            equ 66h         ; initialize the device
COMMAND_SERVICE         equ 67h         ; periodic service, a timer callback
COMMAND_CLOSE           equ 68h
COMMAND_VOC_FIND        equ 78h
COMMAND_BUFFER_REGISTER equ 79h
COMMAND_BUFFER_STATE    equ 7Ah
COMMAND_VOC_SELECT      equ 7Bh
COMMAND_PLAY_STATE      equ 7Ch
COMMAND_PLAY_START      equ 7Dh
COMMAND_PLAY_STOP       equ 7Eh
COMMAND_VOC_CONVERT     equ 85h
COMMAND_BUFFER_CONVERT  equ 86h
COMMANDS_END            equ -1          ; behind the last command of a table

; Offset in the description of a driver (digi_description shows the form).
DESCRIPTION_RATE equ 14h                ; service rate in hertz
NO_SERVICE      equ -1                  ; no periodic service

; Request passed to the player in DS:SI.
play_request struc
play_data       dd ?
play_size       dw ?
play_busy       dd ?                    ; far pointer to a word
play_rate       dw ?                    ; hertz
play_request ends

; Sound buffer record of the callers.
sound_buffer struc
buffer_pack     dw ?                    ; pack code of the VOC block
buffer_time     dw ?                    ; time constant of the VOC block
buffer_data     dd ?
buffer_size     dd ?
sound_buffer ends

; Values of play_state and buffer_state.
STATE_READY     equ 0                   ; ready to be started
STATE_PLAYING   equ 2
STATE_DONE      equ 3                   ; ended, or nothing to play

; Values of buffer_mode: where the sound comes from.
SOURCE_VOC      equ 0
SOURCE_BUFFERS  equ 1

CHUNK           equ 8000h               ; most bytes for one request

; A VOC file. The word at VOC_FIRST_BLOCK is the offset of the first block.
; A block is a type byte, a length of three bytes and the data; the other
; offsets count from the start of the block.
VOC_FIRST_BLOCK equ 14h
VOC_LENGTH      equ 1
VOC_DATA        equ 4                   ; number of a marker, repeat count
VOC_TIME        equ 4                   ; sound block: time constant
VOC_PACK        equ 5                   ; sound block: pack code
VOC_SAMPLES     equ 6                   ; sound block: the samples
VOC_PACK_MASK   equ 15
VOC_NOT_PACKED  equ 0

; The types of a block.
BLOCK_END           equ 0               ; end of the file
BLOCK_SOUND         equ 1
BLOCK_CONTINUED     equ 2               ; samples at the rate set before
BLOCK_MARKER        equ 4
BLOCK_REPEAT        equ 6               ; repeat the blocks from here
BLOCK_REPEAT_END    equ 7
NO_MARKER       equ -1                  ; in place of the number of a marker
REPEAT_FOREVER  equ -1                  ; as a repeat count

; The player. Its two entries are far routines of a program with the origin
; 100h; the name is counted from the start of the file.
PLAYER_START    equ 100h
PLAYER_FINISH   equ 103h
PLAYER_NAME     equ 12
NAME_LENGTH     equ 78

; Its services, number in AX.
; GUESS: what they and the bits CAPS_ do is read from the way they are used
; here; the player is not part of the program.
PLAYER_INTERRUPT equ 66h
HOST_PLAY       equ 0688h               ; convert and play a request
HOST_CONVERT    equ 068Ah               ; convert a request in place
HOST_PLAY_RAW   equ 068Bh               ; play a converted request
HOST_CAPS       equ 068Ch               ; returns the bits CAPS_ in AX
HOST_CALLBACK   equ 068Eh               ; DX:BX is called after a request
HOST_STOP       equ 068Fh
HOST_SET_PIT    equ 0693h               ; DX = divisor of the timer
CAPS_CONVERTS   equ 2                   ; has a form of samples of its own
CAPS_OWN_TIMER  equ 8                   ; the player takes over IRQ 0
CAPS_SHARED     equ 10h                 ; but accepts a divisor instead

; Many routines work with interrupts disabled: they begin with PUSHF, CLI and
; end with this macro, which takes the flags back without POPF. OR BH,0 ends
; in the bytes CF 00, and CF is IRET. The call into its middle pops IP, CS
; and FLAGS and continues behind the call.
restore_flags macro
    local  iret_byte
    or     bh,0
iret_byte equ $-2
    push   cs
    call   near ptr iret_byte
endm

; ptrseg:ptroff += high:low, normalized to an offset of 0 to 15. Works out
; CX:BX = ptrseg * 16 + ptroff + high:low and splits it again.
advance macro ptrseg,ptroff,low,high
    push   bx
    push   cx
    mov    bx,ptrseg
    xor    cx,cx
    rept 4
    shl    bx,1
    rcl    cx,1
    endm
    add    bx,ptroff
    adc    cx,0
    add    bx,low
    adc    cx,high
    mov    ptroff,bx
    and    ptroff,0Fh
    rept 4
    shr    cx,1
    rcr    bx,1
    endm
    mov    ptrseg,bx
    pop    cx
    pop    bx
endm

; A public routine that sends one command to the driver in the slot given as
; its first argument.
command macro name,number
public name
name label far
    mov    ax,number
    jmp    near ptr _audio_engine_dispatch
endm

SOUND_TEXT segment word public 'CODE'
assume cs:SOUND_TEXT

;---------------------------------------------------------------------------
; Timer state. A dword array is indexed with slot*4, a word array with slot*2.
timer_count         dw 0                ; [258B:000E] slots in use, without 16
timer_irq_busy      dw 0                ; [258B:0010] 1 while timer_irq runs
timer_callbacks     dd SLOTS+1 dup (0)  ; [258B:0012]
timer_data_segments dw SLOTS+1 dup (0)  ; [258B:0056] DS for the callback
timer_states        dw SLOTS+1 dup (0)  ; [258B:0078] TIMER_
timer_elapsed       dd SLOTS+1 dup (0)  ; [258B:009A] microseconds
timer_periods       dd SLOTS+1 dup (0)  ; [258B:00DE] microseconds
tick_period         dd 0                ; [258B:0122] between two interrupts
old_irq0            dd 0                ; [258B:0126] vector found at the start
timer_current       dw 0                ; [258B:012A] slot timer_irq is at
shortest_period     dd 0                ; [258B:012C] used by timer_recompute
pit_divisor         dw 0                ; [258B:0130] last one set, 0 = 65536

; Driver state.
driver_tables       dd SLOTS dup (0)    ; [258B:0132] command table, 0 = free
driver_timers       dw SLOTS dup (0)    ; [258B:0172] service timer
driver_ready        dw SLOTS dup (0)    ; [258B:0192] 1 = initialized
                    dw 2 dup (0)        ; [258B:01B2] not used
scan_slot           dw 0                ; [258B:01B6] slot a loop is at
                    dw 2 dup (0)        ; [258B:01B8] not used
initialize_timer    dw 0                ; [258B:01BC] timer being set up

; The stack of the interrupt handler, with a guard below it that every
; interrupt checks.
stack_guard         db 'Test'           ; [258B:01BE]
irq_stack           dw 256 dup (0)      ; [258B:01C2]
irq_stack_top       label word
irq_saved_ss        dw 0                ; [258B:03C2] stack of the program
irq_saved_sp        dw 0                ; [258B:03C4]

;---------------------------------------------------------------------------
; The built-in driver.
_digi_version label word
digi_version        dw 0D3h             ; [258B:03C6] newest driver accepted

; [258B:03C8] Its command table: command, offset of the routine.
_digi_command_table label word
digi_command_table  label word
    dw     COMMAND_DESCRIBE,offset _digi_describe
    dw     COMMAND_DETECT,offset _digi_detect
    dw     COMMAND_OPEN,offset _digi_open
    dw     COMMAND_CLOSE,offset _digi_shutdown
    dw     COMMAND_VOC_SELECT,offset _digi_voc_select
    dw     COMMAND_PLAY_START,offset _digi_play_start
    dw     COMMAND_PLAY_STOP,offset _digi_stop
    dw     COMMAND_PLAY_STATE,offset _digi_get_play_state
    dw     COMMAND_VOC_FIND,offset _digi_voc_find
    dw     COMMAND_BUFFER_REGISTER,offset _digi_buffer_register
    dw     COMMAND_BUFFER_STATE,offset _digi_buffer_get_state
    dw     COMMAND_VOC_CONVERT,offset _digi_voc_convert
    dw     COMMAND_BUFFER_CONVERT,offset _digi_buffer_convert
    dw     COMMANDS_END

; [258B:03FE] Its description, the result of COMMAND_DESCRIBE.
_digi_description label word
digi_description    dw 0D2h             ; version
                    dw 2                ; kind: 2 samples, 3 music; no reader
                    db 'VOC',0          ; suffix of the data files
                    dw offset digi_device_name
digi_description_name_segment dw 0      ; [258B:0408] CS, by digi_describe
                    dw -1,-1,-1,-1      ; port, IRQ, DMA, IRQ again
digi_description_rate dw 0              ; [258B:0412] service rate
                    dw 0                ; no reader; 20 in MT32MPU.ADV, 0 in
                                        ; the other drivers

digi_device_name    db 80 dup (0)       ; [258B:0416] name from the player
digi_entry          dd 0                ; [258B:0466] address for a far call
digi_slot           dw 0                ; [258B:046A] its slot; only ever -1
digi_registered     dw 0                ; [258B:046C] a player is registered
digi_probed         dw 0                ; [258B:046E] it has been started
digi_image          dd 0                ; [258B:0470] the player, see register
digi_capabilities   dw 0                ; [258B:0474] CAPS_

; What is being played. The pairs of words belong to the sound buffers 0 and
; 1 and are indexed with number*2.
audio_play_request     play_request <0,0,0,0>   ; [258B:0476]
audio_convert_request  play_request <0,0,0,0>   ; [258B:0482]
buffer_data_low     dw 0,0              ; [258B:048E]
buffer_data_high    dw 0,0              ; [258B:0492]
buffer_size_low     dw 0,0              ; [258B:0496]
buffer_size_high    dw 0,0              ; [258B:049A]
buffer_rate         dw 0,0              ; [258B:049E] VOC time constants
buffer_state        dw 0,0              ; [258B:04A2] STATE_
buffer_mode         dw 0                ; [258B:04A6] SOURCE_
play_state          dw 0                ; [258B:04A8] STATE_
active_buffer       dw 0                ; [258B:04AA] number*2 of the buffer
voc_block           dd 0                ; [258B:04AC] current block
voc_repeat_block    dd 0                ; [258B:04B0] first block to repeat
voc_repeat_count    dw 0                ; [258B:04B4] repeats left
transfer            dd 0                ; [258B:04B6] next sample to play
remaining           dd 0                ; [258B:04BA] bytes from there on
                    dw 0                ; [258B:04BE] not used
digi_busy           dw 0                ; [258B:04C0] for the player only
digi_timer          dw 0                ; [258B:04C2] timer of digi_open
irq_claimed         dw 0                ; [258B:04C4] 0 while the player
                                        ; may have IRQ 0

;---------------------------------------------------------------------------
; Drivers and their commands.

; [258B:04C6] Find the routine of a driver for a command. Near, called
; with registers:
;
;   BX       driver slot
;   AX       command number
;   returns  DX:AX = far address of the routine, or 0 when the slot is out
;            of range or empty or the driver has no such command
;
; BX and CX are changed. The table of a driver holds pairs of words, the
; command and the offset of its routine in the segment of the table.
_audio_engine_lookup proc near
    push   es
    cmp    bx,SLOTS
    jae    lookup_empty
    shl    bx,1
    shl    bx,1

    ; ES:BX = command table of the driver.
    les    bx,dword ptr cs:driver_tables[bx]
    mov    cx,es
    or     cx,bx
    je     lookup_empty
lookup_scan:
    ; Compare each entry; the end of the table is an entry too, so a
    ; command of -1 finds it.
    mov    cx,word ptr es:[bx]
    cmp    cx,ax
    je     lookup_found
    add    bx,4
    cmp    cx,COMMANDS_END
    jne    lookup_scan
    mov    ax,0
    mov    dx,0
    pop    es
    ret
lookup_empty:
    mov    ax,0
    mov    dx,0
    pop    es
    ret
lookup_found:
    mov    ax,word ptr es:[bx+2]
    mov    dx,es
    pop    es
    ret
_audio_engine_lookup endp

; [258B:0502] Jump to the routine of a driver for the command in AX. The
; driver slot is the first argument on the stack. The routine finds the
; frame as if the caller had called it, and returns to that caller. When
; there is no such routine the call returns at once with DX:AX = 0.
_audio_engine_dispatch proc far
    mov    bx,sp
    mov    bx,word ptr ss:[bx+arg_slot]
    call   _audio_engine_lookup
    cmp    ax,0
    jne    dispatch_found
    cmp    dx,0
    je     dispatch_missing
dispatch_found:
    ; Push the address of the routine and "return" to it.
    push   dx
    push   ax
    retf
dispatch_missing:
    retf
_audio_engine_dispatch endp

;---------------------------------------------------------------------------
; The timers.

; [258B:0519] The handler of IRQ 0. It adds the period of the interrupt to
; the elapsed time of every running slot and calls the slots that are due,
; each once, unless a callback changes the period of the interrupt: then
; the loop starts over with slot 0. The callbacks run on a stack of this
; module, with the direction flag clear and DS as it was when the slot was
; registered. An interrupt that arrives while the handler is active is
; only acknowledged.
;
; ORIGINAL: when the guard below the stack has been overwritten the handler
; never returns, but repeats INT 3 with interrupts enabled.
_timer_irq label far
    cmp    cs:timer_irq_busy,0
    je     irq_enter
    jmp    near ptr irq_acknowledge
irq_enter:
    mov    cs:timer_irq_busy,1
    cld
    push   ax
    push   bx
    push   cx
    push   dx
    push   si
    push   di
    push   bp
    push   es
    push   ds

    ; Change to the stack of this module.
    mov    cs:irq_saved_ss,ss
    mov    cs:irq_saved_sp,sp
    mov    ax,cs
    mov    ss,ax
    mov    sp,offset irq_stack_top

    ; For each slot: elapsed += tick_period; when that reaches the period,
    ; take the period off and call the callback. What is left over stays,
    ; so no time is lost.
    mov    cs:timer_current,0
irq_slot:
    mov    si,cs:timer_current
    shl    si,1
    cmp    cs:timer_states[si],TIMER_RUNNING
    jne    irq_next
    mov    ds,cs:timer_data_segments[si]
    shl    si,1
    mov    ax,word ptr cs:timer_elapsed[si]
    mov    dx,word ptr cs:timer_elapsed[si+2]
    add    ax,word ptr cs:tick_period
    adc    dx,word ptr cs:tick_period+2
    cmp    dx,word ptr cs:timer_periods[si+2]
    jb     irq_not_due
    ja     irq_due
    cmp    ax,word ptr cs:timer_periods[si]
    jae    irq_due
irq_not_due:
    mov    word ptr cs:timer_elapsed[si],ax
    mov    word ptr cs:timer_elapsed[si+2],dx
    jmp    short irq_next
irq_due:
    ; the period is over
    sub    ax,word ptr cs:timer_periods[si]
    sbb    dx,word ptr cs:timer_periods[si+2]
    mov    word ptr cs:timer_elapsed[si],ax
    mov    word ptr cs:timer_elapsed[si+2],dx
    call   dword ptr cs:timer_callbacks[si]
irq_next:
    ; A callback that changes the period of the interrupt sets
    ; timer_current to -1; the loop then starts over with slot 0.
    inc    cs:timer_current
    cmp    cs:timer_current,CHAIN_SLOT
    jbe    irq_slot

    ; Back to the stack of the program.
    mov    ss,cs:irq_saved_ss
    mov    sp,cs:irq_saved_sp
    pop    ds
    pop    es
    pop    bp
    pop    di
    pop    si
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    cs:timer_irq_busy,0
irq_acknowledge:
    push   ax
    mov    al,PIC_END_INTERRUPT
    out    PIC_COMMAND,al
    pop    ax

    ; Is the guard "Test" below the stack still there?
    cmp    word ptr cs:stack_guard,'eT'
    jne    irq_overflow
    cmp    word ptr cs:stack_guard+2,'ts'
    jne    irq_overflow
    iret
irq_overflow:                           ; the stack was too small: halt
    sti
    int    3
    jmp    short irq_overflow

; [258B:05F0] void near timer_reset(void)
; Free all slots and forget their periods and elapsed times. ES is changed.
_timer_reset proc c near uses ds si di
    pushf
    cli
    cld

    ; A period that no slot has, so that timer_recompute sees a change.
    mov    word ptr cs:tick_period,-1
    mov    word ptr cs:tick_period+2,-1
    push   cs
    pop    es
    mov    di,offset timer_states
    mov    cx,SLOTS+1
    mov    ax,0
    rep stosw
    mov    di,offset timer_elapsed
    mov    cx,2*(SLOTS+1)
    rep stosw
    mov    di,offset timer_periods
    mov    cx,2*(SLOTS+1)
    rep stosw
    restore_flags
    ret
_timer_reset endp

; [258B:062C] The callback of slot 16: call the old handler of IRQ 0 as an
; interrupt would.
;
; ORIGINAL: it is called far but returns near, so the word with the segment
; stays on the stack. That is harmless: slot 16 is the last one, and the
; interrupt handler then takes back the stack it came with.
_timer_chain proc near
    pushf
    call   dword ptr cs:old_irq0
    ret
_timer_chain endp

; [258B:0633] void near timer_install_irq(void)
; Save the vector of IRQ 0 as the callback behind slot 16 and put timer_irq
; in its place.
_timer_install_irq proc c near uses ds si di es
    pushf
    cli
    mov    ax,0
    mov    es,ax
    mov    bx,es:[IRQ0_VECTOR]
    mov    es,es:[IRQ0_VECTOR+2]
    mov    word ptr cs:old_irq0,bx
    mov    word ptr cs:old_irq0+2,es

    ; timer_chain becomes the callback of slot 16.
    mov    bx,offset _timer_chain
    mov    word ptr cs:timer_callbacks+4*CHAIN_SLOT,bx
    mov    word ptr cs:timer_callbacks+4*CHAIN_SLOT+2,cs

    ; The new vector.
    mov    ax,cs
    mov    ds,ax
    mov    dx,offset _timer_irq
    mov    ax,0
    mov    es,ax
    mov    es:[IRQ0_VECTOR],dx
    mov    es:[IRQ0_VECTOR+2],ds
    restore_flags
    ret
_timer_install_irq endp

; [258B:0681] void near timer_restore_irq(void)
; Put the saved vector of IRQ 0 back.
_timer_restore_irq proc c near uses ds si di es
    pushf
    cli

    ; A handler that is active goes on with slot 0.
    mov    cs:timer_current,-1
    mov    dx,word ptr cs:old_irq0
    mov    ds,word ptr cs:old_irq0+2
    mov    ax,0
    mov    es,ax
    mov    es:[IRQ0_VECTOR],dx
    mov    es:[IRQ0_VECTOR+2],ds
    restore_flags
    ret
_timer_restore_irq endp

; [258B:06B3] void near timer_program_pit(unsigned divisor)
; Set the rate of IRQ 0: channel 0 of the interval timer counts divisor
; periods of its clock from one interrupt to the next; 0 stands for 65536.
_timer_program_pit proc c near uses ds si di, divisor:word
    pushf
    cli
    mov    al,PIT_CHANNEL0_MODE3
    out    PIT_CONTROL,al
    mov    ax,divisor
    mov    cs:pit_divisor,ax
    jmp    short pit_low                ; a short delay
pit_low:
    out    PIT_CHANNEL0,al
    mov    al,ah
    jmp    short pit_high               ; a short delay
pit_high:
    out    PIT_CHANNEL0,al
    restore_flags
    ret
_timer_program_pit endp

; [258B:06DC] void near timer_set_tick(unsigned microseconds)
; Set the time between two interrupts. One count of the interval timer is
; 0.8380 microseconds; from 54925 microseconds on the divisor is 65536.
_timer_set_tick proc c near uses ds si di, microseconds:word
    mov    ax,0
    cmp    microseconds,BIOS_PERIOD
    jae    tick_ready

    ; Divisor = microseconds * 10000 / 8380.
    mov    ax,microseconds
    mov    bx,8380
    mov    cx,10000
    mul    cx
    div    bx
tick_ready:
    call   _timer_program_pit c,ax
    ret
_timer_set_tick endp

; [258B:0705] unsigned long near timer_divide_u32(unsigned long dividend,
;                                                 unsigned long divisor)
; The remainder is dropped. A divisor of 0 causes a divide error.
_timer_divide_u32 proc c near uses ds si di, dividend:dword, divisor:dword
    ; DX:AX = dividend, CX:BX = divisor. The short way needs both high
    ; words to be 0.
    mov    ax,word ptr dividend
    mov    dx,word ptr dividend+2
    mov    bx,word ptr divisor
    mov    cx,word ptr divisor+2
    or     cx,cx
    jne    divide_long
    or     dx,dx
    je     divide_short
    or     bx,bx
    je     divide_short                 ; causes the divide error
divide_long:
    ; Shift and subtract, 32 steps: DI:SI:DX:AX moves left one bit at a
    ; time, BP:BX is taken from DI:SI where it fits, and the bits of the
    ; quotient come in at the right.
    mov    bp,cx
    mov    cx,32
    xor    di,di
    xor    si,si
divide_step:
    shl    ax,1
    rcl    dx,1
    rcl    si,1
    rcl    di,1
    cmp    di,bp
    jb     divide_no_bit
    ja     divide_bit
    cmp    si,bx
    jb     divide_no_bit
divide_bit:
    sub    si,bx
    sbb    di,bp
    inc    ax
divide_no_bit:
    loop   divide_step
    jmp    short divide_done
divide_short:
    div    bx
    xor    dx,dx
divide_done:
    ret
_timer_divide_u32 endp

; [258B:0750] void near timer_recompute(void)
; Make the shortest period of all slots in use, running or stopped, the
; period of the interrupt. Slot 16 is in use as long as any timer is, so
; the period is never longer than 54925 microseconds and fits a word. ES is
; changed when the period changes.
;
; DEFECT: when the period changes, the elapsed time of all slots starts
; from 0 again. A slot that was registered but not given a period (digi_open
; leaves such a slot) counts too, with the period it held before. After
; timer_reset that is 0: then nothing is added to the elapsed times any more
; and no timer with a period is called.
_timer_recompute proc c near uses ds si di
    pushf
    cli
    cld

    ; Find the shortest period of the slots that are not free.
    mov    word ptr cs:shortest_period,-1
    mov    word ptr cs:shortest_period+2,-1
    mov    si,0
shortest_slot:
    mov    bx,si
    shl    bx,1
    cmp    cs:timer_states[bx],TIMER_FREE
    je     shortest_next
    shl    bx,1
    mov    ax,word ptr cs:timer_periods[bx]
    mov    dx,word ptr cs:timer_periods[bx+2]
    cmp    dx,word ptr cs:shortest_period+2
    jb     shortest_found
    ja     shortest_next
    cmp    ax,word ptr cs:shortest_period
    jae    shortest_next
shortest_found:
    mov    word ptr cs:shortest_period,ax
    mov    word ptr cs:shortest_period+2,dx
shortest_next:
    inc    si
    cmp    si,CHAIN_SLOT
    jbe    shortest_slot

    ; Is it the period of the interrupt already?
    mov    ax,word ptr cs:shortest_period
    mov    dx,word ptr cs:shortest_period+2
    cmp    ax,word ptr cs:tick_period
    jne    period_changed
    cmp    dx,word ptr cs:tick_period+2
    je     period_same
period_changed:
    ; No: set the timer and clear the elapsed time of every slot.
    mov    cs:timer_current,-1
    mov    word ptr cs:tick_period,ax
    mov    word ptr cs:tick_period+2,dx
    call   _timer_set_tick c,ax
    push   cs
    pop    es
    mov    di,offset timer_elapsed
    mov    cx,2*(SLOTS+1)
    mov    ax,0
    rep stosw
period_same:
    restore_flags
    ret
_timer_recompute endp

; [258B:07E4] void far timer_initialize(void)
; Empty the driver slots and set the count of timers to 0. The timer slots
; themselves are cleared when the first timer is registered.
_timer_initialize proc c far uses ds si di es
    pushf
    cli
    mov    cs:timer_count,0
    mov    cs:timer_irq_busy,0
    mov    cs:digi_registered,0
    cld
    mov    ax,cs
    mov    es,ax
    mov    di,offset driver_tables
    mov    cx,2*SLOTS
    mov    ax,0
    rep stosw
    mov    di,offset driver_timers
    mov    cx,SLOTS
    mov    ax,NO_TIMER
    rep stosw
    mov    di,offset driver_ready
    mov    cx,SLOTS
    mov    ax,0
    rep stosw
    restore_flags
    ret
_timer_initialize endp

; [258B:0831] void far timer_release(int timer)
; Free a timer slot; -1 and a free slot are ignored. With the last timer
; the interval timer goes back to 65536 counts and IRQ 0 to its old handler.
;
; ORIGINAL: the period of the interrupt is not computed again when other
; timers remain.
_timer_release proc c far uses ds si di, timer:word
    pushf
    cli
    mov    bx,timer
    cmp    bx,NO_TIMER
    je     release_timer_done
    shl    bx,1
    cmp    cs:timer_states[bx],TIMER_FREE
    je     release_timer_done
    mov    cs:timer_states[bx],TIMER_FREE
    dec    cs:timer_count
    jne    release_timer_done

    ; That was the last timer.
    call   _timer_program_pit c,0
    call   _timer_restore_irq
release_timer_done:
    restore_flags
    ret
_timer_release endp

; [258B:0878] void far digi_set_callback(void far *routine)
; Tell the player which routine to call when a request has ended; a null
; pointer for none.
_digi_set_callback proc c far uses ds si di, routine:dword
    mov    ax,cs
    mov    ds,ax
    mov    bx,word ptr routine
    mov    dx,word ptr routine+2
    mov    ax,HOST_CALLBACK
    int    PLAYER_INTERRUPT
    ret
_digi_set_callback endp

; [258B:0892] unsigned far timer_get_divisor(void)
; The current divisor of the interval timer, 0 for 65536.
_timer_get_divisor proc c far uses ds si di
    pushf
    cli
    mov    ax,cs:pit_divisor
    restore_flags
    ret
_timer_get_divisor endp

; [258B:08A6] void far digi_reclaim_timer(void)
; Take IRQ 0 back from the player after a sound: set the rate and install
; the handler again. Only for a player that takes IRQ 0 over and cannot
; share it, while a timer is in use, and only when IRQ 0 was given away.
_digi_reclaim_timer proc c far uses ds si di
    test   cs:digi_capabilities,CAPS_OWN_TIMER
    je     reclaim_done
    test   cs:digi_capabilities,CAPS_SHARED
    jne    reclaim_done
    cmp    cs:timer_count,0
    je     reclaim_done
    cmp    cs:irq_claimed,0
    jne    reclaim_done
    call   _timer_get_divisor
    call   _timer_program_pit c,ax
    call   _timer_install_irq
    mov    cs:irq_claimed,1
reclaim_done:
    ret
_digi_reclaim_timer endp

; [258B:08E4] void far digi_stop(int slot)
; Command 7Eh of the built-in driver: remove the callback and stop the
; sound. The play state becomes ready, both sound buffers done. The argument
; is not read; digi_shutdown calls the routine without one.
_digi_stop proc c far uses ds si di
    mov    cs:play_state,STATE_READY
    call   _digi_set_callback c,0,0
    mov    ax,HOST_STOP
    int    PLAYER_INTERRUPT
    mov    cs:buffer_state,STATE_DONE
    mov    cs:buffer_state+2,STATE_DONE
    call   _digi_reclaim_timer
    ret
_digi_stop endp

; [258B:0924] void far digi_shutdown(int slot, ...)
; Command 68h of the built-in driver: stop the sound, call the end routine
; of the player and release the timer that digi_open took.
_digi_shutdown proc c far uses ds si di es, slot:word
    call   _digi_stop
    les    di,dword ptr cs:digi_image
    mov    word ptr cs:digi_entry+2,es
    add    di,PLAYER_FINISH
    mov    word ptr cs:digi_entry,di
    call   dword ptr cs:digi_entry
    call   _timer_release c,cs:digi_timer
    ret
_digi_shutdown endp

; [258B:0959] void far audio_driver_stop(int handle, void *text)
; Release the service timer of an initialized driver and send it command
; 68h. The arguments stay on the stack for the driver, which is entered
; with a jump. Nothing happens for a driver that is not initialized.
_audio_driver_stop proc far
    mov    bx,sp
    mov    bx,word ptr ss:[bx+arg_slot]
    cmp    bx,SLOTS
    jae    stop_done
    shl    bx,1

    ; Clear the mark "initialized" and look at what it was.
    mov    dx,0
    xchg   cs:driver_ready[bx],dx
    cmp    dx,0
    je     stop_done
    mov    dx,cs:driver_timers[bx]
    cmp    dx,NO_TIMER
    je     stop_dispatch
    call   _timer_release c,dx
stop_dispatch:
    mov    ax,COMMAND_CLOSE
    jmp    near ptr _audio_engine_dispatch
stop_done:
    retf
_audio_driver_stop endp

; [258B:098C] void far timer_release_all(void)
; Release the timers 15 down to 0.
_timer_release_all proc c far uses ds si di
    pushf
    cli
    mov    si,SLOTS-1
release_next:
    call   _timer_release c,si
    dec    si
    jge    release_next
    restore_flags
    ret
_timer_release_all endp

; [258B:09AA] void far audio_engine_shutdown(void far *text)
; Release the service timer of every registered driver, send command 68h
; with the given text to those that are initialized, and release all
; timers. Nothing in the program calls it.
;
; ORIGINAL: the service timer of a driver is released here and then again by
; audio_driver_stop, where the slot is already free.
_audio_engine_shutdown proc c far uses ds si di, text:dword
    pushf
    cli
    mov    cs:scan_slot,0
shutdown_next:
    ; DX = service timer of the slot; an empty slot has no table.
    mov    si,cs:scan_slot
    shl    si,1
    mov    dx,cs:driver_timers[si]
    shl    si,1
    mov    ax,word ptr cs:driver_tables[si]
    or     ax,word ptr cs:driver_tables[si+2]
    je     shutdown_skip
    cmp    dx,NO_TIMER
    je     shutdown_stop
    call   _timer_release c,dx
shutdown_stop:
    call   _audio_driver_stop c,cs:scan_slot,text
shutdown_skip:
    inc    cs:scan_slot
    cmp    cs:scan_slot,SLOTS
    jne    shutdown_next
    call   _timer_release_all
    restore_flags
    ret
_audio_engine_shutdown endp

; [258B:0A0F] void far timer_set_period_raw(int timer,
;                                           unsigned long microseconds)
; Set the period of a timer. Its elapsed time starts from 0; the slot counts
; as stopped while the period of the interrupt is computed again.
_timer_set_period_raw proc c far uses ds si di, timer:word, period:dword
    pushf
    cli
    mov    bx,timer
    shl    bx,1
    mov    ax,cs:timer_states[bx]
    push   ax
    mov    cs:timer_states[bx],TIMER_STOPPED
    shl    bx,1
    mov    ax,word ptr period
    mov    dx,word ptr period+2
    mov    word ptr cs:timer_periods[bx],ax
    mov    word ptr cs:timer_periods[bx+2],dx
    mov    word ptr cs:timer_elapsed[bx],0
    mov    word ptr cs:timer_elapsed[bx+2],0
    call   _timer_recompute

    ; Back to the state it had.
    pop    ax
    mov    bx,timer
    shl    bx,1
    mov    cs:timer_states[bx],ax
    restore_flags
    ret
_timer_set_period_raw endp

; [258B:0A63] void far timer_start(int timer)
; Let a stopped timer run. A free slot stays free.
_timer_start proc c far uses ds si di, timer:word
    pushf
    cli
    mov    bx,timer
    shl    bx,1
    cmp    cs:timer_states[bx],TIMER_STOPPED
    jne    start_timer_done
    mov    cs:timer_states[bx],TIMER_RUNNING
start_timer_done:
    restore_flags
    ret
_timer_start endp

; [258B:0A8B] int far timer_register(void *callback)
; Take a free timer slot, in the stopped state. The caller sets the period.
;
;   returns  the slot, 0 to 15, or -1 when none is free
;
; The callback is a far routine without arguments; it gets the DS of the
; caller of this routine. The first timer also installs the interrupt
; handler and starts slot 16, which keeps the old handler at its rate.
_timer_register proc c far uses ds si di, callback:dword
    pushf
    cli
    mov    cx,ds
    mov    bx,0
find_timer:
    cmp    cs:timer_states[bx],TIMER_FREE
    je     timer_found
    add    bx,2
    cmp    bx,2*SLOTS
    jb     find_timer
    mov    ax,NO_TIMER
    jmp    short register_timer_done
timer_found:
    ; AX = number of the slot; BX counts two for each.
    mov    ax,bx
    shr    ax,1
    mov    cs:timer_states[bx],TIMER_STOPPED
    mov    cs:timer_data_segments[bx],cx
    shl    bx,1
    lds    si,callback
    mov    word ptr cs:timer_callbacks[bx],si
    mov    word ptr cs:timer_callbacks[bx+2],ds
    inc    cs:timer_count
    cmp    cs:timer_count,1
    jne    register_timer_done

    ; The first timer: clear all slots, take IRQ 0 and start slot 16 with
    ; the period of the BIOS clock. timer_reset has freed the new slot
    ; too, so its state is set once more.
    push   ax
    call   _timer_reset
    mov    cs:timer_states+2*CHAIN_SLOT,TIMER_STOPPED
    call   _timer_install_irq
    call   _timer_set_period_raw c,CHAIN_SLOT,BIOS_PERIOD,0
    call   _timer_start c,CHAIN_SLOT
    pop    ax
    mov    bx,ax
    shl    bx,1
    mov    cs:timer_states[bx],TIMER_STOPPED
register_timer_done:
    restore_flags
    ret
_timer_register endp

; [258B:0B35] void far timer_start_all(void)
; Start the timers 15 down to 0 that are stopped. Nothing in the program calls
; it.
_timer_start_all proc c far uses ds si di
    pushf
    cli
    mov    si,SLOTS-1
start_next:
    call   _timer_start c,si
    dec    si
    jge    start_next
    restore_flags
    ret
_timer_start_all endp

; [258B:0B53] void far timer_pause(int timer)
; Stop a running timer. Its elapsed time is kept.
_timer_pause proc c far uses ds si di, timer:word
    pushf
    cli
    mov    bx,timer
    shl    bx,1
    cmp    cs:timer_states[bx],TIMER_RUNNING
    jne    pause_done
    mov    cs:timer_states[bx],TIMER_STOPPED
pause_done:
    restore_flags
    ret
_timer_pause endp

; [258B:0B7B] void far timer_pause_all(void)
; Stop the timers 15 down to 0 that are running. Nothing in the program calls
; it.
_timer_pause_all proc c far uses ds si di
    pushf
    cli
    mov    si,SLOTS-1
pause_next:
    call   _timer_pause c,si
    dec    si
    jge    pause_next
    restore_flags
    ret
_timer_pause_all endp

; [258B:0B99] void far timer_set_frequency(int timer, long rate)
; Set the period of a timer from a rate in hertz.
_timer_set_frequency proc c far uses ds si di, timer:word, hertz:dword
    pushf
    cli
    call   _timer_divide_u32 c,MILLION_LOW,MILLION_HIGH,hertz
    call   _timer_set_period_raw c,timer,ax,dx
    restore_flags
    ret
_timer_set_frequency endp

; [258B:0BD9] void far timer_set_interval(int timer, unsigned pit_count)
; Set the period of a timer from a divisor of the interval timer, whose
; clock runs at 1.1932 MHz; 0 stands for 65536. Nothing in the program calls
; it.
_timer_set_interval proc c far uses ds si di, timer:word, pit_count:word
    pushf
    cli
    cmp    pit_count,0
    jne    convert_interval
    mov    ax,BIOS_PERIOD
    mov    dx,0
    jmp    short interval_ready
convert_interval:
    ; Microseconds = count * 10000 / 11932.
    mov    ax,10000
    mov    bx,11932
    mul    pit_count
    div    bx
    mov    dx,0
interval_ready:
    call   _timer_set_period_raw c,timer,ax,dx
    restore_flags
    ret
_timer_set_interval endp

;---------------------------------------------------------------------------
; Registration of drivers.

; [258B:0C15] struct engine_info *audio_engine_info(int handle)
; Command 64h: ask a driver for its description (see digi_description).
; The driver also receives the far address of timer_get_divisor.
_audio_engine_info proc c far slot:word
    ; The arguments of the driver: slot, address of timer_get_divisor.
    push   seg _timer_get_divisor
    push   offset _timer_get_divisor
    push   slot
    mov    ax,COMMAND_DESCRIBE
    call   _audio_engine_dispatch
    add    sp,6
    ret
_audio_engine_info endp

; [258B:0C3B] int far audio_driver_register(void *image)
; Take a driver slot for a driver file in memory.
;
;   returns  the slot, or -1 when none is free or the image is refused
;
; Two kinds of image are accepted. A loadable driver has "Copy" at offset 2,
; and its first word is the distance to its command table. A player has
; "DIGPAK" at offset 3; the built-in driver is entered in the slot, and
; drives it through INT 66h. Only one player is accepted.
;
; DEFECT: a loadable driver that is refused, because it is newer than
; digi_version or gives no description, stays in its slot.
_audio_driver_register proc c far uses ds si di es, image:dword
    pushf
    cli
    mov    cs:scan_slot,0
find_free_slot:
    mov    si,cs:scan_slot
    shl    si,1
    shl    si,1
    mov    ax,word ptr cs:driver_tables[si]
    or     ax,word ptr cs:driver_tables[si+2]
    je     slot_is_free
    inc    cs:scan_slot
    cmp    cs:scan_slot,SLOTS
    jne    find_free_slot
    mov    ax,-1
    jmp    short register_done
slot_is_free:
    ; "DIGPAK" at offset 3?
    les    di,image
    cmp    word ptr es:[di+3],'ID'
    jne    not_digpak
    cmp    word ptr es:[di+5],'PG'
    jne    not_digpak
    cmp    word ptr es:[di+7],'KA'
    je     is_digpak
not_digpak:
    ; "Copy" at offset 2? Then enter its command table and ask for its
    ; description, which starts with the version.
    mov    ax,-1
    cmp    word ptr es:[di+2],'oC'
    jne    register_done
    cmp    word ptr es:[di+4],'yp'
    jne    register_done
    add    di,word ptr es:[di]
    mov    word ptr cs:driver_tables[si],di
    mov    word ptr cs:driver_tables[si+2],es
    call   _audio_engine_info c,cs:scan_slot
    mov    es,dx
    mov    di,ax
    or     dx,ax
    mov    ax,-1
    je     register_done
    mov    dx,word ptr es:[di]
    cmp    dx,cs:digi_version
    ja     register_done
register_accept:
    mov    ax,cs:scan_slot
register_done:
    restore_flags
    ret
is_digpak:
    ; A player. Only one, and digi_slot gets -1 instead of the slot.
    mov    ax,-1
    cmp    cs:digi_registered,0
    jne    register_done
    mov    cs:digi_registered,1
    mov    cs:digi_slot,ax

    ; Name the same bytes with an offset 100h higher, as in a COM program.
    mov    ax,es
    sub    ax,10h
    add    di,100h
    mov    word ptr cs:digi_image[2],ax
    mov    word ptr cs:digi_image,di
    mov    word ptr cs:driver_tables[si],offset digi_command_table
    mov    word ptr cs:driver_tables[si+2],cs
    mov    cs:digi_probed,0
    jmp    short register_accept
_audio_driver_register endp

; [258B:0D1C] void far audio_driver_unregister(int handle)
; Empty a driver slot.
;
; DEFECT: digi_slot is always -1 (see audio_driver_register), so the
; comparison with it fails and digi_registered stays set: a second player is
; refused even after the first one is gone, until timer_initialize.
_audio_driver_unregister proc c far uses ds si di, slot:word
    pushf
    cli
    mov    bx,slot
    cmp    bx,SLOTS
    jae    unregister_done
    shl    bx,1
    shl    bx,1
    mov    word ptr cs:driver_tables[bx],0
    mov    word ptr cs:driver_tables[bx+2],0
    cmp    cs:digi_registered,0
    je     unregister_done

    ; Never equal.
    mov    ax,slot
    cmp    ax,cs:digi_slot
    jne    unregister_done
    mov    cs:digi_registered,0
unregister_done:
    restore_flags
    ret
_audio_driver_unregister endp

    command _audio_driver_detect,COMMAND_DETECT         ; [258B:0D63]

; [258B:0D69] void far audio_driver_initialize(int handle, int port, int irq,
;                                              int dma, int irq_copy)
; Send command 66h with the same arguments to a driver. When the description
; gives a service rate and the driver has command 67h, that routine is first
; registered as a timer callback; the timer starts after command 66h.
;
; DEFECT: neither a null description nor a full timer table (-1 from
; timer_register) is checked for.
_audio_driver_initialize proc c far uses ds si di es, \
        slot:word, port:word, irq:word, dma:word, irq_copy:word
    pushf
    cli
    cmp    slot,SLOTS
    jb     initialize_slot
    jmp    near ptr initialize_done
initialize_slot:
    ; Does the driver ask for a periodic service, and has it one?
    mov    cs:initialize_timer,NO_TIMER
    call   _audio_engine_info c,slot
    mov    es,dx
    mov    di,ax
    mov    si,word ptr es:[di+DESCRIPTION_RATE]
    cmp    si,NO_SERVICE
    je     initialize_device
    mov    ax,COMMAND_SERVICE
    mov    bx,slot
    call   _audio_engine_lookup
    mov    bx,ax
    or     bx,dx
    je     initialize_device

    ; Yes: make it the callback of a timer with that rate.
    mov    es,dx
    mov    bx,ax
    call   _timer_register c,bx,es
    mov    bx,slot
    shl    bx,1
    mov    cs:driver_timers[bx],ax
    mov    cs:initialize_timer,ax
    call   _timer_set_frequency c,ax,si,0
initialize_device:
    ; Initialize the device, then start the service.
    push   irq_copy
    push   dma
    push   irq
    push   port
    push   slot
    mov    ax,COMMAND_OPEN
    call   _audio_engine_dispatch
    add    sp,10
    mov    bx,slot
    shl    bx,1
    mov    cs:driver_ready[bx],1
    cmp    cs:initialize_timer,NO_TIMER
    je     initialize_done
    call   _timer_start c,cs:initialize_timer
initialize_done:
    restore_flags
    ret
_audio_driver_initialize endp

;---------------------------------------------------------------------------
; [258B:0E1C] The entries for the other commands, 48 of six bytes each. The
; driver gets the arguments of the caller; g_sounds.h has the prototypes of
; those that the program uses. Nothing in the program calls the others.
;
; Commands about sampled sound. The built-in driver has those up to 7Eh and
; 85h and 86h.
    command _audio_voc_find,COMMAND_VOC_FIND            ; [258B:0E1C]
    command _audio_buffer_register,COMMAND_BUFFER_REGISTER  ; [258B:0E22]
    command _audio_buffer_convert,COMMAND_BUFFER_CONVERT  ; [258B:0E28]
    command _audio_buffer_get_state,COMMAND_BUFFER_STATE  ; [258B:0E2E]
    command _audio_voc_select,COMMAND_VOC_SELECT        ; [258B:0E34]
    command _audio_voc_convert,COMMAND_VOC_CONVERT      ; [258B:0E3A]
    command _audio_play_get_state,COMMAND_PLAY_STATE    ; [258B:0E40]
    command _audio_play_start,COMMAND_PLAY_START        ; [258B:0E46]
    command _audio_play_stop,COMMAND_PLAY_STOP          ; [258B:0E4C]
    command _audio_play_pause,7Fh                       ; [258B:0E52]
    command _audio_play_resume,80h                      ; [258B:0E58]
    command _audio_play_set_volume,81h                  ; [258B:0E5E]
    command _audio_play_get_volume,82h                  ; [258B:0E64]
    command _audio_play_set_pan,83h                     ; [258B:0E6A]
    command _audio_play_get_pan,84h                     ; [258B:0E70]

; The commands from here on are not in the built-in driver.
    command _audio_sequence_state_size,96h              ; [258B:0E76]
    command _audio_sequence_register,97h                ; [258B:0E7C]
    command _audio_sequence_release,98h                 ; [258B:0E82]
    command _audio_auxiliary_size,99h                   ; [258B:0E88]
    command _audio_auxiliary_set,9Ah                    ; [258B:0E8E]
    command _audio_timbre_request,9Bh                   ; [258B:0E94]
    command _audio_timbre_install,9Ch                   ; [258B:0E9A]
    command _audio_timbre_protect,9Dh                   ; [258B:0EA0]
    command _audio_timbre_unprotect,9Eh                 ; [258B:0EA6]
    command _audio_timbre_status,9Fh                    ; [258B:0EAC]
    command _audio_sequence_start,0AAh                  ; [258B:0EB2]
    command _audio_sequence_stop,0ABh                   ; [258B:0EB8]
    command _audio_sequence_resume,0ADh                 ; [258B:0EBE]
    command _audio_sequence_get_state,0AEh              ; [258B:0EC4]
    command _audio_sequence_get_volume,0AFh             ; [258B:0ECA]
    command _audio_sequence_get_tempo,0B0h              ; [258B:0ED0]
    command _audio_sequence_set_volume,0B1h             ; [258B:0ED6]
    command _audio_sequence_set_tempo,0B2h              ; [258B:0EDC]
    command _audio_sequence_beat,0B3h                   ; [258B:0EE2]
    command _audio_sequence_measure,0B4h                ; [258B:0EE8]
    command _audio_sequence_branch,0B5h                 ; [258B:0EEE]
    command _audio_controller_get,0B6h                  ; [258B:0EF4]
    command _audio_controller_set,0B7h                  ; [258B:0EFA]
    command _audio_channel_note_count,0B9h              ; [258B:0F00]
    command _audio_midi_send,0BAh                       ; [258B:0F06]
    command _audio_sysex_send,0BBh                      ; [258B:0F0C]
    command _audio_display_write,0BCh                   ; [258B:0F12]
    command _audio_callback_set,0BDh                    ; [258B:0F18]
    command _audio_callback_clear,0BEh                  ; [258B:0F1E]
    command _audio_channel_lock,0BFh                    ; [258B:0F24]
    command _audio_channel_map_set,0C0h                 ; [258B:0F2A]
    command _audio_channel_unlock,0C1h                  ; [258B:0F30]
    command _audio_channel_map_get,0C2h                 ; [258B:0F36]

;---------------------------------------------------------------------------
; The built-in driver: playing.

; [258B:0F3C] void far digi_release_timer(void)
; Before a sound, for a player that uses the timer: give IRQ 0 back to its
; old handler, or, when the player can share the timer, only tell the player
; the divisor. Nothing is done when no timer is in use or IRQ 0 is already
; given away.
_digi_release_timer proc c far uses ds si di
    test   cs:digi_capabilities,CAPS_OWN_TIMER
    je     release_done
    cmp    cs:timer_count,0
    je     release_done
    cmp    cs:irq_claimed,0
    je     release_done
    test   cs:digi_capabilities,CAPS_SHARED
    jne    release_shared
    call   _timer_restore_irq
    mov    cs:irq_claimed,0
    jmp    short release_done
release_shared:
    mov    ax,HOST_SET_PIT
    mov    dx,cs:pit_divisor
    int    PLAYER_INTERRUPT
release_done:
    ret
_digi_release_timer endp

; [258B:0F7B] long near digi_buffer_distance(void far *from, void far *to)
; The distance in bytes between two far pointers, to minus from. Nothing in the
; program calls it.
_digi_buffer_distance proc c near uses ds si di, from:dword, to:dword
    ; DX:AX = linear address of to.
    mov    ax,word ptr to+2
    mov    dx,0
    rept 4
    shl    ax,1
    rcl    dx,1
    endm
    add    ax,word ptr to
    adc    dx,0

    ; CX:BX = linear address of from.
    mov    bx,word ptr from+2
    mov    cx,0
    rept 4
    shl    bx,1
    rcl    cx,1
    endm
    add    bx,word ptr from
    adc    cx,0
    sub    ax,bx
    sbb    dx,cx
    ret
_digi_buffer_distance endp

; [258B:0FC2] int near digi_voc_block_type(void)
; The type of the current block of the VOC file, one of BLOCK_.
_digi_voc_block_type proc c near uses ds si di
    lds    si,dword ptr cs:voc_block
    lodsb
    mov    ah,0
    ret
_digi_voc_block_type endp

; [258B:0FD1] int near digi_voc_marker(void)
; The number of the current block when it is a marker, else -1.
_digi_voc_marker proc c near uses ds si di
    lds    si,dword ptr cs:voc_block
    cmp    byte ptr [si],BLOCK_MARKER
    mov    ax,NO_MARKER
    jne    marker_done
    mov    ax,word ptr [si+VOC_DATA]
marker_done:
    ret
_digi_voc_marker endp

; [258B:0FE8] unsigned near digi_voc_sample_rate(int time_constant)
; The rate in hertz for the time constant of a VOC block, 1000000 / (256 -
; time constant). Only the low byte of the argument is used; some callers
; pass the pack code in the high byte.
_digi_voc_sample_rate proc c near uses ds si di, time_constant:word
    mov    bx,time_constant
    mov    bh,0
    mov    ax,100h
    sub    ax,bx
    call   _timer_divide_u32 c,MILLION_LOW,MILLION_HIGH,ax,0
    ret
_digi_voc_sample_rate endp

; [258B:1022] void far digi_convert(unsigned rate, void far *samples,
;                                   unsigned long bytes)
; Let the player convert samples in place to its own form, in pieces of
; 32768 bytes. Nothing is done when the player does not ask for it.
_digi_convert proc c far uses ds si di, rate:word, samples:dword, bytes:dword
    test   cs:digi_capabilities,CAPS_CONVERTS
    jne    convert_begin
    jmp    near ptr convert_done
convert_begin:
    mov    word ptr cs:audio_convert_request.play_busy,offset digi_busy
    mov    word ptr cs:audio_convert_request.play_busy[2],cs
    mov    ax,rate
    mov    word ptr cs:audio_convert_request.play_rate,ax
    lds    si,samples
convert_next:
    ; DS:SI = samples not converted yet, bytes = how many.
    mov    word ptr cs:audio_convert_request.play_data,si
    mov    word ptr cs:audio_convert_request.play_data[2],ds
    cmp    word ptr bytes+2,0
    ja     convert_chunk
    cmp    word ptr bytes,CHUNK
    jbe    convert_last
convert_chunk:
    mov    word ptr cs:audio_convert_request.play_size,CHUNK
    push   ds
    push   si
    push   cs
    pop    ds
    mov    si,offset audio_convert_request
    mov    ax,HOST_CONVERT
    int    PLAYER_INTERRUPT
    pop    si
    pop    ds
    advance ds,si,CHUNK,0
    sub    word ptr bytes,CHUNK
    sbb    word ptr bytes+2,0
    jmp    short convert_next
convert_last:
    ; The last piece, if anything is left.
    mov    cx,word ptr bytes
    jcxz   convert_done
    mov    word ptr cs:audio_convert_request.play_size,cx
    push   cs
    pop    ds
    mov    si,offset audio_convert_request
    mov    ax,HOST_CONVERT
    int    PLAYER_INTERRUPT
convert_done:
    ret
_digi_convert endp

; [258B:10D5] void near digi_play_chunk(void)
; Start the next piece of the current sound, at most 32768 bytes, and move
; transfer and remaining past it. The rate is already in the request.
_digi_play_chunk proc c near uses ds si di
    local  chunk_bytes:word
    ; The size of this piece: what remains, but at most CHUNK.
    mov    ax,CHUNK
    cmp    word ptr cs:remaining[2],0
    ja     chunk_sized
    cmp    word ptr cs:remaining,ax
    ja     chunk_sized
    mov    ax,word ptr cs:remaining
chunk_sized:
    mov    chunk_bytes,ax
    mov    word ptr cs:audio_play_request.play_size,ax
    mov    word ptr cs:audio_play_request.play_busy,offset digi_busy
    mov    word ptr cs:audio_play_request.play_busy[2],cs
    lds    si,dword ptr cs:transfer

    ; Normalize the data pointer.
    push   ax
    push   bx
    push   cx
    mov    ax,ds
    mov    bx,si
    mov    cl,4
    shr    bx,cl
    add    ax,bx
    mov    ds,ax
    and    si,15
    pop    cx
    pop    bx
    pop    ax
    mov    word ptr cs:audio_play_request.play_data,si
    mov    word ptr cs:audio_play_request.play_data[2],ds

    ; Behind this piece the next one starts.
    advance ds,si,<chunk_bytes>,0
    mov    word ptr cs:transfer,si
    mov    word ptr cs:transfer[2],ds
    mov    ax,word ptr cs:remaining
    mov    dx,word ptr cs:remaining[2]
    sub    ax,chunk_bytes
    sbb    dx,0
    mov    word ptr cs:remaining[2],dx
    mov    word ptr cs:remaining,ax

    ; A player that converts gets samples that were converted before.
    call   _digi_release_timer
    mov    ax,cs
    mov    ds,ax
    mov    si,offset audio_play_request
    mov    ax,HOST_PLAY
    test   cs:digi_capabilities,CAPS_CONVERTS
    je     chunk_start
    mov    ax,HOST_PLAY_RAW
chunk_start:
    int    PLAYER_INTERRUPT
    ret
_digi_play_chunk endp

; [258B:11AA] void near digi_voc_next_block(void)
; Move voc_block to the next block: past the type byte, the length of three
; bytes and the data.
_digi_voc_next_block proc c near uses ds si di
    lds    si,dword ptr cs:voc_block

    ; DL:AX = length of the data, DS:SI = the data.
    inc    si
    lodsw
    mov    dl,byte ptr [si]
    mov    dh,0
    inc    si
    advance ds,si,ax,dx
    mov    word ptr cs:voc_block,si
    mov    word ptr cs:voc_block[2],ds
    ret
_digi_voc_next_block endp

; [258B:11FF] void near digi_play_long(void far *samples,
;                                      unsigned long bytes)
; Start a sound of any length. Only the first piece is started here; the
; callback that the caller has set starts the others.
_digi_play_long proc c near uses ds si di, samples:dword, bytes:dword
    lds    si,samples
    mov    ax,word ptr bytes
    mov    dx,word ptr bytes+2
    mov    word ptr cs:transfer,si
    mov    word ptr cs:transfer[2],ds
    mov    word ptr cs:remaining,ax
    mov    word ptr cs:remaining[2],dx
    call   _digi_play_chunk
    ret
_digi_play_long endp

; [258B:1229] void near digi_voc_play_block(void)
; Go on from the current block of the VOC file to the next one with samples
; and start it. Repeat blocks are carried out, blocks of a kind not known
; here are passed over. The end of the file and any marker end the sound.
_digi_voc_play_block proc c near uses ds si di
voc_dispatch:
    call   _digi_voc_block_type
    cmp    ax,BLOCK_END
    je     voc_finished
    cmp    ax,BLOCK_SOUND
    jne    voc_not_sound
    jmp    near ptr voc_sound
voc_not_sound:
    cmp    ax,BLOCK_CONTINUED
    je     voc_continued
    cmp    ax,BLOCK_MARKER
    je     voc_finished
    cmp    ax,BLOCK_REPEAT
    je     voc_repeat
    cmp    ax,BLOCK_REPEAT_END
    je     voc_repeat_end
    jmp    short voc_skip
voc_finished:
    mov    cs:play_state,STATE_DONE
    jmp    near ptr voc_play_done
voc_skip:
    call   _digi_voc_next_block
    jmp    short voc_dispatch
voc_repeat:
    ; Repeat: note the count and the block behind this one.
    lds    si,dword ptr cs:voc_block
    mov    ax,word ptr [si+VOC_DATA]
    mov    cs:voc_repeat_count,ax
    call   _digi_voc_next_block
    lds    si,dword ptr cs:voc_block
    mov    word ptr cs:voc_repeat_block,si
    mov    word ptr cs:voc_repeat_block[2],ds
    jmp    short voc_dispatch
voc_repeat_end:
    ; End of the repeat: back to the noted block while repeats are left.
    cmp    cs:voc_repeat_count,0
    je     voc_skip
    lds    si,dword ptr cs:voc_repeat_block
    mov    word ptr cs:voc_block,si
    mov    word ptr cs:voc_block[2],ds
    cmp    cs:voc_repeat_count,REPEAT_FOREVER
    je     voc_dispatch
    dec    cs:voc_repeat_count
    jmp    short voc_dispatch
voc_continued:
    ; Continued: the block has only samples, the rate stays.
    lds    si,dword ptr cs:voc_block
    mov    ax,offset _digi_voc_callback
    call   _digi_set_callback c,ax,cs
    mov    ax,word ptr [si+VOC_LENGTH]
    mov    dl,byte ptr [si+VOC_LENGTH+2]
    mov    dh,0
    advance ds,si,VOC_DATA,0
    call   _digi_play_long c,si,ds,ax,dx
    jmp    short voc_play_done
voc_sound:
    ; Sound: time constant and pack code stand in front of the samples and
    ; count in the length.
    lds    si,dword ptr cs:voc_block
    call   _digi_voc_sample_rate c,word ptr [si+VOC_TIME]
    mov    word ptr cs:audio_play_request.play_rate,ax
    mov    ax,offset _digi_voc_callback
    call   _digi_set_callback c,ax,cs
    mov    ax,word ptr [si+VOC_LENGTH]
    mov    dl,byte ptr [si+VOC_LENGTH+2]
    mov    dh,0
    sub    ax,2
    sbb    dx,0
    advance ds,si,VOC_SAMPLES,0
    call   _digi_play_long c,si,ds,ax,dx
voc_play_done:
    ret
_digi_voc_play_block endp

; [258B:137A] The callback for a VOC file, called far by the player when a
; piece has ended: start the next piece, or go on with the next block.
_digi_voc_callback proc far
    cld
    call   _digi_reclaim_timer
    mov    ax,word ptr cs:remaining
    or     ax,word ptr cs:remaining[2]
    je     voc_block_ended
    call   _digi_play_chunk
    jmp    short voc_callback_done
voc_block_ended:
    call   _digi_voc_next_block
    call   _digi_voc_play_block
voc_callback_done:
    retf
_digi_voc_callback endp

; [258B:1396] int near digi_buffer_ready(void)
; The number of a sound buffer that waits to be played, 0 before 1. When
; none waits the result is -1 and the play state becomes STATE_DONE.
_digi_buffer_ready proc c near uses ds si di
    mov    ax,0
    cmp    cs:buffer_state,STATE_READY
    je     ready_done
    mov    ax,1
    cmp    cs:buffer_state[2],STATE_READY
    je     ready_done
    mov    cs:play_state,STATE_DONE
    mov    ax,-1
ready_done:
    ret
_digi_buffer_ready endp

; [258B:13BD] void near digi_buffer_play(int number)
; Start the sound in a buffer.
_digi_buffer_play proc c near uses ds si di, number:word
    mov    si,number
    shl    si,1
    mov    cs:buffer_state[si],STATE_PLAYING
    mov    cs:active_buffer,si
    call   _digi_voc_sample_rate c,cs:buffer_rate[si]
    mov    word ptr cs:audio_play_request.play_rate,ax
    mov    ax,offset _digi_buffer_callback
    call   _digi_set_callback c,ax,cs
    call   _digi_play_long c,cs:buffer_data_low[si], \
        cs:buffer_data_high[si],cs:buffer_size_low[si],cs:buffer_size_high[si]
    ret
_digi_buffer_play endp

; [258B:140E] The callback for a sound buffer, called far by the player when
; a piece has ended: start the next piece, or, at the end of the buffer, the
; other buffer when that one waits.
_digi_buffer_callback proc far
    cld
    call   _digi_reclaim_timer
    mov    ax,word ptr cs:remaining
    or     ax,word ptr cs:remaining[2]
    je     buffer_ended
    call   _digi_play_chunk
    jmp    short buffer_callback_done
buffer_ended:
    mov    bx,cs:active_buffer
    mov    cs:buffer_state[bx],STATE_DONE
    call   _digi_buffer_ready
    cmp    ax,-1
    je     buffer_callback_done
    call   _digi_buffer_play c,ax
buffer_callback_done:
    retf
_digi_buffer_callback endp

;---------------------------------------------------------------------------
; The built-in driver: its commands. The first argument is always the slot of
; the driver; none of these routines reads it.

; [258B:143F] void far *far digi_describe(int slot,
;                                         void far *divisor_routine)
; Command 64h of the built-in driver: return its description. The first call
; for a player starts the player and asks for its capabilities; every call
; copies the name of the player into the description. No argument is read.
_digi_describe proc c far uses ds si di es, slot:word, divisor_routine:dword
    cmp    cs:digi_probed,0
    jne    describe_name

    ; Start the player and ask what it can do. A player that uses the
    ; timer itself gets the service rate 0, any other none; as the built-in
    ; driver has no command 67h, neither leads to a service.
    les    di,dword ptr cs:digi_image
    mov    word ptr cs:digi_entry[2],es
    add    di,PLAYER_START
    mov    word ptr cs:digi_entry,di
    call   dword ptr cs:digi_entry
    mov    ax,HOST_CAPS
    int    PLAYER_INTERRUPT
    mov    cs:digi_capabilities,ax
    mov    ax,NO_SERVICE
    test   cs:digi_capabilities,CAPS_OWN_TIMER
    je     describe_rate
    mov    ax,0
describe_rate:
    mov    cs:digi_description_rate,ax
    mov    cs:digi_probed,1
describe_name:
    ; Copy the name up to the first byte below a blank.
    les    di,dword ptr cs:digi_image
    mov    si,0
    mov    cx,NAME_LENGTH
describe_copy:
    mov    al,byte ptr es:[di+PLAYER_NAME]
    cmp    al,' '
    jb     describe_end
    mov    byte ptr cs:digi_device_name[si],al
    inc    si
    inc    di
    loop   describe_copy
describe_end:
    mov    byte ptr cs:digi_device_name[si],0
    mov    byte ptr cs:digi_device_name[si+1],0
    mov    dx,cs
    mov    cs:digi_description_name_segment,dx
    mov    ax,offset digi_description
    ret
_digi_describe endp

; [258B:14C1] int far digi_detect(int slot, ...)
; Command 65h of the built-in driver: always 1, the device is present.
_digi_detect proc c far slot:word
    mov    ax,1
    ret
_digi_detect endp

; [258B:14C9] void far digi_open(int slot, ...)
; Command 66h of the built-in driver: prepare for playing. The timer it
; takes has no callback and is never started here; it keeps the count of
; timers above 0, and with it the interrupt handler, until digi_shutdown.
_digi_open proc c far uses ds si di, slot:word
    call   _timer_register c,0,0
    mov    cs:digi_timer,ax
    mov    cs:irq_claimed,1
    call   _digi_describe c,0
    mov    cs:voc_repeat_count,0
    mov    cs:play_state,STATE_READY
    mov    cs:buffer_mode,SOURCE_BUFFERS
    mov    cs:buffer_state,STATE_DONE
    mov    cs:buffer_state[2],STATE_DONE
    ret
_digi_open endp

; [258B:152E] int far digi_voc_find(int slot, void far *voc, int marker,
;                                   sound_buffer far *result)
; Command 78h of the built-in driver: describe the first block with samples
; behind the given marker, or the first one of the file when marker is -1.
;
;   returns  1, or 0 when the end of the file was reached
_digi_voc_find proc c far uses ds si di es, \
        slot:word, voc:dword, marker:word, result:dword
    lds    si,voc
    mov    ax,word ptr [si+VOC_FIRST_BLOCK]
    advance ds,si,ax,0
    mov    bx,marker
find_block:
    ; BX = marker still to be found, NO_MARKER behind it.
    mov    al,byte ptr [si]
    mov    ah,0
    cmp    ax,BLOCK_END
    jne    find_not_end
    jmp    near ptr find_done
find_not_end:
    cmp    ax,BLOCK_SOUND
    jne    find_not_sound
    cmp    bx,NO_MARKER
    je     find_found
    jmp    short find_next
find_not_sound:
    cmp    ax,BLOCK_MARKER
    jne    find_next
    cmp    bx,word ptr [si+VOC_DATA]
    jne    find_next
    mov    bx,NO_MARKER
find_next:
    ; To the next block.
    inc    si
    lodsw
    mov    dl,byte ptr [si]
    mov    dh,0
    inc    si
    advance ds,si,ax,dx
    jmp    short find_block
find_found:
    ; Fill the record: time constant, pack code, size, address of the
    ; samples.
    les    di,result
    mov    al,byte ptr [si+VOC_TIME]
    mov    ah,0
    mov    word ptr es:[di].buffer_time,ax
    mov    al,byte ptr [si+VOC_PACK]
    mov    ah,0
    mov    word ptr es:[di].buffer_pack,ax
    mov    ax,word ptr [si+VOC_LENGTH]
    mov    dl,byte ptr [si+VOC_LENGTH+2]
    mov    dh,0
    sub    ax,2
    sbb    dx,0
    mov    word ptr es:[di].buffer_size,ax
    mov    word ptr es:[di].buffer_size[2],dx
    mov    dx,ds
    mov    ax,si
    advance dx,ax,VOC_SAMPLES,0
    mov    word ptr es:[di].buffer_data,ax
    mov    word ptr es:[di].buffer_data[2],dx
    mov    ax,1
find_done:
    ret
_digi_voc_find endp

; [258B:1656] void far digi_buffer_register(int slot, int number,
;                                           sound_buffer far *buffer)
; Command 79h of the built-in driver: enter a sound in buffer 0 or 1, to be
; played later. A VOC file that was selected is stopped first. The number is
; not checked.
_digi_buffer_register proc c far uses ds si di es, \
        slot:word, number:word, buffer:dword
    cmp    cs:buffer_mode,SOURCE_VOC
    jne    buffer_mode_set
    call   _digi_stop c,0
    mov    cs:buffer_mode,SOURCE_BUFFERS
buffer_mode_set:
    mov    di,number
    shl    di,1
    lds    si,buffer
    mov    ax,word ptr [si].buffer_time
    mov    cs:buffer_rate[di],ax
    les    bx,dword ptr [si].buffer_data
    mov    cs:buffer_data_low[di],bx
    mov    cs:buffer_data_high[di],es
    mov    ax,word ptr [si].buffer_size
    mov    cs:buffer_size_low[di],ax
    mov    ax,word ptr [si].buffer_size[2]
    mov    cs:buffer_size_high[di],ax
    mov    cs:buffer_state[di],STATE_READY
    ret
_digi_buffer_register endp

; [258B:16B7] int far digi_buffer_get_state(int slot, int number)
; Command 7Ah of the built-in driver: the STATE_ of a sound buffer.
_digi_buffer_get_state proc c far uses ds si di, slot:word, number:word
    mov    bx,number
    shl    bx,1
    mov    ax,cs:buffer_state[bx]
    ret
_digi_buffer_get_state endp

; [258B:16CC] void far digi_voc_select(int slot, void far *voc, int marker)
; Command 7Bh of the built-in driver: stop the sound and select the first
; block of a VOC file, or, unless marker is -1, the block behind that
; marker. digi_play_start then begins to play. When the marker is not in the
; file the play state stays at STATE_DONE and nothing will be started.
_digi_voc_select proc c far uses ds si di es, slot:word, voc:dword, marker:word
    local  block:dword
    call   _digi_stop c,0
    mov    cs:buffer_mode,SOURCE_VOC

    ; voc_block = first block of the file.
    les    di,voc
    mov    word ptr block,di
    mov    word ptr block+2,es
    mov    cs:play_state,STATE_DONE
    lds    si,block
    mov    ax,word ptr [si+VOC_FIRST_BLOCK]
    advance ds,si,ax,0
    mov    word ptr cs:voc_block,si
    mov    word ptr cs:voc_block[2],ds
    cmp    marker,NO_MARKER
    je     voc_selected
voc_seek:
    ; Go on until the block just passed is the marker.
    call   _digi_voc_block_type
    cmp    ax,BLOCK_END
    je     voc_select_exit
    call   _digi_voc_marker
    mov    si,ax
    call   _digi_voc_next_block
    cmp    si,marker
    jne    voc_seek
voc_selected:
    mov    cs:play_state,STATE_READY
voc_select_exit:
    ret
_digi_voc_select endp

; [258B:1771] void far digi_voc_convert(int slot, void far *voc, int marker)
; Command 85h of the built-in driver: convert the samples of a VOC file in
; place for the player, from the start (marker -1) or from behind a marker
; to the end of the file. Later markers do not end it. Only samples that are
; not packed are converted.
;
; ORIGINAL: it moves voc_block, which a VOC file that is playing uses too.
_digi_voc_convert proc c far uses ds si di es, \
        slot:word, voc:dword, marker:word
    local  block:dword, pack:word, rate:word
    ; 0FFh: no sound block seen yet, so a continued one is passed over.
    mov    byte ptr pack,0FFh

    ; voc_block = first block of the file.
    les    di,voc
    mov    word ptr block,di
    mov    word ptr block+2,es
    lds    si,block
    mov    ax,word ptr [si+VOC_FIRST_BLOCK]
    advance ds,si,ax,0
    mov    word ptr cs:voc_block,si
    mov    word ptr cs:voc_block[2],ds
    cmp    marker,NO_MARKER
    je     voc_convert_block
voc_convert_seek:
    ; Go on until the block just passed is the marker.
    call   _digi_voc_block_type
    cmp    ax,BLOCK_END
    je     voc_convert_done
    call   _digi_voc_marker
    mov    si,ax
    call   _digi_voc_next_block
    cmp    si,marker
    jne    voc_convert_seek
voc_convert_block:
    call   _digi_voc_block_type
    cmp    ax,BLOCK_END
    je     voc_convert_done
    cmp    ax,BLOCK_SOUND
    jne    voc_convert_not_sound

    ; Sound: note rate and pack code; DX:AX = number of samples.
    lds    si,dword ptr cs:voc_block
    call   _digi_voc_sample_rate c,word ptr [si+VOC_TIME]
    mov    rate,ax
    mov    al,byte ptr [si+VOC_PACK]
    and    al,VOC_PACK_MASK
    mov    byte ptr pack,al
    mov    ax,word ptr [si+VOC_LENGTH]
    mov    dx,word ptr [si+VOC_LENGTH+2]
    mov    dh,0
    sub    ax,2
    sbb    dx,0
    add    si,VOC_SAMPLES
    jmp    short voc_convert_samples
voc_convert_not_sound:
    cmp    ax,BLOCK_CONTINUED
    jne    voc_convert_next

    ; Continued: rate and pack code of the last sound block hold.
    lds    si,dword ptr cs:voc_block
    mov    ax,word ptr [si+VOC_LENGTH]
    mov    dx,word ptr [si+VOC_LENGTH+2]
    mov    dh,0
    add    si,VOC_DATA
voc_convert_samples:                    ; only samples that are not packed
    cmp    byte ptr pack,VOC_NOT_PACKED
    jne    voc_convert_next
    call   _digi_convert c,rate,si,ds,ax,dx
voc_convert_next:
    call   _digi_voc_next_block
    jmp    short voc_convert_block
voc_convert_done:
    ret
_digi_voc_convert endp

; [258B:185B] void far digi_buffer_convert(int slot,
;                                          sound_buffer far *buffer)
; Command 86h of the built-in driver: convert the samples of a sound buffer
; in place. The pack code of the buffer is not looked at.
_digi_buffer_convert proc c far uses ds si di, slot:word, buffer:dword
    local  bytes:dword
    lds    si,buffer
    mov    ax,word ptr [si].buffer_size
    mov    dx,word ptr [si].buffer_size[2]
    mov    word ptr bytes,ax
    mov    word ptr bytes+2,dx
    call   _digi_voc_sample_rate c,word ptr [si+buffer_time]
    call   _digi_convert c,ax,dword ptr [si+buffer_data],bytes
    ret
_digi_buffer_convert endp

; [258B:1897] void far digi_play_start(int slot)
; Command 7Dh of the built-in driver: start the sound buffer that waits, or
; the VOC file that digi_voc_select has selected. Nothing happens while a
; sound is playing.
_digi_play_start proc c far uses ds si di, slot:word
    cmp    cs:buffer_mode,SOURCE_VOC
    je     start_voc
    cmp    cs:play_state,STATE_PLAYING
    je     start_done
    call   _digi_buffer_ready
    cmp    ax,-1
    je     start_done
    mov    cs:play_state,STATE_PLAYING
    call   _digi_buffer_play c,ax
    jmp    short start_done
start_voc:
    cmp    cs:play_state,STATE_READY
    jne    start_done
    mov    cs:play_state,STATE_PLAYING
    call   _digi_voc_play_block
start_done:
    ret
_digi_play_start endp

; [258B:18DC] int far digi_get_play_state(int slot)
; Command 7Ch of the built-in driver: STATE_READY, _PLAYING or _DONE.
_digi_get_play_state proc c far uses ds si di, slot:word
    mov    ax,cs:play_state
    ret
_digi_get_play_state endp

SOUND_TEXT ends
end
