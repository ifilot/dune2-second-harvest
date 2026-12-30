; Drawing of a text in the current font, glyph by glyph, with its line
; breaks. The glyphs themselves are drawn by the graphics driver.
;
; Directory row 97, [29EE:000A] to 29EE:00F5, one original source file; the
; names are assigned, not historical.
;
; Main data: font_current; width_base and font_line_spacing, added to each
; glyph width and line height; text_draw_colors.
; How it works: the two colours are handed to the driver as its colours 0
; and 1 (glyph_colors_range_set), then glyph_draw is called per character.
; Build: TASM.
.186
nosmart
extrn _font_current:dword               ; DS:90CD
extrn _width_base:word                  ; DS:6356
extrn _font_line_spacing:word           ; DS:6358
extrn _glyph_colors_range_set:dword     ; DS:5DBA
extrn _glyph_draw:dword                 ; DS:5D36

SCREEN_WIDTH equ 320
SCREEN_HEIGHT equ 200
ASCII_CR equ 13
; The font.
FONT_INFO equ 4                         ; word: offset of the info block
FONT_WIDTHS equ 8                       ; word: offset of the width table
INFO_HEIGHT equ 4                       ; byte of the info block: height

; Arguments of text_draw_backend in the stack frame.
arg_text equ 6
arg_x equ 10
arg_y equ 12
arg_foreground equ 14
arg_background equ 16

ROW097_TEXT segment byte public 'CODE'
assume cs:ROW097_TEXT
public _text_draw_colors, _text_draw_backend

; [29EE:000A] The background and the foreground colour of the text being
; drawn, in the code segment.
_text_draw_colors db 0,0

; [29EE:000C] void far text_draw_backend(const char far *text, int x, int y,
;                                        int foreground, int background)
; Draws a text that ends with a 0 byte at (x, y) of the screen. A negative
; x or y counts as 0; nothing is drawn if x or y is off the screen, or if
; there is no current font. A carriage return starts a new line at the
; first x, and so does a glyph that would pass the right edge. Drawing
; stops below the last row. All registers it uses are kept.
font_segment equ <word ptr [bp-2]>
glyph_advance equ <word ptr [bp-4]>
line_height equ <word ptr [bp-6]>
widths_offset equ <word ptr [bp-8]>
start_x equ <word ptr [bp-10]>
_text_draw_backend proc far
    push   bp
    mov    bp,sp
    sub    sp,10
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    push   si

    ; ES:DI = the font; take its width table and the glyph height.
    les    di,dword ptr _font_current
    mov    ax,es
    or     ax,di
    je     short exit_jump
    mov    font_segment,es
    mov    ax,es:[di+FONT_WIDTHS]
    mov    widths_offset,ax
    mov    bx,es:[di+FONT_INFO]
    xor    ah,ah
    mov    al,es:[bx+di+INFO_HEIGHT]
    mov    line_height,ax

    ; ES:SI = the text, BX = x, CX = y, clamped and checked.
    les    si,dword ptr [bp+arg_text]
    mov    bx,[bp+arg_x]
    cmp    bx,0
    jge    short x_positive
    xor    bx,bx
x_positive:
    cmp    bx,SCREEN_WIDTH
    jb     short x_inside
exit_jump:
    jmp    near ptr finished
x_inside:
    mov    start_x,bx
    mov    cx,[bp+arg_y]
    cmp    cx,0
    jge    short y_positive
    xor    cx,cx
y_positive:
    cmp    cx,SCREEN_HEIGHT
    jge    short exit_jump

    ; Store the colours and give them to the driver as the colours 0 to 1:
    ; glyph_colors_range_set(text_draw_colors, 0, 1).
    mov    ax,[bp+arg_foreground]
    mov    byte ptr cs:_text_draw_colors+1,al
    mov    ax,[bp+arg_background]
    mov    byte ptr cs:_text_draw_colors,al
    mov    ax,1                         ; last colour index
    push   ax
    xor    ax,ax                        ; first colour index
    push   ax
    push   cs
    mov    ax,offset _text_draw_colors
    push   ax
    call   dword ptr _glyph_colors_range_set
    add    sp,8

    ; One character. A carriage return: back to the first x, one line down.
next_character:
    cmp    byte ptr es:[si],0
    je     short finished
    cmp    byte ptr es:[si],ASCII_CR
    jne    short character
    mov    bx,start_x
    add    cx,line_height
    add    cx,_font_line_spacing
    inc    si
    jmp    short next_character
character:

    ; glyph_advance = width of this glyph + width_base; DX = x after it.
    push   es
    xor    ah,ah
    mov    al,es:[si]
    mov    es,font_segment
    push   bx
    mov    bx,widths_offset
    add    bx,ax
    xor    ah,ah
    mov    al,es:[bx+di]
    pop    bx
    add    ax,_width_base
    mov    glyph_advance,ax
    mov    dx,bx
    add    dx,ax
    pop    es

    ; Past the right edge: wrap. Below the screen: stop.
    cmp    dx,SCREEN_WIDTH
    jbe    short fits
    mov    bx,start_x
    add    cx,line_height
    add    cx,_font_line_spacing
fits:
    cmp    cx,SCREEN_HEIGHT
    jae    short finished

    ; glyph_draw(character, x, y). x and y are the pushed BX and CX, so
    ; only the character is removed after the call, then both come back.
    push   cx
    push   bx
    mov    al,es:[si]
    xor    ah,ah
    push   ax
    call   dword ptr _glyph_draw
    add    sp,2
    pop    bx
    pop    cx
    add    bx,glyph_advance
    inc    si
    jmp    short next_character

finished:
    pop    si
    pop    di
    pop    es
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_text_draw_backend endp
ROW097_TEXT ends
end
