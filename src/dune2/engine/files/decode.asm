; The decoders of the two compressed forms of resources: format 4,
; back references and runs, and format 3, runs alone (resource_unpack
; in resfile.c picks by the number).
; Resident, segment 2A02 (directory row 99), 0002..018F. One original
; source file, hand-written assembly; the names are assigned, not
; historical.
;
; Main data: the scratch words of both, in the code segment, so neither
; decoder is reentrant.
;
; How the routines relate: both are called from C and _resource_decode4
; also from sprite.asm and mousespr.asm; it normalizes its two pointers
; with _normalize_axdx (memxfer.asm).
.8086
extrn _normalize_axdx:far               ; [293A:00F4] DX:AX far pointer

ROW099_TEXT segment byte public 'CODE'
assume cs:ROW099_TEXT
public _resource_decode4, _resource_decode3

; Command bytes of a format 4 stream.
cmd_end           equ 80h
cmd_fill          equ 0FEh
cmd_long_copy     equ 0FFh

; Set in a command 11cccccc (with bit 7).
cmd_position_bit  equ 40h

; The count of a command, and the shortest copy.
cmd_count_mask    equ 3Fh
shortest_copy     equ 3

arg_decode4_source_off equ 06h
arg_decode4_source_seg equ 08h
arg_decode4_target_off equ 0Ah
arg_decode4_target_seg equ 0Ch
arg_decode4_limit equ 0Eh

; [2A02:0002] unsigned far resource_decode4(void far *source,
;                        void far *target, unsigned limit)
; Decodes a format 4 stream (GUESS: the form usually called LCW or
; "format 80") and returns the number of bytes written, at most limit.
; A command and what follows it:
;   0cccpppp pppppppp   copy c+3 bytes from p bytes back
;   80h                 end of the stream
;   10cccccc            c literal bytes follow
;   11cccccc pos        copy c+3 bytes from position pos of the target
;   FEh count value     fill count bytes with value
;   FFh count pos       copy count bytes from position pos
; count and pos are words, low byte first; positions count from the start
; of the target. A command that would pass the limit is cut short.
; Keeps all registers but AX; leaves the direction flag clear. Neither
; pointer is normalized again, so each side stays in one segment.
_resource_decode4 proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    ; DS:SI = source, ES:DI = target.
    mov    ax,[bp+arg_decode4_source_off]
    mov    dx,[bp+arg_decode4_source_seg]
    call   _normalize_axdx
    mov    si,ax
    mov    ds,dx
    mov    ax,[bp+arg_decode4_target_off]
    mov    dx,[bp+arg_decode4_target_seg]
    call   _normalize_axdx
    mov    di,ax
    mov    es,dx
    ; The limit gives the offset at which the output ends.
    mov    dx,[bp+arg_decode4_limit]
    mov    word ptr cs:target_start,di
    add    dx,di
    mov    word ptr cs:target_end,dx
    ; From here BP is the target segment, not the frame pointer.
    cld
    mov    bx,si                        ; DX:BX keeps the source pointer
    mov    dx,ds
    mov    bp,es
next_command:
    ; room = the bytes still allowed; stop when none are.
    mov    ax,cs:target_end
    sub    ax,di
    je     decode4_done
    mov    cs:room,ax
    mov    si,bx
    mov    ds,dx
    lodsb
    or     al,al
    js     long_form

    ; 0cccpppp pppppppp: copy c+3 bytes from p bytes back. CX = the count.
    mov    ah,al
    and    ah,0Fh
    mov    ch,al
    mov    cl,4
    shr    ch,cl
    mov    cl,ch
    xor    ch,ch
    add    cx,shortest_copy
    cmp    cx,word ptr cs:room
    jbe    back_fits
    mov    cx,word ptr cs:room
back_fits:
    ; AX = p, the distance back; copy from the target.
    lodsb
    mov    bx,si
    mov    si,di
    sub    si,ax
    mov    ds,bp
    rep movsb
    jmp    short next_command

    ; Bit 7 set: a copy or fill, the end, or literal bytes.
long_form:
    test   al,cmd_position_bit
    jne    from_start
    cmp    al,cmd_end
    je     decode4_done

    ; 10cccccc: c literal bytes.
    mov    cl,al
    and    cx,cmd_count_mask
    cmp    cx,word ptr cs:room
    jbe    literal_fits
    mov    cx,word ptr cs:room
