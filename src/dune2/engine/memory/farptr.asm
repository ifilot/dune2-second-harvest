; The far pointer library: normalizing a segment:offset pair, adding a
; long to it, the distance between two pointers, a copy that allows the
; blocks to overlap, and the reversal of the bytes of a long or a word.
; Resident, segment 21F8 (directory row 44), 0008..03D7. One original
; source file, hand-written assembly; the names are assigned,
; not historical.
;
; Main data: six scratch variables of the copy, in the code segment.
;
; All routines are far and take their arguments on the stack in the C
; way. A far result comes back in DX:AX. A "linear address" below is
; segment * 16 + offset.
ROW044_TEXT segment word public 'CODE'
assume cs:ROW044_TEXT
public _pointer_normalize, _pointer_alias, _pointer_add, _pointer_difference
public _pointer_move, _pointer_swap32, _pointer_swap16

; [21F8:0008] Scratch of _pointer_move, in the code segment: the move is
; not reentrant. The two "end" pointers are the address of the last word
; of a block (start + length - 2).
copy_source dd 0
copy_source_end dd 0
copy_destination dd 0
copy_destination_end dd 0
copy_chunks dw 0                        ; whole pieces of 0FFE0h bytes
copy_remaining dw 0                     ; bytes left after them

; The arguments of the routines that take one pointer first.
arg_pointer_off   equ 06h
arg_pointer_seg   equ 08h

; [21F8:001C] void far *pointer_normalize(void far *pointer)
; Returns the same address with an offset below 16. Destroys BX, CL.
; Nothing in the program calls it.
_pointer_normalize:
    push   bp
    mov    bp,sp
    mov    dx,word ptr [bp+arg_pointer_seg]
    mov    ax,word ptr [bp+arg_pointer_off]
    mov    bx,ax
    mov    cl,04h
    shr    bx,cl
    add    dx,bx
    and    ax,0fh
    pop    bp
    retf

; The offset bias of the "high offset" form of a pointer, and what is
; added to the paragraph number to make up for it (-0FFFh).
high_offset       equ 0FFF0h
high_segment_bias equ 0F001h

; [21F8:0032] void far *pointer_alias(void far *pointer)
; Returns the same address with an offset at the top of the segment,
; FFEFh..FFFEh, so that a copy going downwards has the whole segment
; below it. The offset is never FFFFh, where a word would cross the end
; of the segment: that address is written with FFEFh in the next segment.
; Destroys BX. Nothing in the program calls it.
; ORIGINAL: for a linear address below 0FFF0h the segment subtraction
; wraps round 16 bits.
_pointer_alias:
    push   bp
    mov    bp,sp
    mov    dx,word ptr [bp+arg_pointer_seg]
    xor    bx,bx

    ; BX:DX = linear address of the pointer.
    shl    dx,1
    rcl    bx,1
    shl    dx,1
    rcl    bx,1
    shl    dx,1
    rcl    bx,1
    shl    dx,1
    rcl    bx,1
    add    dx,word ptr [bp+arg_pointer_off]
    adc    bx,00h

    ; AX = the biased offset, DX = the paragraph number less 0FFFh.
    mov    ax,dx
    and    ax,0fh
    add    ax,high_offset
    shr    bx,1
    rcr    dx,1
    shr    bx,1
    rcr    dx,1
    shr    bx,1
    rcr    dx,1
    shr    bx,1
    rcr    dx,1
    add    dx,high_segment_bias
    cmp    ax,0ffffh
    jne    alias_done
    inc    dx
    sub    ax,010h
alias_done:
    pop    bp
    retf

arg_add_low       equ 0Ah
arg_add_high      equ 0Ch

