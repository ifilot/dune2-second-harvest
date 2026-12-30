; Colour remapping: pass the colour table of a sprite, or a rectangle of a
; page, through a table of 256 colours.
;
; Directory row 95, [29E2:000E] to 29E2:00A5, one original source file; the
; names are assigned, not historical.
;
; Main data: none of its own; page_row_offsets gives the offset of each row
; of a page.
; How the routines relate: they do not call each other.
; Build: TASM.
.8086
nosmart
extrn _resource_slot:far                ; 228D:000C
extrn _page_row_offsets:dword           ; DS:5DD6, far pointer to row offsets

SCREEN_WIDTH equ 320
; The head of a sprite.
SPRITE_HAS_COLORS equ 1                 ; bit of byte 0: own colour table
SPRITE_COLORS equ 10                    ; offset of that table
SPRITE_COLOR_COUNT equ 16

; Arguments in the stack frame of sprite_colors_remap.
arg_sprite equ 6
arg_table equ 10
; Arguments in the stack frame of page_rect_remap.
arg_x equ 6
arg_y equ 8
arg_width equ 10
arg_height equ 12
arg_slot equ 14
arg_rect_table equ 16

ROW095_TEXT segment word public 'CODE'
assume cs:ROW095_TEXT
public _sprite_colors_remap, _page_rect_remap

; [29E2:000E] void far sprite_colors_remap(void far *sprite,
;                                          unsigned char far *table)
; If the sprite has its own table of 16 colours, replaces each of them by
; table[colour]. A zero segment in either pointer does nothing. All
; registers are kept. The direction flag is the caller's.
; DEFECT: DX:AX is loaded with the sprite pointer before the pops, which put
; the caller's DX and AX back, so nothing is returned
; (original-defects-notes.txt).
_sprite_colors_remap proc far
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

    ; Only the segment words are tested.
    cmp    word ptr [bp+arg_sprite+2],0
    je     short colors_done
    cmp    word ptr [bp+arg_table+2],0
    je     short colors_done

    ; ES:DI = sprite, DS:SI = table.
    les    di,dword ptr [bp+arg_sprite]
    lds    si,dword ptr [bp+arg_table]
    mov    al,es:[di]
    test   al,SPRITE_HAS_COLORS
    je     short colors_done

    ; Translate the colour table in place.
    add    di,SPRITE_COLORS
    mov    bx,si
    mov    cx,SPRITE_COLOR_COUNT
colors_next:
    mov    al,es:[di]
    xlat
    stosb
    loop   colors_next

colors_done:
    mov    dx,[bp+arg_sprite+2]         ; replaced by the pops below
    mov    ax,[bp+arg_sprite]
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
_sprite_colors_remap endp

; [29E2:0051] void far page_rect_remap(int x, int y, int width, int height,
;                                      int slot, unsigned char far *table)
; Replaces each pixel of a rectangle, x and width in pixels, by table[pixel].
; The page is the one that resource_slot gives for slot: element
; (slot & 15) | 1 of page_segments. A zero segment of the table does nothing.
; All registers it uses are kept; the direction flag is left clear.
; ORIGINAL: a width or height of 0 is not checked and counts as 65536.
_page_rect_remap proc far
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
    cld

    ; ES:DI = first pixel: the page, plus the offset of row y, plus x.
    push   word ptr [bp+arg_slot]
    call   _resource_slot
    add    sp,2
    mov    es,dx
    mov    di,ax
    lds    si,dword ptr _page_row_offsets
    mov    bx,[bp+arg_y]
    shl    bx,1
    add    di,[bx+si]
    add    di,[bp+arg_x]

    ; DS:BX = table, DX = rows to do.
    cmp    word ptr [bp+arg_rect_table+2],0
    je     short rect_done
    lds    si,dword ptr [bp+arg_rect_table]
    mov    bx,si
    mov    dx,[bp+arg_height]
rect_row:
    mov    cx,[bp+arg_width]
rect_pixel:
    mov    al,es:[di]
    xlat
    stosb
    loop   rect_pixel

    ; To the same x of the next row.
    add    di,SCREEN_WIDTH
    sub    di,[bp+arg_width]
    dec    dx
    jne    short rect_row
rect_done:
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
_page_rect_remap endp
ROW095_TEXT ends
end
