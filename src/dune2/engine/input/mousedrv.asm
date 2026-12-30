; The mouse library: the handler the INT 33h driver calls, setup and
; removal of the driver, a test of the pointer against a rectangle and
; the two routines that set and get the pointer record.
;
; Segment 27CF, directory row 82, 000E..0373 of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical.
;
; Main data (DGROUP): the pointer position _mouse_x and _mouse_y, the
; position last handled (678C, 678E), the lock word 676E, the hide
; depth 677A, the area of mouse_hide_in_area (6790..6798) and the
; pointer record (_mouse_record, _mouse_record_segment).
;
; How the routines relate: _mouse_initialize installs _mouse_callback,
; _mouse_shutdown removes it. The callback reports button changes to
; _input_event_helper (keyboard.asm) through _mouse_button_event and
; moves the pointer with the services of mousehid.asm. _mouse_refresh
; enters the callback half way to redraw at a position set by the
; program.
.8086
_DATA segment word public 'DATA'
extrn _mouse_x:word,_mouse_y:word
extrn _mouse_record:word,_mouse_record_segment:word
_DATA ends
DGROUP group _DATA
extrn _input_event_helper:far
extrn _mouse_hide_unlocked:far,_mouse_show_unlocked:far

; Variables of other files in DGROUP. The first two are far pointers to
; routines of the graphics driver.
_DATA segment word public 'DATA'
extrn _page_window_restore:dword        ; [DS:5D9E] called before the pointer
                                        ; changes
extrn _page_window_save:dword           ; [DS:5D8E] and after it
extrn _mouse_x_step:word                ; [DS:6362] grid of the position; 0:
                                        ; none
extrn _mouse_y_step:word                ; [DS:6364]
extrn _mouse_x_origin:word              ; [DS:6366] a point of the grid
extrn _mouse_y_origin:word              ; [DS:6368]
extrn _input_flags:word                 ; [DS:671E]
extrn _recording_mode:byte              ; [DS:6720] RECORDING_OFF, _RECORD,
                                        ; _REPLAY
extrn _mouse_lock:word                  ; [DS:676E]
extrn _mouse_x_doubled:word             ; [DS:6778] 1: driver x is twice the
                                        ; screen x
extrn _mouse_hide_depth:word            ; [DS:677A] 0: the pointer is shown
extrn _mouse_right:word                 ; [DS:677E]
extrn _mouse_bottom:word                ; [DS:6782]
extrn _mouse_last_x:word                ; [DS:678C] position last handled
extrn _mouse_last_y:word                ; [DS:678E]
extrn _mouse_hide_area_state:word       ; [DS:6790]
extrn _mouse_hide_area_left:word        ; [DS:6792] the area of
                                        ; mouse_hide_in_area
extrn _mouse_hide_area_top:word         ; [DS:6794]
extrn _mouse_hide_area_right:word       ; [DS:6796]
extrn _mouse_hide_area_bottom:word      ; [DS:6798]
extrn _mouse_present:byte               ; [DS:67A6] 1: a driver was found
extrn _mouse_disabled:byte              ; [DS:67A7] nonzero: pointer services
                                        ; off
extrn _mouse_events_enabled:byte        ; [DS:67A8]
extrn _mouse_buttons:byte               ; [DS:67A9] bit 0 left, bit 1 right,
                                        ; held down
extrn _file_activity:byte               ; [DS:8F46] nonzero: a file call is
                                        ; running
_DATA ends

; INT 33h, the mouse driver, and the DOS call that finds its vector.
MOUSE_INT        equ 33h
MOUSE_RESET      equ 0000h
MOUSE_GET_POSITION equ 0003h
MOUSE_SET_POSITION equ 0004h
MOUSE_SET_HANDLER equ 000Ch
MOUSE_INSTALLED  equ 0FFFFh             ; answer to MOUSE_RESET
MOUSE_ALL_EVENTS equ 001Fh              ; move, both buttons down and up
DOS_INT          equ 21h
DOS_GET_MOUSE_VECTOR equ 3533h          ; get the vector of interrupt 33h
IRET_OPCODE      equ 0CFh

SCREEN_X_MAX     equ 013Fh              ; 319
SCREEN_Y_MAX     equ 00C7h              ; 199
SCREEN_CENTRE_X  equ 00A0h              ; 160
SCREEN_CENTRE_Y  equ 0064h              ; 100

