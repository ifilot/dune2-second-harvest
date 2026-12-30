; The stipple that marks a disabled widget: a chess board of single pixels
; over a rectangle. ui_widget_draw_stippled (widggrey.c) is its only caller.
;
; Resident segment 27C1 (directory row 81), 0006..00EE. One hand-written
; assembly source file; the names are assigned, not historical.
;
; Build: tasm.
; EXACT: SMART in front of "and dx,1". With NOSMART the assembler gives it
; a 16 bit constant where the original has a byte. The NOSMART above it
; changes nothing.
.8086
nosmart
DGROUP group _DATA
_DATA segment byte public 'DATA'
_DATA ends
extrn _graphics_mode:word
extrn _page_selected:word               ; the page that is drawn on
extrn _page_row_offsets:dword           ; far pointer to a table: the
                                        ; offset of each row in a page
extrn _resource_slot_even:far

SCREEN_WIDTH  equ 320                   ; pixels, and bytes, in a row
SCREEN_HEIGHT equ 200                   ; rows
; The name is that of gui.h.
GRAPHICS_MGA  equ 3                     ; graphics_mode: 256 colours,
                                        ; one byte for each pixel

; Arguments of stipple.
arg_x         equ 6
arg_y         equ 8
arg_width     equ 10                    ; later the pairs in a row
arg_height    equ 12
arg_color     equ 14
; Its one local.
row_step      equ -2                    ; from the end of a row to the
                                        ; start of the next

STIPPLE_TEXT segment word public 'CODE'
assume cs:STIPPLE_TEXT, ds:DGROUP
public _stipple

; [27C1:0006] Put a colour on every second pixel of a rectangle, in the
; pattern of a chess board, on the selected page.
;   void far stipple(int x, int y, int width, int height,
;       unsigned color);
; Everything is in pixels of the screen; what lies outside is cut off. A
; pixel gets the low byte of color if x + y is even. The others keep what
; they show. Nothing is drawn in another graphics mode than GRAPHICS_MGA.
; Every register is kept. The direction flag must be clear on entry.
;
; DEFECT: y is compared with the width of the screen, 320, not with its
; height. For y from 200 to 319 the number of rows becomes 0 or negative,
; and the loop, which counts down to 0, runs for more than 65000 rows.
_stipple proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   ax
    push   bx
    push   cx
    push   dx
    push   ds
    push   es
    push   di
    push   si
    mov    ax,ds:[_graphics_mode]
    cmp    ax,GRAPHICS_MGA
    jne    short stipple_skip

    ; ES = the page.
    mov    ax,ds:[_page_selected]
    push   ax
    call   far ptr _resource_slot_even
    pop    ax
    mov    es,dx

    ; DI = x, CX = the width, cut at the left and the right edge.
    mov    di,[bp+arg_x]
    mov    cx,[bp+arg_width]
    cmp    cx,0
    jle    short stipple_skip
    cmp    di,SCREEN_WIDTH
    jge    short stipple_skip
    or     di,di
    jns    short clip_right
    jmp    short clip_left
stipple_skip:
    jmp    near ptr done
clip_left:
    add    di,cx
    cmp    di,0
    jle    short stipple_skip
    mov    cx,di
    mov    di,0
clip_right:
    mov    bx,cx
    add    bx,di
    cmp    bx,SCREEN_WIDTH
    jl     short row_stride
    mov    cx,SCREEN_WIDTH
    sub    cx,di
row_stride:
    mov    word ptr [bp+row_step],SCREEN_WIDTH
    sub    [bp+row_step],cx

    ; BX = y, SI = the height, cut at the top and the bottom.
    mov    bx,[bp+arg_y]
    mov    si,[bp+arg_height]
    cmp    si,0
    jle    short done
    cmp    bx,SCREEN_WIDTH
    jge    short done
    or     bx,bx
    jns    short clip_bottom
    add    bx,si
    cmp    bx,0
    jle    short done
    mov    si,bx
    mov    bx,0
clip_bottom:
    mov    ax,si
    add    ax,bx
    cmp    ax,SCREEN_HEIGHT
    jl     short start_row
    mov    si,SCREEN_HEIGHT
    sub    si,bx
start_row:
    ; DX = 0 if the first pixel of the first row gets the colour, else 1.
    mov    dx,bx
    add    dx,di
smart                                   ; EXACT
    and    dx,1

    ; ES:DI = that first pixel.
    push   si
    shl    bx,1
    lds    si,ds:[_page_row_offsets]
    mov    ax,[bx+si]
    add    di,ax
    pop    si

    ; BX = 0 or 1, the place of the coloured pixel in each pair; DH = 1 if
    ; the width is odd; CX = the pairs in a row.
    mov    ax,[bp+arg_color]
    mov    bx,dx
    mov    dh,cl
    and    dh,1
    shr    cx,1
    mov    [bp+arg_width],cx
next_row:
    cmp    cx,0
    jne    short put_pair
    mov    cx,1                         ; no effect: CX is set again below
    jmp    short tail_pixel
put_pair:
    mov    es:[bx+di],al
    add    di,2
    loop   put_pair
tail_pixel:
    ; The odd pixel at the end of a row.
    cmp    dh,1
    jne    short advance
    cmp    bl,0
    jne    short skip_pixel
    stosb
    jmp    short advance
skip_pixel:
    inc    di
advance:
    ; The next row begins with the other pixel of the pair.
    xor    bx,1
    add    di,[bp+row_step]
    mov    cx,[bp+arg_width]
    dec    si
    jne    short next_row
done:
    pop    si
    pop    di
    pop    es
    pop    ds
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_stipple endp
STIPPLE_TEXT ends
end
