; The limits of the pointer's movement.
;
; Segment 296E, directory row 89, 0002..00A4 of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical.
.8086
nosmart
_DATA segment word public 'DATA'
_DATA ends
DGROUP group _DATA
extrn _mouse_x_doubled:word,_mouse_present:byte
extrn _mouse_right:word,_mouse_bottom:word
extrn _mouse_left:word,_mouse_top:word

MOUSE_INT        equ 33h
MOUSE_X_RANGE    equ 7                  ; CX..DX
MOUSE_Y_RANGE    equ 8                  ; CX..DX
SCREEN_X_MAX     equ 319
SCREEN_Y_MAX     equ 199

; reg = reg held inside 0..limit, as a signed number
clamp macro reg,limit
    local  low,done
    cmp    reg,0
    jl     low
    cmp    reg,limit
    jle    done
    mov    reg,limit
    jmp    short done
low:
    mov    reg,0
done:
endm

MLIMIT_TEXT segment word public 'CODE'
assume cs:MLIMIT_TEXT,ds:DGROUP
public _mouse_limits

; [296E:0002] far: void mouse_limits(int x1, int y1, int x2, int y2).
; Sets the rectangle the pointer may move in: the corners are put in
; order and cut to the screen, kept in _mouse_left, _mouse_right,
; _mouse_top and _mouse_bottom (DS:677C..6782) and, with a mouse, given
; to the driver, the columns doubled when its x is twice the screen x.
; AX, CX and DX are kept.
arg_limit_x1     equ 06h
arg_limit_y1     equ 08h
arg_limit_x2     equ 0Ah
arg_limit_y2     equ 0Ch

_mouse_limits proc far
    push   bp
    mov    bp,sp
    push   ax
    push   cx
    push   dx

    ; left and right
    mov    cx,[bp+arg_limit_x1]
    mov    dx,[bp+arg_limit_x2]
    cmp    cx,dx
    jle    x_ordered
    xchg   cx,dx
x_ordered:
    clamp  cx,SCREEN_X_MAX
    mov    _mouse_left,cx
    clamp  dx,SCREEN_X_MAX
    mov    _mouse_right,dx
    cmp    _mouse_present,0
    je     set_y
    cmp    _mouse_x_doubled,1
    jne    x_driver
    shl    cx,1
    shl    dx,1
x_driver:
    mov    ax,MOUSE_X_RANGE
    int    MOUSE_INT

    ; top and bottom
set_y:
    mov    cx,[bp+arg_limit_y1]
    mov    dx,[bp+arg_limit_y2]
    cmp    cx,dx
    jle    y_ordered
    xchg   cx,dx
y_ordered:
    clamp  cx,SCREEN_Y_MAX
    mov    _mouse_top,cx
    clamp  dx,SCREEN_Y_MAX
    mov    _mouse_bottom,dx
    cmp    _mouse_present,0
    je     limits_done
    mov    ax,MOUSE_Y_RANGE
    int    MOUSE_INT
limits_done:
    pop    dx
    pop    cx
    pop    ax
    pop    bp
    retf
_mouse_limits endp
MLIMIT_TEXT ends
end
