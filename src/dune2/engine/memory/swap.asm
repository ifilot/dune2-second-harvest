; Three routines that change the order of the bytes or words of a value,
; used for numbers stored high byte first in files and scripts.
; Resident, segment 29EC (directory row 96), 0006..002A. One original
; source file, hand-written assembly; the names are assigned,
; not historical.
.8086
ROW096_TEXT segment byte public 'CODE'
assume cs:ROW096_TEXT
public _long_swap_bytes, _word_swap_bytes, _long_swap_words

arg_long_low      equ 06h
arg_long_high     equ 08h

; [29EC:0006] unsigned long far long_swap_bytes(unsigned long value)
; Returns value with all four bytes in reverse order.
_long_swap_bytes proc far
    push   bp
    mov    bp,sp
    mov    ax,[bp+arg_long_low]
    mov    dx,[bp+arg_long_high]
    xchg   ah,dl
    xchg   al,dh
    pop    bp
    retf
_long_swap_bytes endp

arg_word          equ 06h

; [29EC:0015] unsigned far word_swap_bytes(unsigned value)
; Returns value with its two bytes exchanged.
_word_swap_bytes proc far
    push   bp
    mov    bp,sp
    mov    ax,[bp+arg_word]
    xchg   ah,al
    pop    bp
    retf
_word_swap_bytes endp

; [29EC:001F] long far long_swap_words(long value)
; Returns value with its two words exchanged: AX gets the high word, DX
; the low word. Nothing in the program calls it.
_long_swap_words proc far
    push   bp
    mov    bp,sp
    mov    ax,[bp+arg_long_high]
    mov    dx,[bp+arg_long_low]
    pop    bp
    retf
_long_swap_words endp
ROW096_TEXT ends
end
