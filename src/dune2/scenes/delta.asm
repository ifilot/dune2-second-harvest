; Block services inside far memory and the decoder of the XOR/copy delta
; command streams of the animations (called from wsa.c).
; Resident, segment 290D (directory row 86), 0008..02D8. One original
; source file, hand-written assembly; the names are assigned, not
; historical.
;
; How the routines relate: _wsa_delta_xor and _wsa_delta_page are called
; from C. Both normalize their two pointers with _wsa_delta_normalize;
; _wsa_delta_page then runs one of the two row decoders,
; _wsa_delta_xor_rows or _wsa_delta_copy_rows, which one macro builds.
;
; A delta stream is a run of commands; n, w and value are taken from it:
;   01..7F           n = the byte: n literal bytes follow, apply each
;   00 n value       apply value n times
;   81..FF           skip (byte - 80h) destination bytes
;   80 w             w = 0001h..7FFFh: skip w bytes
;                    w = 0: end of the stream
;                    w = 8000h..BFFFh: w - 8000h literal bytes follow
;                    w = C000h..FFFFh: value follows, w - C000h times
; To apply a byte is to XOR it into the destination, or in the copy
; decoder to store it.
.186
nosmart
locals
extrn _memory_normalize:far
ROW086_TEXT segment word public 'CODE'
assume cs:ROW086_TEXT
public _memory_swap, _memory_move
public _wsa_delta_normalize,_wsa_delta_xor,_wsa_delta_page
public _wsa_delta_xor_rows,_wsa_delta_copy_rows

arg_swap_first_seg equ 06h
arg_swap_first_off equ 08h
arg_swap_second_seg equ 0Ah
arg_swap_second_off equ 0Ch
arg_swap_count    equ 0Eh

; [290D:0008] void far memory_swap(unsigned first_seg, unsigned first_off,
;                                  unsigned second_seg,
;                                  unsigned second_off, unsigned count)
; Goes through two blocks of count bytes, upwards, without normalizing
; the pointers. Changes AL and the flags. Nothing in the program calls
; it.
; DEFECT: despite the name nothing is exchanged. Each byte of the first
; block is exchanged into the second, and the byte that comes out in AL
; is never written back: the effect is a copy from first to second.
_memory_swap proc far
    push   bp
    mov    bp,sp
    push   cx
    push   di
    push   ds
    push   es
    push   si
    mov    ds,word ptr [bp+arg_swap_first_seg]
    mov    si,word ptr [bp+arg_swap_first_off]
    mov    es,word ptr [bp+arg_swap_second_seg]
    mov    di,word ptr [bp+arg_swap_second_off]
    mov    cx,word ptr [bp+arg_swap_count]
    jcxz   @@done
    cld
@@next:
    lodsb
    xchg   byte ptr es:[di],al
    inc    di
    loop   @@next
@@done:
    pop    si
    pop    es
    pop    ds
    pop    di
    pop    cx
    pop    bp
    retf
_memory_swap endp

arg_move_seg      equ 06h
arg_move_source   equ 08h
arg_move_target   equ 0Ah
arg_move_count    equ 0Ch

; Local: 1 = copy upwards.
move_upwards      equ -2

; [290D:0030] void far memory_move(unsigned segment, unsigned source,
;                             unsigned target, unsigned count)
; Copies count bytes between two places of one segment that may overlap:
; upwards when target <= source, else downwards from the last byte. The
; direction is chosen from the two offsets as given; both pointers are
; then normalized. Keeps all registers; the direction flag is left clear,
; and is not touched when count is 0. Nothing in the program calls it.
_memory_move proc far
    push   bp
    mov    bp,sp
    sub    sp,2                         ; room for move_upwards
    push   ax
    push   cx
    push   dx
    push   di
    push   ds
    push   es
    push   si
    mov    ds,word ptr [bp+arg_move_seg]
    mov    si,word ptr [bp+arg_move_source]
    mov    es,word ptr [bp+arg_move_seg]
    mov    di,word ptr [bp+arg_move_target]
    ; Upwards is safe when the target does not lie above the source.
    cmp    di,si
    jbe    @@ascending
    mov    byte ptr [bp+move_upwards],0
    jmp    short @@chosen