; Bits of the buttons as the driver gives them.
MOUSE_LEFT_BIT   equ 01h
MOUSE_RIGHT_BIT  equ 02h
; Key codes of the input queue, as in gui.h.
KEY_NONE         equ 02Dh
KEY_MOUSE_LEFT   equ 041h
KEY_MOUSE_RIGHT  equ 042h
KEY_RELEASED     equ 0800h              ; added to a code: released

; Values of recording_mode, as in gui.h.
RECORDING_OFF    equ 00h
RECORDING_RECORD equ 01h
RECORDING_REPLAY equ 02h

; Bits of _mouse_hide_area_state; its low byte counts the nesting of the
; area.
HIDE_AREA_HIDDEN equ 04000h             ; the area has hidden the pointer
HIDE_AREA_ACTIVE equ 08000h             ; an area is set

POINTER_RECORD_BYTES equ 0010h

MOUSE_TEXT segment byte public 'CODE'
assume cs:MOUSE_TEXT, ds:DGROUP
public _mouse_button_event, _mouse_callback
public _mouse_refresh, _mouse_initialize, _mouse_shutdown
public _mouse_in_rect, _mouse_sti, _mouse_cli
public _mouse_record_set, _mouse_record_get

; [27CF:000E] near: int mouse_button_event(int buttons), called by the
; callback only. Turns a change of the buttons into a key code in AX:
; KEY_MOUSE_LEFT or KEY_MOUSE_RIGHT, with KEY_RELEASED when the button
; went up; KEY_NONE when neither changed. Stores the new state in
; mouse_buttons.
; DEFECT: when both change at once only the left one is reported.
arg_buttons      equ 04h
local_key        equ -02h

_mouse_button_event proc near
    push   bp
    mov    bp,sp
    sub    sp,02h
    push   bx
    mov    word ptr [bp+local_key],KEY_NONE
    mov    bx,word ptr [bp+arg_buttons]
    mov    ax,bx
    ; BL = the buttons that changed, AL = the buttons now
    xor    bl,byte ptr _mouse_buttons
    je     button_done
    mov    byte ptr _mouse_buttons,al
    test   bl,MOUSE_RIGHT_BIT
    je     button_left
    mov    word ptr [bp+local_key],KEY_MOUSE_RIGHT
    test   al,MOUSE_RIGHT_BIT
    jne    button_left
    or     word ptr [bp+local_key],KEY_RELEASED

button_left:
    test   bl,MOUSE_LEFT_BIT
    je     button_done
    mov    word ptr [bp+local_key],KEY_MOUSE_LEFT
    test   al,MOUSE_LEFT_BIT
    jne    button_done
    or     word ptr [bp+local_key],KEY_RELEASED

button_done:
    mov    ax,word ptr [bp+local_key]
    pop    bx
    mov    sp,bp
    pop    bp
    ret
_mouse_button_event endp

; [27CF:0056] far, the event handler of INT 33h (never called by C).
; The driver gives AX = events, BX = buttons, CX = x, DX = y; every
; register used is kept.
;
; Nothing is done when the pointer services are off or not enabled, or
; while a file call runs during a recording. Otherwise the button change
; goes to the input queue, but not in a replay nor with input flag 1000h
; (the keypad is the mouse). Unless the lock is taken or a recording is
; replayed, the position is then stored and the pointer redrawn. While
; recording, the button change is queued only there, behind the test of
; the lock.
; ORIGINAL: the lock is tested and then set, not in one step, and is
; cleared, not counted down.
local_events     equ -02h               ; stored, never read
local_buttons    equ -04h

_mouse_callback proc far
    push   bp
    mov    bp,sp
    sub    sp,04h
    push   ax
    push   bx
    push   cx
    push   dx
    push   ds
    push   si
    push   es
    push   di
    mov    word ptr [bp+local_buttons],bx
    mov    word ptr [bp+local_events],ax
    mov    ax,seg _mouse_x
    mov    ds,ax
    cmp    byte ptr _mouse_disabled,00h
    jne    callback_ignore
    cmp    byte ptr _mouse_events_enabled,00h
    je     callback_ignore
    cmp    byte ptr _recording_mode,RECORDING_RECORD
    jne    callback_active
    cmp    byte ptr _file_activity,00h
    jne    callback_ignore

callback_active:
    ; to screen coordinates, x not beyond the right edge
    cmp    word ptr _mouse_x_doubled,01h
    jne    callback_clip
    shr    cx,1

