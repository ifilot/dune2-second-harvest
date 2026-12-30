; The random number generator of the game and its seed.
;
; Directory row 94, [29E0:0006] to 29E0:002C, one original source file; the
; names are assigned, not historical.
;
; Main data: random_generator_state. The map generator (gameinit.c) and the
; recording of input (inputrec.c) set it to get a repeatable sequence.
; Build: TASM.
.8086

_DATA segment word public 'DATA'
public _random_generator_state
; [DS:6DB2] Bytes 0 to 2 are the state; the routine does not use byte 3.
_random_generator_state dd 12349876h
_DATA ends
DGROUP group _DATA

ROW094_TEXT segment byte public 'CODE'
assume cs:ROW094_TEXT

public _random_next

; [29E0:0006] unsigned far random_next(void)
; Steps the generator, a shift register of 24 bits, and returns a number 0
; to 255: byte 0 XOR byte 1 of the new state. It loads DGROUP itself, so it
; works with any DS; DS and SI are kept. The direction flag is not used.
_random_next proc far
    push   ds
    push   si
    mov    ax,DGROUP
    mov    ds,ax
    mov    si,offset DGROUP:_random_generator_state

    ; The carry starts as bit 1 of byte 0 and goes up through bytes 2
    ; and 1, which shift left.
    mov    al,[si]
    shr    al,1
    shr    al,1                         ; carry = bit 1 of byte 0
    rcl    byte ptr [si+2],1
    rcl    byte ptr [si+1],1

    ; The new top bit of byte 0 is bit 0 of (byte 0 / 4) - byte 0, less 1
    ; more if the bit that left byte 1 is 0. Byte 0 shifts right.
    cmc
    sbb    al,[si]
    shr    al,1
    rcr    byte ptr [si],1

    mov    al,[si]
    xor    al,[si+1]
    xor    ah,ah
    pop    si
    pop    ds
    retf
_random_next endp
ROW094_TEXT ends
end