@@ascending:
    mov    byte ptr [bp+move_upwards],1
@@chosen:
    ; Normalize DS:SI and ES:DI.
    push   ds
    push   si
    call   far ptr _memory_normalize
    add    sp,4
    mov    ds,dx
    mov    si,ax
    push   es
    push   di
    call   far ptr _memory_normalize
    add    sp,4
    mov    es,dx
    mov    di,ax
    mov    cx,word ptr [bp+arg_move_count]
    jcxz   @@done
    cmp    byte ptr [bp+move_upwards],0
    jne    @@forward
    ; Downwards: start at the last byte of each block.
    std
    add    si,cx
    dec    si
    add    di,cx
    dec    di
    rep movsb
    cld
    jmp    short @@done
@@forward:
    cld
    rep movsb
@@done:
    pop    si
    pop    es
    pop    ds
    pop    di
    pop    dx
    pop    cx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_memory_move endp

; The commands of a delta stream (see the head of the file).
delta_skip_base   equ 80h
delta_literal_base equ 8000h
delta_run_bit     equ 4000h

; Bytes of one row of the destination of the row decoders.
delta_row_bytes   equ 320

; [290D:0098] Makes DS:SI and ES:DI normalized (memory_normalize), for
; the two entries below. Register entry, called with PUSH CS and a near
; call. Keeps AX and DX.
_wsa_delta_normalize label byte
    push   ax
    push   dx
    push   ds
    push   si
    call   _memory_normalize
    add    sp,4
    mov    ds,dx
    mov    si,ax
    push   es
    push   di
    call   _memory_normalize
    add    sp,4
    mov    es,dx
    mov    di,ax
    pop    dx
    pop    ax
    retf

arg_delta_dest    equ 06h
arg_delta_source  equ 0Ah

; [290D:00B9] void far wsa_delta_xor(void far *destination,
;                                    void far *source)
; XORs the delta stream at source into the block at destination, which is
; one run of bytes. Changes AX and the flags only; leaves the direction
; flag clear.
; ORIGINAL: a count of 0 in a repeat or long command runs its loop 65536
; times; the stream is not checked.
_wsa_delta_xor label byte
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   dx
    push   di
    push   ds
    push   es
    push   si
    les    di,[bp+arg_delta_dest]
    lds    si,[bp+arg_delta_source]
    push   cs
    call   near ptr _wsa_delta_normalize
    cld
    xor    ax,ax
    mov    cx,ax
    ; AH stays 0 between commands, CX is 0 at the end of every loop.
linear_next:
    lodsb
    or     al,al
    jz     short linear_repeat
    js     short linear_skip
    ; 01..7F: literal bytes.
    mov    cl,al
linear_literal:
    lodsb
    xor    es:[di],al
    inc    di
    loop   linear_literal
    jmp    short linear_next
    ; 00: count and value.
linear_repeat:
    mov    cl,[si]
    inc    si
    lodsb
linear_repeat_byte:
    xor    es:[di],al
    inc    di
    loop   linear_repeat_byte
    jmp    short linear_next
    ; 80..FF: a short skip, or 80 with a word.
linear_skip:
    sub    al,delta_skip_base
    jz     short linear_extended
    add    di,ax
    jmp    short linear_next
    ; A word above 0 and below 8000h is a long skip.
linear_extended:
    lodsw
    or     ax,ax
    jle    short linear_command
    add    di,ax
    xor    ah,ah
    jmp    short linear_next
    ; Zero ends the stream; else a long run or a long literal.
linear_command:
    jz     short linear_done
    sub    ax,delta_literal_base
    test   ax,delta_run_bit
    jz     short linear_long_literal
    sub    ax,delta_run_bit
    mov    cx,ax
    lodsb
linear_long_repeat:
    xor    es:[di],al
    inc    di
    loop   linear_long_repeat
    xor    ah,ah
    jmp    short linear_next
linear_long_literal:
    mov    cx,ax
linear_long_byte:
    lodsb
    xor    es:[di],al
    inc    di
    loop   linear_long_byte
    xor    ah,ah
    jmp    short linear_next
linear_done:
    pop    si
    pop    es
    pop    ds
    pop    di
    pop    dx
    pop    cx
    pop    bx
    pop    bp
    retf

