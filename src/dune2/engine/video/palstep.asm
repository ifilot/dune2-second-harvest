; Palette output: send the changed colours of a palette to the DAC of the
; VGA, and move one colour of a palette a step toward another.
;
; Directory row 93, [29D1:0008] to 29D1:00F5, one original source file; the
; names are assigned, not historical.
;
; Main data: mode3_palette_cache, the colours last sent to the DAC.
; How the routines relate: they do not call each other. A palette is 256
; colours of 3 bytes.
; Build: TASM.
.8086

_DATA segment word public 'DATA'
extrn _retrace_status:word              ; DS:9011, bit 0 = state awaited
public _mode3_palette_cache
; [DS:67B2] 768 words of 00FFh. palette_transfer compares and writes only the
; first 768 bytes; no direct reference to the rest is known.
_mode3_palette_cache label byte
rept 96
    dw     0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh,0FFh
endm
_DATA ends
DGROUP group _DATA

ROW093_TEXT segment word public 'CODE'
assume cs:ROW093_TEXT, ds:DGROUP

public _palette_transfer, _palette_step_color

PALETTE_BYTES equ 0300h                 ; 256 colours, 3 bytes each (gui.h)
CHUNK_BYTES equ 0102h                   ; 86 colours for each retrace
DAC_COLORS equ 0100h
DAC_INDEX equ 03C8h                     ; write: first colour to set
DAC_DATA equ 03C9h                      ; write: 3 bytes for each colour
INPUT_STATUS equ 03DAh                  ; VGA input status register 1
RETRACE_BIT equ 08h                     ; its bit 3, vertical retrace

; Arguments in the stack frame: palette_transfer, then palette_step_color.
arg_palette equ 6
arg_color equ 10
arg_goal equ 12

; [29D1:0008] void far palette_transfer(const unsigned char far *palette)
; Writes to the DAC the colours that differ from the cache, and updates the
; cache. From the first colour that differs, up to 86 colours are sent in
; one go, without looking at them one by one; then the comparison goes on
; behind them. Each go first waits until the retrace bit changes to the
; state in retrace_status. If that is 0 (retrace_classify saw the bit clear
; most of the time), the colours are sent when a retrace has just ended,
; not while it lasts. All registers it uses are kept; the direction flag is
; left clear.
; ORIGINAL: the C prototype and the callers also pass the first and last
; colour; they are not read.
remaining equ <word ptr [bp-2]>         ; bytes not yet looked at
_palette_transfer proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    push   ds
    push   si
    cld

    ; BL = state of the retrace bit to wait for, 8 or 0.
    mov    bx,_retrace_status
    and    bl,1
    shl    bl,1
    shl    bl,1
    shl    bl,1

    ; ES:DI = cache, DS:SI = the new palette.
    push   ds
    pop    es
    mov    di,offset DGROUP:_mode3_palette_cache
    lds    si,dword ptr [bp+arg_palette]
    mov    remaining,PALETTE_BYTES
compare:
    mov    cx,remaining
    repe cmpsb
    je     done

    ; Step back to the byte that differs, CX = bytes from there on.
    dec    si
    dec    di
    inc    cx

    ; Round up to whole colours: AX = colours from this one to the end,
    ; DX = bytes of this colour in front of the differing byte.
    xor    dx,dx
    mov    ax,cx
    mov    cx,3
    div    cx                           ; AX = colours, DX = bytes over
    or     dx,dx
    je     on_boundary
    neg    dx
    add    dx,3
    inc    ax
on_boundary:

    ; CX = bytes to send, at most one chunk; remaining = what is left.
    mov    cx,ax
    add    cx,ax
    add    cx,ax
    mov    remaining,0
    cmp    cx,CHUNK_BYTES
    jbe    send_chunk
    sub    cx,CHUNK_BYTES
    mov    remaining,cx
    mov    cx,CHUNK_BYTES
send_chunk:

    ; To the start of the colour, and tell the DAC its number.
    sub    si,dx
    sub    di,dx
    neg    ax
    add    ax,DAC_COLORS                ; AL = first colour to write
    mov    dx,DAC_INDEX
    out    dx,al

    ; Wait for the retrace bit to change to the state in BL.
    mov    dx,INPUT_STATUS
    ; First until it has the other state, then until it has this one.
wait_first:
    in     al,dx
    and    al,RETRACE_BIT
    xor    al,bl
    je     wait_first
wait_second:
    in     al,dx
    and    al,RETRACE_BIT
    xor    al,bl
    jne    wait_second

    ; Send with interrupts off, copying each byte into the cache.
    mov    dx,DAC_DATA
    pushf
    cli
emit:
    lodsb
    stosb
    out    dx,al
    loop   emit
    popf
    cmp    remaining,0
    jne    compare
done:
    pop    si
    pop    ds
    pop    di
    pop    es
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_palette_transfer endp

; [29D1:00A4] int far palette_step_color(unsigned char far *palette,
;                                        int color, int goal)
; Moves each of the three components of colour number color one step toward
; that of colour number goal, both in the same palette. Returns 1 if any
; component differed, else 0. BX, CX, ES, DI and SI are kept.
changed equ <word ptr [bp-2]>
_palette_step_color proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   bx
    push   cx
    push   es
    push   di
    push   si

    ; ES:DI = the colour, ES:SI = the goal; 3 bytes each.
    les    di,dword ptr [bp+arg_palette]
    mov    si,di
    mov    ax,[bp+arg_color]
    add    di,ax
    add    di,ax
    add    di,ax
    mov    ax,[bp+arg_goal]
    add    si,ax
    add    si,ax
    add    si,ax

    mov    changed,0
    mov    cx,3
component:
    mov    al,es:[si]
    sub    al,es:[di]                   ; carry: goal below the component
    je     next_component
    mov    changed,1
    ; Add 1; INC keeps the carry of the subtraction, and when it is set
    ; two DECs make the step a subtraction of 1.
    inc    byte ptr es:[di]
    jae    next_component
    dec    byte ptr es:[di]
    dec    byte ptr es:[di]
next_component:
    inc    di
    inc    si
    loop   component

    mov    ax,changed
    pop    si
    pop    di
    pop    es
    pop    cx
    pop    bx
    mov    sp,bp
    pop    bp
    retf
_palette_step_color endp
ROW093_TEXT ends
end
