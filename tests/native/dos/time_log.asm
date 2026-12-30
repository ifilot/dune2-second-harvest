; The stop watch of time_probe.py, at D100:0000. The first three bytes of a
; function that is timed (PUSH BP, MOV BP,SP) are INT 60h and its number.
; The INT does those two instructions, reads the time stamp counter and puts
; `leave` in the place of the return address; there the counter is read
; again and a record is written. The function has to be a far one.
;
; The processor is DOSBox's with cputype=pentium_slow: RDTSC gives emulated
; cycles there, to the cycle.
;
; Record, 36 bytes: 0 number, 2 depth (functions at work around this one that
; are timed too), 4 begin, 8 end (low 32 bits), 0C twelve words of the stack:
; the arguments. A record for which the ring has no room is counted and lost.
bits 16
cpu 586
org 0

RECORD  equ 36
RECORDS equ 1500
SAVED   equ RECORD+4
STACK   equ 200h                        ; the functions at work, 40 bytes each
RING    equ STACK+64*SAVED

count   dd 0                            ; 00 records written
read    dw 0                            ; 04 those that were read, low word
lost    dw 0                            ; 06
entry   dw enter_                       ; 08
place   dw RING                         ; 0A
top     dw STACK                        ; 0C
junk    dw 0                            ; 0E

enter_: push    bp
        mov     bp,sp                   ; bp, 2 ip, 4 cs, 6 flags, 8 return, C arguments
        push    eax
        push    edx
        push    bx
        push    cx
        push    si
        push    di
        push    ds
        push    es
        cld
        lds     bx,[bp+2]
        xor     ax,ax
        mov     al,[bx]
        inc     word [bp+2]
        push    cs
        pop     es
        mov     di,[cs:top]
        stosw
        push    ax
        mov     ax,di
        sub     ax,STACK
        mov     cl,SAVED
        div     cl
        xor     ah,ah
        stosw
        pop     ax
        add     di,8
        push    ss
        pop     ds
        lea     si,[bp+0ch]
        mov     cx,12
        rep     movsw
        mov     ax,[bp+8]
        stosw
        mov     ax,[bp+0ah]
        stosw
        mov     [cs:top],di
        mov     word [bp+8],leave_
        mov     [bp+0ah],cs
        rdtsc
        mov     [cs:di-SAVED+4],eax
        pop     es
        pop     ds
        pop     di
        pop     si
        pop     cx
        pop     bx
        pop     edx
        pop     eax
        push    word [bp+6]             ; as in pin_log.asm
        push    word [bp]
        pop     word [bp+6]
        popf
        lea     bp,[bp+6]
        pop     word [cs:junk]
        retf

leave_: push    dword 0
        push    bp
        mov     bp,sp                   ; bp, 2 return
        pushf
        cli
        pushad
        push    ds
        push    es
        cld
        rdtsc
        push    cs
        pop     ds
        push    cs
        pop     es
        mov     si,[top]
        sub     si,SAVED
        mov     [top],si
        mov     [si+8],eax
        mov     ax,[si+RECORD]
        mov     [bp+2],ax
        mov     ax,[si+RECORD+2]
        mov     [bp+4],ax
        mov     ax,[count]
        sub     ax,[read]
        cmp     ax,RECORDS-1
        jae     full
        mov     di,[place]
        mov     cx,RECORD/2
        rep     movsw
        cmp     di,RING+RECORD*RECORDS
        jb      kept
        mov     di,RING
kept:   mov     [place],di
        inc     dword [count]
        jmp     done
full:   inc     word [lost]
done:   pop     es
        pop     ds
        popad
        popf
        pop     bp
        retf