; The row decoders write rows BX bytes wide that lie 320 bytes apart.
; In: DS:SI the stream, ES:DI the start of the first row, BX the width,
; CX = 0, DX = 0 (the column), AH = 0, direction flag clear. Out: SI
; after the end command, DI the start of the last row reached; AL, CX,
; DX and the flags are changed. Register entry, called with PUSH CS and
; a near call. While one runs, the start of the current row is on the
; stack.

; One byte further; at the width, go to the start of the next row.
row_advance macro
    local stay
    inc    di
    inc    dx
    cmp    dx,bx
    jne    short stay
    xor    dx,dx
    pop    di
    add    di,delta_row_bytes
    push   di
stay:
endm

; AX bytes further, over as many row ends as that takes.
row_skip macro
    local again,done
    add    di,ax
    add    dx,ax
again:
    cmp    dx,bx
    jb     short done
    sub    dx,bx
    pop    di
    add    di,delta_row_bytes
    push   di
    add    di,dx
    jmp    short again
done:
endm

; The body of a row decoder. operation is the instruction that applies a
; byte (xor or mov); with_bp = 1 adds a frame on BP that nothing uses.
row_decoder macro operation,with_bp
    local next,repeat,repeat_byte,skip,extended,command
    local long_literal,long_repeat,short_byte,done,long_byte
    if     with_bp
    push   bp
    mov    bp,sp
    endif
    push   di
next:
    lodsb
    or     al,al
    jz     short repeat
    js     short skip
    mov    cl,al
short_byte:
    lodsb
    operation es:[di],al
    row_advance
    loop   short_byte
    jmp    short next
repeat:
    mov    cl,[si]
    inc    si
    lodsb
repeat_byte:
    operation es:[di],al
    row_advance
    loop   repeat_byte
    jmp    short next
skip:
    sub    al,delta_skip_base
    jz     short extended
    row_skip
    jmp    short next
extended:
    lodsw
    or     ax,ax
    jle    short command
    row_skip
    xor    ah,ah
    jmp    short next
command:
    jz     short done
    sub    ax,delta_literal_base
    test   ax,delta_run_bit
    jz     short long_literal
    sub    ax,delta_run_bit
    mov    cx,ax
    lodsb
long_repeat:
    operation es:[di],al
    row_advance
    loop   long_repeat
    xor    ah,ah
    jmp    near ptr next
long_literal:
    mov    cx,ax
long_byte:
    lodsb
    operation es:[di],al
    row_advance
    loop   long_byte
    xor    ah,ah
    jmp    near ptr next
done:
    pop    di
    if     with_bp
    pop    bp
    endif
    retf
endm

; [290D:0133] The row decoder that XORs.
_wsa_delta_xor_rows label byte
    row_decoder xor,1

; [290D:01EC] The row decoder that stores; it has no frame on BP.
_wsa_delta_copy_rows label byte
    row_decoder mov,0

arg_page_width    equ 0Eh
arg_page_copy     equ 10h

; [290D:02A1] void far wsa_delta_page(void far *destination,
;                      void far *source, unsigned width, int copy)
; Applies the delta stream at source to a picture width bytes wide in
; rows of 320 bytes: copy = 0 XORs, anything else stores. Changes AX and
; the flags only; leaves the direction flag clear.
_wsa_delta_page label byte
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   dx
    push   di
    push   ds
    push   es
    push   si
    les    di,[bp+arg_delta_dest]
    lds    si,[bp+arg_delta_source]
    push   cs
    call   near ptr _wsa_delta_normalize
    mov    bx,[bp+arg_page_width]
    cld
    xor    ax,ax
    mov    cx,ax
    mov    dx,ax
    cmp    word ptr [bp+arg_page_copy],0
    je     short page_xor
    push   cs
    call   near ptr _wsa_delta_copy_rows
    jmp    short page_done
page_xor:
    push   cs
    call   near ptr _wsa_delta_xor_rows
page_done:
    pop    si
    pop    es
    pop    ds
    pop    di
    pop    dx
    pop    cx
    pop    bx
    pop    bp
    retf
ROW086_TEXT ends
end
