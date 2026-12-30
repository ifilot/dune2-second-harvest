; Copy of the changed words of a page to the screen. A shadow copy in memory
; holds what the screen already shows, so that only words that differ are
; written to video memory.
;
; Directory row 35, [1B37:0002] to 1B37:0057, one original source file; the
; name is assigned, not historical.
;
; Main data: page_row_offsets (offset of each row in a page) and
; page_segments, both defined elsewhere.
; Build: TASM.
DGROUP group _DATA
_DATA segment word public 'DATA'
extrn _page_row_offsets:dword,_page_segments:word
_DATA ends

; Arguments of page_show_changes in the stack frame.
arg_y equ 6
arg_height equ 8
arg_page equ 10
arg_shadow equ 12

PAGE_CHANGES_TEXT segment word public 'CODE'
assume cs:PAGE_CHANGES_TEXT,ds:DGROUP
public _page_show_changes

; [1B37:0002] void far page_show_changes(int y, int height, int page,
;                                        unsigned char far *shadow)
; Compares height rows of the page, from row y on, with the shadow, whose
; first byte stands for the start of row y. Each word that differs is
; written to the shadow and to the same place of page 0, the screen. All
; registers it uses are kept; the direction flag is left clear.
; DEFECT: a difference in the last word compared is not copied.
_page_show_changes proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    push   ds
    push   si
    cld

    ; SI = offset of row y; CX = words in height rows, taken as half of
    ; the offset of row number height.
    les    di,_page_row_offsets
    mov    bx,[bp+arg_y]
    shl    bx,1
    mov    si,es:[bx+di]
    mov    bx,[bp+arg_height]
    shl    bx,1
    mov    cx,es:[bx+di]
    shr    cx,1

    ; DS:SI = page, ES:DI = shadow; DX = segment of page 0, BX = segment
    ; of the shadow, to switch ES between the two.
    mov    dx,_page_segments
    mov    bx,[bp+arg_page]
    shl    bx,1
    mov    ax,_page_segments[bx]
    mov    ds,ax
    les    di,dword ptr [bp+arg_shadow]
    mov    bx,es

page_compare:
    repe cmpsw
    jcxz   page_done                    ; DEFECT: also skips a
                                        ; difference in the last word

    ; Back to the word that differs: into the shadow, then to the screen
    ; at the same offset.
    dec    si
    dec    si
    dec    di
    dec    di
    mov    ax,[si]
    stosw
    mov    es,dx
    mov    es:[si],ax
    inc    si
    inc    si
    mov    es,bx
    jmp    short page_compare

page_done:
    pop    si
    pop    ds
    pop    di
    pop    es
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_page_show_changes endp
PAGE_CHANGES_TEXT ends
end