callback_clip:
    cmp    cx,SCREEN_X_MAX
    jbe    callback_event
    mov    cx,SCREEN_X_MAX

callback_event:
    ; Queue the button change now, unless a recording or a replay is
    ; on or the keypad stands in for the mouse (bit 1000h of
    ; input_flags, INPUT_KEYPAD_MOUSE of gui.h)
    cmp    byte ptr _recording_mode,RECORDING_OFF
    jne    callback_move
    test   word ptr _input_flags,01000h
    jne    callback_move
    push   word ptr [bp+local_buttons]
    call   near ptr _mouse_button_event
    add    sp,02h
    push   ax
    call   far ptr _input_event_helper
    add    sp,02h

callback_move:
    cmp    byte ptr _recording_mode,RECORDING_REPLAY
    je     callback_ignore
    cmp    word ptr _mouse_lock,00h
    je     callback_redraw

callback_ignore:
    jmp    near ptr callback_done

callback_redraw:
    ; CX,DX = position. _mouse_refresh enters here.
    mov    word ptr _mouse_lock,01h
    ; each coordinate with a grid step is moved to a grid point:
    ; (value - origin) / step * step + origin
    cmp    word ptr _mouse_x_step,00h
    je     callback_snap_y
    mov    ax,cx
    mov    cx,dx
    sub    ax,word ptr _mouse_x_origin
    mov    bx,word ptr _mouse_x_step
    cwd
    idiv   bx
    imul   bx
    add    ax,word ptr _mouse_x_origin
    mov    dx,cx
    mov    cx,ax

callback_snap_y:
    cmp    word ptr _mouse_y_step,00h
    je     callback_position
    mov    ax,dx
    sub    ax,word ptr _mouse_y_origin
    mov    bx,word ptr _mouse_y_step
    cwd
    idiv   bx
    imul   bx
    add    ax,word ptr _mouse_y_origin
    mov    dx,ax

callback_position:
    ; store the position; while recording, queue the buttons now
    mov    word ptr ds:[_mouse_x],cx
    mov    word ptr ds:[_mouse_y],dx
    cmp    byte ptr _recording_mode,RECORDING_REPLAY
    je     callback_draw
    cmp    byte ptr _recording_mode,RECORDING_OFF
    je     callback_draw
    test   word ptr _input_flags,01000h
    jne    callback_draw
    push   word ptr [bp+local_buttons]
    call   near ptr _mouse_button_event
    add    sp,02h
    push   ax
    call   far ptr _input_event_helper
    add    sp,02h

callback_draw:
    ; Redraw only when the pointer is shown and has moved. A pointer
    ; hidden by an area is not taken off the screen again; one that is
    ; on the screen is removed, then drawn at the new place unless it
    ; is inside the area of mouse_hide_in_area. Hiding by an area also
    ; counts the depth up, so such a pointer normally ends at the first
    ; test and stays hidden until mouse_show_from_area.
    cmp    word ptr _mouse_hide_depth,00h
    jne    callback_store
    cmp    word ptr _mouse_last_x,cx
    jne    callback_moved
    cmp    word ptr _mouse_last_y,dx
    je     callback_store

callback_moved:
    mov    ax,word ptr _mouse_hide_area_state
    and    ax,HIDE_AREA_ACTIVE or HIDE_AREA_HIDDEN
    cmp    ax,HIDE_AREA_ACTIVE or HIDE_AREA_HIDDEN
    je     callback_region
    push   word ptr ds:[_mouse_record_segment]
    push   word ptr ds:[_mouse_record]
    call   Dword ptr _page_window_restore
    add    sp,04h
    call   far ptr _mouse_hide_unlocked
    call   Dword ptr _page_window_save
    test   word ptr _mouse_hide_area_state,HIDE_AREA_ACTIVE
    je     callback_restore

callback_region:
    ; inside the area (edges included): the pointer stays hidden
    cmp    cx,word ptr _mouse_hide_area_left
    jb     callback_restore
    cmp    cx,word ptr _mouse_hide_area_right
    ja     callback_restore
    cmp    dx,word ptr _mouse_hide_area_top
    jb     callback_restore
    cmp    dx,word ptr _mouse_hide_area_bottom
    ja     callback_restore
    or     word ptr _mouse_hide_area_state,HIDE_AREA_HIDDEN
    jmp    short callback_store

