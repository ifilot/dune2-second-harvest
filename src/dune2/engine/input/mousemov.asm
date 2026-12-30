; Moving the pointer from the program, to a position or by a distance.
;
; Segment 29C5, directory row 92, 0004..00C7 of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical.
;
; Main data: the position _mouse_x and _mouse_y, the limits set by
; mouse_limits, the lock _mouse_lock and the pointer record.
;
; How the routines relate: _mouse_absolute and _mouse_relative are the
; two public forms of one macro; both take the lock and call
; mouse_update.
.8086
nosmart
_DATA segment word public 'DATA'
_DATA ends
DGROUP group _DATA
extrn _mouse_x_doubled:word,_mouse_present:byte
extrn _mouse_right:word,_mouse_bottom:word
extrn _mouse_left:word,_mouse_top:word
extrn _mouse_x:word,_mouse_y:word
extrn _mouse_last_x:word,_mouse_last_y:word
extrn _mouse_lock:word,_mouse_record:word,_mouse_record_segment:word
extrn _page_window_restore:dword,_page_window_save:dword
extrn _mouse_hide_unlocked:far,_mouse_show_unlocked:far

MOUSE_INT        equ 33h
MOUSE_SET_POSITION equ 4                ; CX,DX = position

; reg = reg held inside minimum..maximum, as a signed number
clip_axis macro reg,minimum,maximum
    local  low,done
    cmp    reg,minimum
    jl     low
    cmp    reg,maximum
    jle    done
    mov    reg,maximum
    jmp    short done
low:
    mov    reg,minimum
done:
endm

MMOVE_TEXT segment word public 'CODE'
assume cs:MMOVE_TEXT,ds:DGROUP
public _mouse_absolute,_mouse_relative

; [29C5:0004] near: CX,DX = the wanted position, not from C. Cuts it to
; the limits, stores it in _mouse_x, _mouse_y, moves the driver's
; pointer and, when the position differs from _mouse_last_x,
; _mouse_last_y, takes the pointer off the screen and draws it again.
; AX, CX and DX are not kept. The caller holds the lock.
; ORIGINAL: _mouse_last_x and _mouse_last_y are not set here.
mouse_update proc near
    clip_axis cx,_mouse_left,_mouse_right
    mov    _mouse_x,cx
    clip_axis dx,_mouse_top,_mouse_bottom
    mov    _mouse_y,dx

    ; tell the driver, whose x may be twice the screen x
    cmp    _mouse_present,0
    je     test_change
    cmp    _mouse_x_doubled,1
    jne    set_position
    shl    cx,1
set_position:
    mov    ax,MOUSE_SET_POSITION
    int    MOUSE_INT

test_change:
    ; draw the pointer again if it is no longer where it was drawn
    mov    ax,_mouse_x
    cmp    _mouse_last_x,ax
    jne    redraw
    mov    ax,_mouse_y
    cmp    _mouse_last_y,ax
    je     update_done
redraw:
    push   _mouse_record_segment
    push   _mouse_record
    call   _page_window_restore
    add    sp,4
    call   _mouse_hide_unlocked
    call   _mouse_show_unlocked
    call   _page_window_save
update_done:
    ret
mouse_update endp

; A far entry with two arguments: waits for the lock, takes them as the
; position (delta 0) or adds the present position to them (delta 1; the
; sum wraps at 16 bits before it is cut to the limits), and calls
; mouse_update.
; ORIGINAL: the lock is tested and then counted up, not in one step.
arg_move_x       equ 06h
arg_move_y       equ 08h

move_entry macro name,delta
    local  busy
name proc far
    push   bp
    mov    bp,sp
    push   cx
    push   dx
    mov    cx,[bp+arg_move_x]
    mov    dx,[bp+arg_move_y]
busy:
    cmp    _mouse_lock,0
    jne    busy
    inc    _mouse_lock
    if delta
    add    cx,_mouse_x
    add    dx,_mouse_y
    endif
    call   mouse_update
    dec    _mouse_lock
    pop    dx
    pop    cx
    pop    bp
    retf
name endp
endm

; [29C5:007D] far: void mouse_absolute(int x, int y). Puts the pointer
; at x, y.
move_entry _mouse_absolute,0

; [29C5:009E] far: mouse_relative(int dx, int dy). Moves the pointer by
; dx, dy. Nothing in the program calls it.
move_entry _mouse_relative,1
MMOVE_TEXT ends
end
