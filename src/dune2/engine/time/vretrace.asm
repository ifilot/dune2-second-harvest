; The vertical retrace bit of the display: read it, or wait until it changes
; to a given state.
;
; Directory row 100, [2A1B:0000] to 2A1B:0030, one original source file; the
; names are assigned, not historical.
;
; How the routines relate: they do not call each other. retrace_classify
; (retrchk.c) samples retrace_read and stores in retrace_status which state
; it saw more often; delay.c passes retrace_status to retrace_wait, and the
; credits pass 1.
; Build: TASM.

INPUT_STATUS equ 03DAh                  ; VGA input status register 1
RETRACE_BIT equ 08h                     ; its bit 3, vertical retrace

; Argument of retrace_wait in the stack frame.
arg_state equ 6

RETRACE_TEXT segment word public 'CODE'
assume cs:RETRACE_TEXT
public _retrace_read,_retrace_wait

; [2A1B:0000] int far retrace_read(void)
; Returns the retrace bit as it is now: 0 or 8. DX is not kept.
_retrace_read proc far
    mov    dx,INPUT_STATUS
    in     al,dx
    and    al,RETRACE_BIT
    xor    ah,ah
    retf
_retrace_read endp

; [2A1B:0009] void far retrace_wait(int status)
; Waits for the bit to change to the state that bit 0 of status gives (1:
; set, 0: clear): first until it has the other state, then until it has the
; wanted one. AX, BX and DX are kept.
_retrace_wait proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   dx

    ; BL = the wanted value of the bit, 8 or 0.
    mov    bx,[bp+arg_state]
    mov    dx,INPUT_STATUS
    and    bl,1
    shl    bl,1
    shl    bl,1
    shl    bl,1
retrace_opposite:
    in     al,dx
    and    al,RETRACE_BIT
    xor    al,bl
    je     retrace_opposite
retrace_target:
    in     al,dx
    and    al,RETRACE_BIT
    xor    al,bl
    jne    retrace_target

    pop    dx
    pop    bx
    pop    ax
    pop    bp
    retf
_retrace_wait endp
RETRACE_TEXT ends
end