callback_restore:
    ; outside the area: draw the pointer at the new place
    push   word ptr ds:[_mouse_record_segment]
    push   word ptr ds:[_mouse_record]
    call   Dword ptr _page_window_restore
    add    sp,04h
    call   far ptr _mouse_show_unlocked
    call   Dword ptr _page_window_save

callback_store:
    mov    word ptr _mouse_last_x,cx
    mov    word ptr _mouse_last_y,dx
    mov    word ptr _mouse_lock,00h

callback_done:
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_mouse_callback endp

; [27CF:01D1] Twelve bytes of data between the routines; no reference to
; them was found.
mouse_callback_record label byte
    db     8
    rept   11
        db 0
    endm

; [27CF:01DD] far: mouse_refresh(). Draws the pointer again when
; _mouse_x, _mouse_y differ from the position last handled. It jumps
; into the callback at callback_redraw with the same registers pushed
; and leaves through the end of the callback.
; ORIGINAL: the lock is not tested on this way, and is cleared at the
; end.
; ORIGINAL: only 2 bytes of locals are made here; the callback's button
; word is not set. It is read only while recording, and the call in
; keyboard.asm is made during a replay.
_mouse_refresh proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   ax
    push   bx
    push   cx
    push   dx
    push   ds
    push   si
    push   es
    push   di
    ; has the pointer moved by a pixel or more, in x or in y?
    mov    cx,word ptr ds:[_mouse_x]
    mov    ax,word ptr _mouse_last_x
    sub    ax,cx
    jnc    mouse_refresh_x_magnitude
    neg    ax
mouse_refresh_x_magnitude:
    cmp    ax,1
    jge    mouse_refresh_move
    mov    cx,word ptr ds:[_mouse_y]
    mov    ax,word ptr _mouse_last_y
    sub    ax,cx
    jnc    mouse_refresh_y_magnitude
    neg    ax
mouse_refresh_y_magnitude:
    cmp    ax,1
    jl     mouse_refresh_done
mouse_refresh_move:
    ; CX, DX = the position, as the callback has it
    mov    cx,word ptr ds:[_mouse_x]
    mov    dx,word ptr ds:[_mouse_y]
    jmp    near ptr callback_redraw
mouse_refresh_done:
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_mouse_refresh endp

; [27CF:0226] far: mouse_initialize(). Looks for a mouse driver, resets
; it, puts the pointer in the middle of the screen and installs the
; callback. AX = 1 when a driver is there, 0 when not. The pointer
; starts hidden (depth 1) and, with a driver, with the services off
; (mouse_disabled = 1) until the graphics driver is started.
_mouse_initialize proc far
    push   bx
    push   cx
    push   dx
    push   es
    mov    ax,DOS_GET_MOUSE_VECTOR
    int    DOS_INT
    ; the state without a driver; ES:BX = the vector of interrupt 33h
    mov    word ptr ds:[_mouse_x],SCREEN_CENTRE_X
    mov    word ptr ds:[_mouse_y],SCREEN_CENTRE_Y
    mov    word ptr _mouse_hide_depth,0001h
    mov    word ptr _mouse_hide_area_state,0000h
    mov    word ptr _mouse_right,SCREEN_X_MAX
    mov    word ptr _mouse_bottom,SCREEN_Y_MAX
    ; no driver: the vector is null or points at an IRET
    mov    ax,es
    or     ax,bx
    je     mouse_absent
    mov    bl,byte ptr es:[bx]
    cmp    bl,IRET_OPCODE
    jne    mouse_reset
mouse_absent:
    mov    ax,0000h
    mov    byte ptr _mouse_present,00h
    jmp    short mouse_done
mouse_reset:
    ; reset the driver; its answer tells if there is a mouse
    mov    ax,MOUSE_RESET
    int    MOUSE_INT
    cmp    ax,MOUSE_INSTALLED
    jne    mouse_absent
    mov    word ptr _mouse_x_doubled,0000h
    ; the driver reports the middle of the screen as 160 or as twice
    ; that
    mov    ax,MOUSE_GET_POSITION
    int    MOUSE_INT
    cmp    cx,SCREEN_CENTRE_X
    je     mouse_center
    mov    word ptr _mouse_x_doubled,0001h
mouse_center:
    ; the pointer to the middle, in the driver's own x
    mov    cx,SCREEN_CENTRE_X
    mov    dx,SCREEN_CENTRE_Y
    mov    byte ptr _mouse_present,01h
    mov    byte ptr _mouse_disabled,01h
    cmp    word ptr _mouse_x_doubled,0001h
    jne    mouse_position
    shl    cx,1