; [21F8:0077] void far *pointer_add(void far *pointer,
;                                   unsigned long displacement)
; Returns pointer + displacement, normalized. The sum is made in 32 bits,
; so a negative long moves the pointer down. Destroys BX.
_pointer_add:
    push   bp
    mov    bp,sp
    mov    dx,word ptr [bp+arg_pointer_seg]
    xor    bx,bx
    shl    dx,1
    rcl    bx,1
    shl    dx,1
    rcl    bx,1
    shl    dx,1
    rcl    bx,1
    shl    dx,1
    rcl    bx,1
    add    dx,word ptr [bp+arg_pointer_off]
    adc    bx,00h

    ; Add the displacement, then split into paragraph and rest.
    add    dx,word ptr [bp+arg_add_low]
    adc    bx,word ptr [bp+arg_add_high]
    mov    ax,dx
    and    ax,0fh
    shr    bx,1
    rcr    dx,1
    shr    bx,1
    rcr    dx,1
    shr    bx,1
    rcr    dx,1
    shr    bx,1
    rcr    dx,1
    pop    bp
    retf

arg_first_off     equ 06h
arg_first_seg     equ 08h
arg_second_off    equ 0Ah
arg_second_seg    equ 0Ch

; [21F8:00B2] long far pointer_difference(void far *first,
;                                         void far *second)
; Returns the linear address of first less that of second. Destroys BX,
; CX. Nothing in the program calls it.
_pointer_difference:
    push   bp
    mov    bp,sp

    ; DX:AX = linear address of first.
    mov    ax,word ptr [bp+arg_first_seg]
    mov    dx,00h
    shl    ax,1
    rcl    dx,1
    shl    ax,1
    rcl    dx,1
    shl    ax,1
    rcl    dx,1
    shl    ax,1
    rcl    dx,1
    add    ax,word ptr [bp+arg_first_off]
    adc    dx,00h

    ; CX:BX = linear address of second.
    mov    bx,word ptr [bp+arg_second_seg]
    mov    cx,00h
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    add    bx,word ptr [bp+arg_second_off]
    adc    cx,00h
    sub    ax,bx
    sbb    dx,cx
    pop    bp
    retf

arg_move_dest_off   equ 06h
arg_move_dest_seg   equ 08h
arg_move_source_off equ 0Ah
arg_move_source_seg equ 0Ch
arg_move_length_low equ 0Eh
arg_move_length_high equ 10h

; A long block is moved in pieces that keep SI and DI inside a segment.
move_piece_bytes  equ 0FFE0h
move_piece_words  equ 07FF0h

; [21F8:00F3] void far pointer_move(void far *destination,
;                                   void far *source, long length)
; Copies length bytes and allows the blocks to overlap: upwards when the
; source lies above the destination, downwards when it lies below,
; nothing when they are the same. Keeps BP, DS, SI, DI; destroys AX, BX,
; CX, DX, ES; leaves the direction flag clear. Nothing in the program
; calls it.
; DEFECT: a length of 1 skips the setting up of the scratch pointers
; and copies one byte between the ones that the call before left.
_pointer_move:
    push   bp
    mov    bp,sp
    push   ds
    push   si
    push   di
    cld
    ; DX:AX = length - 2, the distance from the first word to the last.
    ; A borrow means a length of 0 or 1.
    mov    ax,word ptr [bp+arg_move_length_low]
    mov    dx,word ptr [bp+arg_move_length_high]
    sub    ax,02h
    sbb    dx,00h
    jae    move_setup
    jmp    near ptr move_short_length
