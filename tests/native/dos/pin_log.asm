; A log inside the machine, for dos_probe.py --log. PINLOG.COM (pin_start.asm)
; puts it into free upper memory at D100:0000 before the game starts. The
; vectors 8 and 9 and the first bytes of the game's mouse_callback lead here;
; each entry writes one record and goes on to the game's own routine with all
; registers and flags as they were. A record costs about 400 instructions of
; the 333333 that pass between two ticks.
;
; In the copy of the game that is recorded, many functions begin with INT 60h
; to 63h and a byte where the original has PUSH BP and MOV BP,SP. The entries
; here do the work of those two and count the call; the number of the function,
; made of the interrupt and the byte, goes into the ring at C900:0000, with
; 8000h while the sample driver plays (the end of a sample is the work of an
; interrupt of the sound card, and the game polls for it). A call
; that a handler of an interrupt makes is not counted. So each record can say
; after how many calls the interrupt came, a place that the port has too.
;
; nasm -f bin. The first words are filled in by dos_probe.py.
bits 16
cpu 186
org 0

WATCHED equ 48
RECORD  equ 88+4*WATCHED
RECORDS equ 210
RING    equ 480h
CALLS   equ 0c900h              ; 32 KB for 16384 calls

count   dw 0, 0                 ; 00 records written, long
data    dw 0                    ; 04 segment of DGROUP
old8    dw 0, 0                 ; 06
old9    dw 0, 0                 ; 0A
mouse   dw 0, 0                 ; 0E mouse_callback behind its first bytes
place    dw RING                 ; 12 where the next record goes
fields  times 8 dw 0            ; 14 clock_ticks, rand, random_next, pointer,
                                ;    mouse_lock, clock_flags, spare
entries dw entry8, entry9, entrym, entry0, entry1, entry2, entry3     ; 24
calls   dw 0, 0                 ; 32 calls counted, long
play    dw 0, 0                 ; 36 the state of the sample driver, far
taken   dw 0                    ; 3A calls that dos_probe.py has read
inside  dw 0                    ; 3C handlers at work
junk    dw 0
read    dw 0                    ; 40 records that dos_probe.py has read, and
                                ; the longs of the game to note in each
watched times WATCHED dw 0      ; 42

entry8:
        push    word 8
        call    log
        add     sp,2
        inc     word [cs:inside]
        pushf
        call    far [cs:old8]
        dec     word [cs:inside]
        iret
entry9:                                 ; the byte of the keyboard above the 9
        push    ax
        push    bp
        mov     bp,sp
        push    ax
        in      al,60h
        mov     ah,al
        mov     al,9
        mov     [bp+2],ax
        pop     ax
        pop     bp
        call    log
        add     sp,2
        inc     word [cs:inside]
        pushf
        call    far [cs:old9]
        dec     word [cs:inside]
        iret
entrym:
        push    word 33h
        call    log
        add     sp,2
        inc     word [cs:inside]
        push    cs
        push    word back
        push    bp
        mov     bp,sp
        sub     sp,4
        jmp     far [cs:mouse]
back:   dec     word [cs:inside]
        retf

entry0: push    word 0
        jmp     short called
entry1: push    word 100h
        jmp     short called
entry2: push    word 200h
        jmp     short called
entry3: push    word 300h
called: push    bp
        mov     bp,sp                   ; bp, 2 high byte, 4 ip, 6 cs, 8 flags
        push    ax
        push    bx
        push    ds
        lds     bx,[bp+4]
        mov     al,[bx]                 ; the byte behind the INT
        mov     ah,[bp+3]
        inc     word [bp+4]
        cmp     word [cs:inside],0
        jne     counted
        lds     bx,[cs:play]
        cmp     word [bx],2             ; it plays
        jne     still
        or      ah,80h
still:  push    word CALLS
        pop     ds
full:   mov     bx,[cs:calls]           ; the ring is full: stand still until
        sub     bx,[cs:taken]           ; dos_probe.py has read it
        cmp     bx,16300
        jae     full
        mov     bx,[cs:calls]
        shl     bx,1
        and     bx,7fffh
        mov     [bx],ax
        add     word [cs:calls],1
        adc     word [cs:calls+2],0
counted:
        pop     ds
        pop     bx
        pop     ax
        push    word [bp+8]             ; the old bp goes where the flags lay,
        push    word [bp]               ; and there bp and sp shall point
        pop     word [bp+8]
        popf                            ; interrupts as before
        lea     bp,[bp+8]
        pop     word [cs:junk]
        pop     word [cs:junk]
        retf

; Stack at entry: return, kind, then ip, cs (and flags for an interrupt).
log:
        pushf
        cli                             ; the handler of the mouse runs with
        pusha                           ; interrupts, and one record at a time
        push    ds
        push    es
        cld
late:   mov     ax,[cs:count]           ; as at full
        sub     ax,[cs:read]
        cmp     ax,RECORDS-2
        jae     late
        mov     bx,sp           ; bx+4: di si bp sp bx dx cx ax flags ret kind
        push    cs
        pop     es
        mov     di,[cs:place]
        mov     ax,[cs:count]
        stosw                           ; 00
        mov     ax,[ss:bx+24]
        stosw                           ; 02 kind
        mov     ax,[ss:bx+26]
        stosw                           ; 04 ip
        mov     ax,[ss:bx+28]
        stosw                           ; 06 cs
        mov     ax,ss
        stosw                           ; 08
        mov     ax,[ss:bx+8]
        stosw                           ; 0A bp
        mov     si,ax
        mov     cx,8                    ; 0C the return addresses
frame:  cmp     si,bx
        jbe     none
        cmp     si,0fff8h
        jae     none
        mov     ax,[ss:si+2]
        stosw
        mov     ax,[ss:si+4]
        stosw
        mov     ax,[ss:si]
        cmp     ax,si
        ja      next
        mov     ax,0ffffh
next:   mov     si,ax
        loop    frame
        jmp     framed
none:   xor     ax,ax
        stosw
        stosw
        loop    none
framed: mov     ds,[cs:data]
        mov     si,[cs:fields]          ; 2C clocks
        mov     cx,6
        rep     movsw
        mov     si,[cs:fields+2]        ; 38 rand
        movsw
        movsw
        mov     si,[cs:fields+4]        ; 3C random_next
        movsw
        movsw
        mov     si,[cs:fields+6]        ; 40 pointer
        movsw
        movsw
        mov     ax,[ss:bx+18]           ; 44 ax bx cx dx
        stosw
        mov     ax,[ss:bx+12]
        stosw
        mov     ax,[ss:bx+16]
        stosw
        mov     ax,[ss:bx+14]
        stosw
        mov     si,[cs:fields+8]        ; 4C mouse_lock
        movsw
        mov     si,[cs:fields+10]       ; 4E clock_flags
        movsw
        mov     ax,[cs:calls]           ; 50 calls
        stosw
        mov     ax,[cs:calls+2]
        stosw
        mov     ax,[cs:inside]          ; 54
        stosw
        xor     ax,ax
        stosw
        xor     bx,bx                   ; 58
more:   mov     si,[cs:bx+watched]
        movsw
        movsw
        inc     bx
        inc     bx
        cmp     bx,2*WATCHED
        jb      more
        cmp     di,RING+RECORD*RECORDS
        jb      kept
        mov     di,RING
kept:   mov     [cs:place],di
        add     word [cs:count],1
        adc     word [cs:count+2],0
        pop     es
        pop     ds
        popa
        popf
        ret