mouse_position:
    mov    ax,MOUSE_SET_POSITION
    int    MOUSE_INT
    ; the callback, for movement and every button
    mov    ax,MOUSE_SET_HANDLER
    mov    cx,MOUSE_ALL_EVENTS
    push   cs
    pop    es
    mov    dx,offset _mouse_callback
    int    MOUSE_INT
    mov    ax,0001h
mouse_done:
    pop    es
    pop    dx
    pop    cx
    pop    bx
    retf
_mouse_initialize endp

; [27CF:02BF] far: mouse_shutdown(). Takes the callback out of the driver
; (event mask 0).
_mouse_shutdown proc far
    push   ax
    push   cx
    push   dx
    push   es
    cmp    byte ptr _mouse_present,0
    je     mouse_shutdown_done
    mov    ax,MOUSE_SET_HANDLER
    mov    cx,0000h
    push   cs
    pop    es
    mov    dx,offset _mouse_callback
    int    MOUSE_INT
mouse_shutdown_done:
    pop    es
    pop    dx
    pop    cx
    pop    ax
    retf
_mouse_shutdown endp

; [27CF:02DC] far: int mouse_in_rect(int left, int top, int right,
; int bottom). AX = 1 when the pointer is inside, edges included, signed
; comparisons; else 0. Waits for the lock and holds it while reading.
arg_rect_left    equ 06h
arg_rect_top     equ 08h
arg_rect_right   equ 0Ah
arg_rect_bottom  equ 0Ch

_mouse_in_rect proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   dx
    push   di
    push   si
    ; CX..SI = left..right, DX..DI = top..bottom
    mov    cx,[bp+arg_rect_left]
    mov    si,[bp+arg_rect_right]
    mov    dx,[bp+arg_rect_top]
    mov    di,[bp+arg_rect_bottom]
mouse_wait_idle:
    cmp    word ptr _mouse_lock,0
    jne    mouse_wait_idle
    inc    word ptr _mouse_lock
    mov    ax,_mouse_x
    mov    bx,_mouse_y
    ; AX, BX = the pointer; compare with the four edges
    cmp    ax,cx
    jl     mouse_outside
    cmp    ax,si
    jg     mouse_outside
    cmp    bx,dx
    jl     mouse_outside
    cmp    bx,di
    jg     mouse_outside
    mov    ax,1
    jmp    short mouse_checked
mouse_outside:
    mov    ax,0
mouse_checked:
    dec    word ptr _mouse_lock
    pop    si
    pop    di
    pop    dx
    pop    cx
    pop    bx
    pop    bp
    retf
_mouse_in_rect endp

; [27CF:0325] far: mouse_sti(), enables interrupts. Nothing in the
; program calls it.
_mouse_sti proc far
    sti
    retf
_mouse_sti endp

; [27CF:0327] far: mouse_cli(), disables interrupts. Nothing in the
; program calls it.
_mouse_cli proc far
    cli
    retf
_mouse_cli endp

; [27CF:0329] far: mouse_record_set(void far *record). Stores the far
; pointer of the pointer record; when there was one before, its 16 bytes
; are copied to the new one. The graphics driver gets the address of
; this routine and of the next (gfxptrs.asm), but no code of the program
; calls them: the pointer stays 0, and nothing shows the layout of the
; record. Clears the direction flag and disables interrupts for the time
; of the change; the flags are restored.
arg_record       equ 06h

_mouse_record_set proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   ds
    push   si
    push   es
    push   di
    pushf
    cld
    les    di,[bp+arg_record]
    mov    ax,seg _mouse_record
    mov    ds,ax
    cli
    mov    si,_mouse_record
    mov    cx,_mouse_record_segment
    mov    _mouse_record,di
    mov    _mouse_record_segment,es
    ; no old record: nothing to copy
    jcxz   pointer_exchange_done
    mov    ds,cx
    mov    cx,POINTER_RECORD_BYTES
    rep    movsb
pointer_exchange_done:
    popf
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_mouse_record_set endp

; [27CF:0361] far: void far *mouse_record_get(). Returns the pointer of
; the record in DX:AX.
_mouse_record_get proc far
    push   ds
    pushf
    mov    ax,seg _mouse_record
    mov    ds,ax
    cli
    mov    ax,_mouse_record
    mov    dx,_mouse_record_segment
    popf
    pop    ds
    retf
_mouse_record_get endp
MOUSE_TEXT ends
end