literal_fits:
    rep movsb
    mov    bx,si
    jmp    short next_command

    ; The end: AX = bytes written.
decode4_done:
    mov    ax,di
    sub    ax,word ptr cs:target_start
    jmp    short decode4_return

    ; 11cccccc: CX = c+3, the count of the plain copy.
from_start:
    mov    cl,al
    and    cx,cmd_count_mask
    add    cx,shortest_copy
    cmp    al,cmd_fill
    jne    not_fill

    ; FEh: fill CX bytes with one value.
    lodsw
    mov    cx,ax
    lodsb
    mov    bx,si
    cmp    cx,word ptr cs:room
    jbe    fill_fits
    mov    cx,word ptr cs:room
fill_fits:
    rep stosb
    jmp    near ptr next_command

not_fill:
    ; FFh: a copy with a count of its own.
    cmp    al,cmd_long_copy
    jne    copy_position
    lodsw
    mov    cx,ax

    ; The source of the copy is the target itself, at a position.
copy_position:
    lodsw
    mov    bx,si
    add    ax,word ptr cs:target_start
    mov    si,ax
    mov    ds,bp
    cmp    cx,word ptr cs:room
    jbe    copy_fits
    mov    cx,word ptr cs:room
copy_fits:
    rep movsb
    jmp    near ptr next_command
decode4_return:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    bp
    retf
_resource_decode4 endp

; [2A02:00F8] Scratch of _resource_decode4. The last two words are not
; used.
target_start    dw 0
room            dw 0
target_end      dw 0
                dw 0
                dw 0

arg_decode3_source_seg equ 06h
arg_decode3_target_seg equ 08h

; [2A02:0102] unsigned far resource_decode3(unsigned source_segment,
;                        unsigned target_segment)
; Decodes a format 3 stream; both buffers start at offset 0 of their
; segment. The stream starts with a word (skipped), a 32-bit length of
; the output, a word n and n more bytes (skipped). Then runs, by their
; first byte:
;   0          a count word, high byte first, and a value
;   80h..FFh   negative: that many times the byte that follows
;   01h..7Fh   that many literal bytes
; Returns the sum of the run lengths (16 bits). Keeps all registers but
; AX; leaves the direction flag clear.
; ORIGINAL: decoding stops only when the length is used up exactly; a
; run that passes the end makes the count wrap round.
_resource_decode3 proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    cld
    mov    word ptr cs:written,0
    mov    es,[bp+arg_decode3_target_seg]
    mov    ds,[bp+arg_decode3_source_seg]
    xor    cx,cx
    xor    di,di
    xor    si,si
    ; Skip the first word, read the length, skip the n bytes.
    add    si,2
    mov    bx,[si]                      ; DX:BX = bytes left
    mov    dx,[si+2]
    add    si,4
    lodsw
    add    si,ax
next_run:
    ; CX is 0 here: it was used up by the run before.
    mov    cl,[si]
    inc    si
    or     cl,cl
    je     long_run
    js     short_run
    ; Literal bytes: words, then the odd one.
    add    word ptr cs:written,cx
    call   account_run
    shr    cx,1
    rep movsw
    adc    cx,cx
    rep movsb
    jmp    short run_done

long_run:
    mov    cx,[si]
    xchg   cl,ch
    add    si,2
    jmp    short repeat_run
short_run:
    neg    cl
repeat_run:
    ; A repeated byte.
    call   account_run
    lodsb
    add    word ptr cs:written,cx
    rep stosb
run_done:
    mov    ax,bx
    or     ax,dx
    jne    next_run
    jmp    short decode3_done

; Called before each run is written: takes its length CX from the bytes
; left in DX:BX and moves ES:DI on to an offset below 16. Changes AX.
account_run:
    sub    bx,cx
    sbb    dx,0
    push   di
    shr    di,1
    shr    di,1
    shr    di,1
    shr    di,1
    mov    ax,es
    add    ax,di
    mov    es,ax
    pop    di
    and    di,0Fh
    retn

; [2A02:0180] Bytes of all runs so far.
written dw 0
decode3_done:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    mov    ax,cs:written
    pop    bp
    retf
_resource_decode3 endp
ROW099_TEXT ends
end
