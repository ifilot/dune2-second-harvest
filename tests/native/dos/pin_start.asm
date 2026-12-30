; PINLOG.COM: put pin_log.asm (assembled to pin_log.bin) at D100:0000 and lead
; INT 60h to 63h to it, if that is not done yet. Then make one call with the
; number 3FFh, which marks the start of the program in the list of the calls.
; The batch file
; of a recording runs it before each start of the game.
bits 16
cpu 186
org 100h

        mov     ax,0d100h
        mov     es,ax
        cmp     word [es:24h],0         ; entry8
        jne     mark
        mov     si,code
        xor     di,di
        mov     cx,length
        cld
        rep     movsb
        push    word 0
        pop     es
        cli
        mov     si,code+2ah             ; entry0 to entry3
        mov     di,60h*4
        mov     cx,4
vector: movsw
        mov     ax,0d100h
        stosw
        loop    vector
        sti
mark:   int     63h
        db      0ffh
        int     20h

code:   incbin "pin_log.bin"
length  equ $-code