move_setup:

    ; copy_source = the source, normalized.
    les    di,dword ptr [bp+arg_move_source_off]
    push   ax
    push   bx
    mov    ax,es
    mov    bx,di
    shr    bx,1
    shr    bx,1
    shr    bx,1
    shr    bx,1
    add    ax,bx
    mov    es,ax
    and    di,0fh
    pop    bx
    pop    ax
    mov    word ptr cs:copy_source,di
    mov    word ptr cs:copy_source+2,es

    ; copy_source_end = source + length - 2, normalized. CX:BX = the
    ; linear address: segment * 16 + offset, plus the distance.
    push   bx
    push   cx
    mov    bx,es
    xor    cx,cx
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    add    bx,di
    adc    cx,00h
    add    bx,ax
    adc    cx,dx

    ; Back to a segment and an offset below 16.
    mov    di,bx
    and    di,0fh
    shr    cx,1
    rcr    bx,1
    shr    cx,1
    rcr    bx,1
    shr    cx,1
    rcr    bx,1
    shr    cx,1
    rcr    bx,1
    mov    es,bx
    pop    cx
    pop    bx
    mov    word ptr cs:copy_source_end,di
    mov    word ptr cs:copy_source_end+2,es

    ; The same for the destination: copy_destination, normalized.
    les    di,dword ptr [bp+arg_move_dest_off]
    push   ax
    push   bx
    mov    ax,es
    mov    bx,di
    shr    bx,1
    shr    bx,1
    shr    bx,1
    shr    bx,1
    add    ax,bx
    mov    es,ax
    and    di,0fh
    pop    bx
    pop    ax
    mov    word ptr cs:copy_destination,di
    mov    word ptr cs:copy_destination+2,es

    ; copy_destination_end = destination + length - 2, normalized.
    push   bx
    push   cx
    mov    bx,es
    xor    cx,cx
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    shl    bx,1
    rcl    cx,1
    add    bx,di
    adc    cx,00h
    add    bx,ax
    adc    cx,dx

    ; Back to a segment and an offset below 16.
    mov    di,bx
    and    di,0fh
    shr    cx,1
    rcr    bx,1
    shr    cx,1
    rcr    bx,1
    shr    cx,1
    rcr    bx,1
    shr    cx,1
    rcr    bx,1
    mov    es,bx
    pop    cx
    pop    bx
    mov    word ptr cs:copy_destination_end,di
    mov    word ptr cs:copy_destination_end+2,es

    ; Split the length into whole pieces and the rest.
    mov    ax,word ptr [bp+arg_move_length_low]
    mov    dx,word ptr [bp+arg_move_length_high]
    mov    bx,move_piece_bytes
    div    bx
    mov    cs:copy_chunks,ax
    mov    word ptr cs:copy_remaining,dx

    ; Choose the direction by comparing the normalized pointers, segment
    ; first. Equal pointers need no move.
    mov    ax,word ptr cs:copy_source+2
    cmp    ax,word ptr cs:copy_destination+2
    ja     move_forward
    jb     move_backward
    mov    ax,word ptr cs:copy_source
    cmp    ax,word ptr cs:copy_destination
    ja     move_forward
    jb     move_backward
    jne    move_forward
    jmp    near ptr move_done

move_forward:
    lds    si,dword ptr cs:copy_source
    les    di,dword ptr cs:copy_destination
    cmp    word ptr cs:copy_chunks,00h
    je     forward_tail

    ; Upwards: each whole piece, then normalize both pointers again.
forward_chunk:
    mov    cx,move_piece_words
    rep movsw

    ; DS:SI, normalized.
    push   ax
    push   bx
    mov    ax,ds
    mov    bx,si
    shr    bx,1
    shr    bx,1
    shr    bx,1
    shr    bx,1
    add    ax,bx
    mov    ds,ax
    and    si,0fh
    pop    bx
    pop    ax

    ; ES:DI, normalized.
    push   ax
    push   bx
    mov    ax,es
    mov    bx,di
    shr    bx,1
    shr    bx,1
    shr    bx,1
    shr    bx,1
    add    ax,bx
    mov    es,ax
    and    di,0fh
    pop    bx
    pop    ax
    dec    word ptr cs:copy_chunks
    jne    forward_chunk

    ; The rest: words, then the odd byte (RCL picks up the carry of SHR).
forward_tail:
    mov    cx,word ptr cs:copy_remaining
    shr    cx,1
    rep movsw
    rcl    cx,1
    rep movsb
    jmp    near ptr move_done

move_backward:

    ; Downwards, from the last word of each block.
    std
    lds    si,dword ptr cs:copy_source_end
    les    di,dword ptr cs:copy_destination_end
    cmp    word ptr cs:copy_chunks,00h
    jne    backward_chunk
    jmp    near ptr backward_tail

    ; Before each piece both pointers are turned into the high offset
    ; form of _pointer_alias (the same arithmetic, written out).
