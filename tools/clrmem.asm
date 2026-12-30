; CLRMEM: put the memory a DOS program can get into the state of a new
; machine: all free extended memory (XMS) and conventional memory are 0.
; Does nothing to memory that is in use. Prints a line when a step fails.
;
; Why: what bcc 3.1 makes can depend on what the program before it left in
; extended memory. ui/widget.c of v1.07 comes out 2 bytes longer after
; ui/stratmap.c. tools/build_dune2.py runs this in front of every
; compilation; it holds the bytes that this command gives:
;   nasm -f bin -o CLRMEM.COM tools/clrmem.asm
BITS 16
ORG 100h
    mov sp,stack_top
    mov bx,(stack_top-$$+100h+15)>>4
    mov ah,4ah
    int 21h                     ; keep only this program's own memory
    cld
    ; conventional memory: take the largest block until none is left;
    ; DOS gives all of them back when the program ends
.next:
    mov bx,0ffffh
    mov ah,48h
    int 21h
    or bx,bx
    jz .extended
    mov ah,48h
    int 21h
    jc .extended
    mov es,ax
    mov dx,bx
.fill:
    xor di,di
    xor ax,ax
    mov cx,8
    rep stosw
    mov ax,es
    inc ax
    mov es,ax
    dec dx
    jnz .fill
    jmp .next
.extended:
    mov ax,4300h
    int 2fh
    cmp al,80h
    jne .done                   ; no XMS driver
    mov ax,4310h
    int 2fh
    mov [driver],bx
    mov [driver+2],es
    mov ah,8
    call far [driver]           ; ax = largest free block in KB
    or ax,ax
    jz .done
    mov [left],ax
    mov dx,ax
    mov ah,9
    call far [driver]           ; dx = handle
    or ax,ax
    jz .failed
    mov [handle],dx
    mov [to_handle],dx
    push cs
    pop es
    mov di,zeros
    xor ax,ax
    mov cx,512
    rep stosw
    mov [from+2],cs
.move:
    mov si,packet
    mov ah,0bh
    call far [driver]
    or ax,ax
    jz .failed
    add word [target],1024
    adc word [target+2],0
    dec word [left]
    jnz .move
    mov dx,[handle]
    mov ah,0ah
    call far [driver]
.done:
    mov ax,4c00h
    int 21h
.failed:
    push cs
    pop ds
    mov dx,message
    mov ah,9
    int 21h
    mov ax,4c01h
    int 21h
message:    db 'CLRMEM: extended memory not cleared',13,10,'$'
packet:     dd 1024
            dw 0
from:       dw zeros,0
to_handle:  dw 0
target:       dd 0
driver:     dd 0
left:       dw 0
handle:     dw 0
    align 2
code_end:
zeros       equ code_end
stack_top   equ code_end+1024+256
