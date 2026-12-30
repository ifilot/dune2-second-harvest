; The copy of a far block of any length, and the normalizing of a far
; pointer. A pointer whose segment is F000h or above is not an address:
; it stands for a place in the pool in extended memory
; (pool_pointer_make, xmspool.c). The copy hands such a pointer to the
; pool routines and the normalizers leave it as it is.
; Resident, segment 293A (directory row 87), 0008..010A. One original
; source file, hand-written assembly; the names are assigned, not
; historical.
;
; How the routines relate: _normalize_axdx is the arithmetic of
; _memory_normalize with register arguments, for the decoders
; (decode.asm).
extrn _pool_copy_from:far, _pool_copy_between:far, _pool_copy_to:far
ROW087_TEXT segment byte public 'CODE'
assume cs:ROW087_TEXT
public _memory_copy, _memory_normalize
public _normalize_axdx

; A segment word from here up stands for a place in the pool
; (POOL_TOKEN_SEGMENT of types.h).
pool_token_segment equ 0F000h

; The bits of CX that say which side of a copy is in the pool.
copy_from_pool    equ 1
copy_to_pool      equ 2

; Words in one piece of a long copy (32768 bytes).
copy_chunk_words  equ 4000h

arg_copy_source_off equ 06h
arg_copy_source_seg equ 08h
arg_copy_dest_off equ 0Ah
arg_copy_dest_seg equ 0Ch
arg_copy_size_low equ 0Eh
arg_copy_size_high equ 10h

; [293A:0008] void far memory_copy(void far *source,
;                        void far *destination, unsigned long size)
; Copies size bytes, upwards. All registers are kept; the direction flag
; is cleared for a copy within conventional memory.
; ORIGINAL: blocks that overlap are not provided for.
_memory_copy proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   dx
    push   ds
    push   si
    push   es
    push   di

    ; CX = which of the two pointers are places in the pool.
    xor    cx,cx
    mov    ax,[bp+arg_copy_source_seg]
    cmp    ax,pool_token_segment
    jb     copy_check_destination
    or     cx,copy_from_pool
copy_check_destination:
    mov    ax,[bp+arg_copy_dest_seg]
    cmp    ax,pool_token_segment
    jb     copy_route
    or     cx,copy_to_pool
copy_route:
    cmp    cx,0
    je     copy_conventional

    ; The same three arguments for the pool routine.
    push   word ptr [bp+arg_copy_size_high]
    push   word ptr [bp+arg_copy_size_low]
    push   word ptr [bp+arg_copy_dest_seg]
    push   word ptr [bp+arg_copy_dest_off]
    push   word ptr [bp+arg_copy_source_seg]
    push   word ptr [bp+arg_copy_source_off]
    cmp    cx,copy_from_pool
    jne    copy_to_extended

    ; DEFECT: CX is 1 here, so the copy from pool to pool is never
    ; reached and CX = 3 goes to _pool_copy_to (original-defects-notes.txt).
    cmp    cx,copy_from_pool+copy_to_pool
    je     copy_between_extended
    call   _pool_copy_from
    add    sp,12
    jmp    short copy_done
copy_between_extended:
    call   _pool_copy_between
    add    sp,12
    jmp    short copy_done
copy_to_extended:
    call   _pool_copy_to
    add    sp,12
    jmp    short copy_done
copy_conventional:

    ; Both in conventional memory. DS:SI and ES:DI = the pointers,
    ; normalized.
    cld
    mov    cl,4
    mov    ax,[bp+arg_copy_source_off]
    mov    si,ax
    shr    ax,cl
    add    ax,[bp+arg_copy_source_seg]
    mov    ds,ax
    and    si,15
    mov    ax,[bp+arg_copy_dest_off]
    mov    di,ax
    shr    ax,cl
    add    ax,[bp+arg_copy_dest_seg]
    mov    es,ax
    and    di,15

    ; BX = number of 32768 byte pieces, CX = the rest in words, carry =
    ; the odd byte.
    mov    cx,[bp+arg_copy_size_low]
    mov    bx,[bp+arg_copy_size_high]
    shl    cx,1
    rcl    bx,1
    shr    cx,1
    shr    cx,1
    rep movsw
    adc    cx,0
    rep movsb
    or     bx,bx
    je     copy_done

    ; The whole pieces, with both pointers normalized before each.
copy_large_chunk:
    mov    cl,4
    mov    dx,si
    shr    dx,cl
    mov    ax,ds
    add    ax,dx
    mov    ds,ax
    and    si,15
    mov    dx,di
    shr    dx,cl
    mov    ax,es
    add    ax,dx
    mov    es,ax
    and    di,15
    mov    cx,copy_chunk_words
    rep movsw
    dec    bx
    jne    copy_large_chunk
copy_done:
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_memory_copy endp

arg_normalize_off equ 06h
arg_normalize_seg equ 08h

; [293A:00D2] void far *memory_normalize(void far *pointer)
; Returns the same address with an offset below 16; a place in the pool
; comes back unchanged. Changes AX, DX and the flags only.
_memory_normalize proc far
    push   bp
    mov    bp,sp
    mov    ax,[bp+arg_normalize_off]
    mov    dx,[bp+arg_normalize_seg]
    cmp    dx,pool_token_segment
    jae    normalize_stack_done
    push   ax
    shr    ax,1
    shr    ax,1
    shr    ax,1
    shr    ax,1
    add    dx,ax
    pop    ax
    and    ax,15
normalize_stack_done:
    mov    sp,bp
    pop    bp
    retf
_memory_normalize endp

; [293A:00F4] The same for a pointer in DX:AX (segment:offset), result in
; DX:AX. Not callable from C. Changes the flags besides.
_normalize_axdx proc far
    cmp    dx,pool_token_segment
    jae    normalize_register_done
    push   ax
    shr    ax,1
    shr    ax,1
    shr    ax,1
    shr    ax,1
    add    dx,ax
    pop    ax
    and    ax,15
normalize_register_done:
    retf
_normalize_axdx endp
ROW087_TEXT ends
end