backward_chunk:

    ; The source, DS:SI. BX:AX = its linear address.
    push   ax
    push   bx
    mov    ax,ds
    xor    bx,bx
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    add    ax,si
    adc    bx,00h

    ; Back to segment:offset, with the offset near 0FFFFh.
    mov    si,ax
    and    si,0fh
    add    si,high_offset
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    add    ax,high_segment_bias
    cmp    si,0ffffh
    jne    backward_first_source_set
    inc    ax
    sub    si,010h
backward_first_source_set:
    mov    ds,ax
    pop    bx
    pop    ax

    ; The destination, ES:DI, in the same way.
    push   ax
    push   bx
    mov    ax,es
    xor    bx,bx
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    add    ax,di
    adc    bx,00h

    ; Back to segment:offset, with the offset near 0FFFFh.
    mov    di,ax
    and    di,0fh
    add    di,high_offset
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    add    ax,high_segment_bias
    cmp    di,0ffffh
    jne    backward_first_destination_set
    inc    ax
    sub    di,010h
backward_first_destination_set:
    mov    es,ax
    pop    bx
    pop    ax

    ; Copy the piece downwards.
    mov    cx,move_piece_words
    rep movsw
    dec    word ptr cs:copy_chunks
    je     backward_tail
    jmp    near ptr backward_chunk

    ; The rest, after the same change of form.
backward_tail:

    ; The source, DS:SI.
    push   ax
    push   bx
    mov    ax,ds
    xor    bx,bx
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    add    ax,si
    adc    bx,00h

    ; Back to segment:offset, with the offset near 0FFFFh.
    mov    si,ax
    and    si,0fh
    add    si,high_offset
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    add    ax,high_segment_bias
    cmp    si,0ffffh
    jne    backward_tail_source_set
    inc    ax
    sub    si,010h
backward_tail_source_set:
    mov    ds,ax
    pop    bx
    pop    ax

    ; The destination, ES:DI, in the same way.
    push   ax
    push   bx
    mov    ax,es
    xor    bx,bx
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    shl    ax,1
    rcl    bx,1
    add    ax,di
    adc    bx,00h

    ; Back to segment:offset, with the offset near 0FFFFh.
    mov    di,ax
    and    di,0fh
    add    di,high_offset
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    shr    bx,1
    rcr    ax,1
    add    ax,high_segment_bias
    cmp    di,0ffffh
    jne    backward_tail_copy
    inc    ax
    sub    di,010h
backward_tail_copy:
    mov    es,ax
    pop    bx
    pop    ax

    ; Words, then the odd byte, as at forward_tail.
    mov    cx,word ptr cs:copy_remaining
    shr    cx,1
    rep movsw
    rcl    cx,1

    ; SI and DI are one byte below the last byte that is left.
    inc    si
    inc    di
    rep movsb
move_done:
    cld
    pop    di
    pop    si
    pop    ds
    pop    bp
    retf

    ; AX = length - 2: FFFFh stands for a length of 1.
move_short_length:
    cmp    ax,0ffffh
    jne    move_done
    lds    si,dword ptr cs:copy_source
    les    di,dword ptr cs:copy_destination
    movs   byte ptr es:[di],byte ptr ds:[si]
    jmp    short move_done

arg_reverse_low   equ 06h
arg_reverse_high  equ 08h

; [21F8:03BE] long far pointer_swap32(long value)
; Returns value with its four bytes in reverse order. Nothing in the
; program calls it.
_pointer_swap32:
    push   bp
    mov    bp,sp
    mov    dx,word ptr [bp+arg_reverse_low]
    mov    ax,word ptr [bp+arg_reverse_high]
    xchg   al,ah
    xchg   dl,dh
    pop    bp
    retf

arg_reverse_word  equ 06h

; [21F8:03CD] unsigned far pointer_swap16(unsigned value)
; Returns value with its two bytes exchanged. Nothing in the program
; calls it.
_pointer_swap16:
    push   bp
    mov    bp,sp
    mov    ax,word ptr [bp+arg_reverse_word]
    xchg   al,ah
    pop    bp
    retf

ROW044_TEXT ends
end
