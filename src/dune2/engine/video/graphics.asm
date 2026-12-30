; The graphics library: most of what the program draws with that is not a
; sprite. It copies rectangles and pages, fills, inverts, draws lines,
; pixels, glyphs and map tiles, saves and puts back rectangles, builds
; colour remap tables and shakes the screen.
;
; Resident segment 200A (directory row 40), 000E..13BD, and the table of
; its entry points, DS:5D0E..5DD9. One hand-written assembly source file;
; the names are assigned, not historical. That the table belongs to this
; file is inferred: it names places only this file can name.
;
; Main data
;   graphics_entries     51 far pointers. The program calls the library
;                        only through them, apart from the module entry
;                        at 200A:000E. A C file sees each as a variable
;                        that holds a pointer to a routine (e_video.h).
;   screen pages         320 by 200 pixels, one byte each, rows one after
;                        the other. A page number selects two words of
;                        page_segments (engdata.c), an even and an odd
;                        one: page 2 is words 2 and 3. Most routines here
;                        take the even word; page_copy reads through the
;                        odd one, and tiles come from the odd one.
;   page_selected        the page that routines without a page argument
;                        draw on
;   the code segment     holds the variables of the library, in front of
;                        the code and between its routines; all of them
;                        are reached through CS.
;
; How the routines relate
;   Everything that draws gets its target from _graphics_video_segment
;   (page_selected) or _graphics_resource_slot_even (a page argument) and
;   the start of a row from _graphics_row_offsets.
;   Three pairs of entries share one body each and enter it by a jump:
;   rectangle_copy with its form that skips colour 0, and the two
;   rectangle copies between a page and memory with their forms that use
;   the selected page.
;   Text needs _glyph_font_set after each change of font and
;   _glyph_colors_range_set for the colours; tiles need _tile_size_set
;   and _tile_source_set.
;
; Conventions: arguments as C passes them, the first at [bp+6]; the caller
; removes them. A routine keeps every register except the result in AX or
; DX:AX, unless its comment says otherwise. Most clear the direction flag
; and leave it clear. The others leave it as it is; page_copy, glyph_draw
; and line_draw need it clear on entry.
;
; Units: a "column" is 8 pixels wide (40 to a row), a row is one pixel
; high.
;
; Build: tasm, 8086 instructions, without the option NOSMART.
; EXACT: with NOSMART the assembler gives "and bx,0fh" and the like a
; 16 bit constant where the original has a byte.
.8086
extrn _font_current:byte
extrn _page_segments:byte
extrn _page_selected:byte
extrn _memory_allocate:far
extrn _memory_release:far
extrn _mouse_record_get:far
extrn _mouse_record_set:far

; The screen.
SCREEN_WIDTH      equ 320               ; pixels, and bytes, in a row
SCREEN_HEIGHT     equ 200               ; rows
SCREEN_COLUMNS    equ 40                ; columns of 8 pixels (gui.h)
PAGE_WORDS        equ 07d00h            ; words in a page of 64000 bytes

; Page numbers.
PAGE_MASK         equ 01fh              ; 32 words in page_segments
PAGE_EVEN_MASK    equ 001eh             ; the same, even word of a pair

; Members of the header of a font. The offsets count from the header.
FONT_INFO         equ 04h               ; word: offset of the info block
FONT_GLYPHS       equ 06h               ; word: offset of the glyph offsets
FONT_WIDTHS       equ 08h               ; word: offset of the width table
FONT_PICTURES     equ 0ah               ; word: offset of the pictures of
                                        ; the glyphs; not used here
FONT_ROWS         equ 0ch               ; word: offset of the row table
INFO_HEIGHT       equ 04h               ; byte in the info block: height

; Colours of a tile palette that change with the house.
HOUSE_COLOR_FIRST equ 090h
HOUSE_COLOR_LAST  equ 0a0h

; Where the end of a line lies outside the clip rectangle.
OUT_ABOVE         equ 1
OUT_BELOW         equ 2
OUT_LEFT          equ 4
OUT_RIGHT         equ 8

; The CRT controller of the VGA.
BIOS_DATA         equ 040h              ; segment of the BIOS variables
BIOS_CRTC_PORT    equ 063h              ; word: port of its index register
CRTC_START_HIGH   equ 0ch               ; register: start address, high
STATUS_RETRACE    equ 8                 ; input status 1: vertical retrace

; [DS:5D0E] The entry table, 51 far pointers. The order is that of the
; routines in the code, except for 5D1A, 5D32, 5D9A and the last two. The
; labels are the names other files use; an entry without a label has no
; user in the program.
; Entries that lead to a graphics_slot_... reach a single RETF.
; 5D32 and 5D9A lead to zero bytes, not to code. The last entry is data,
; the table of row offsets.
; GUESS: the single RETFs stand for services that other display drivers
; have and this one has not.
_DATA segment word public 'DATA'
public _rectangle_copy
public _rectangle_to_page
public _page_copy
public _remap_generate
public _rectangle_copy_columns
public _page_clear_selected
public _glyph_draw
public _glyph_font_set
public _line_draw
public _tile_draw
public _rectangle_xor
public _rectangle_fill
public _pixel_read
public _tile_source_set
public _pixel_write
public _page_window_save
public _page_window_restore
public _rectangle_from_page
public _line_clip_bounds_set
public _glyph_colors_range_set
public _tile_size_set
public _screen_shake
public _rectangle_size
public _page_row_offsets
graphics_entries label dword
_rectangle_copy label dword
    dd     _graphics_rectangle_copy     ; [DS:5D0E]
    dd     _graphics_to_selected        ; [DS:5D12]
_rectangle_to_page label dword
    dd     _graphics_rectangle_to_page  ; [DS:5D16]
_page_copy label dword
    dd     _graphics_page_copy          ; [DS:5D1A]
    dd     graphics_slot_05a0           ; [DS:5D1E]
_remap_generate label dword
    dd     _graphics_remap_generate     ; [DS:5D22]
_rectangle_copy_columns label dword
    dd     _graphics_page_rect_copy     ; [DS:5D26]
_page_clear_selected label dword
    dd     _graphics_clear_selected     ; [DS:5D2A]
    dd     graphics_slot_07bc           ; [DS:5D2E]
    dd     graphics_entry_13bd          ; [DS:5D32]
_glyph_draw label dword
    dd     _graphics_glyph_draw         ; [DS:5D36]
_glyph_font_set label dword
    dd     _graphics_font_cache         ; [DS:5D3A]
_line_draw label dword
    dd     _graphics_line_draw          ; [DS:5D3E]
    dd     graphics_slot_0b69           ; [DS:5D42]
_tile_draw label dword
    dd     _graphics_tile_draw          ; [DS:5D46]
_rectangle_xor label dword
    dd     _graphics_rect_xor           ; [DS:5D4A]
    dd     _graphics_flag_exchange      ; [DS:5D4E]
_rectangle_fill label dword
    dd     _graphics_fill_rectangle     ; [DS:5D52]
_pixel_read label dword
    dd     _graphics_pixel_read         ; [DS:5D56]
    dd     graphics_slot_0ee4           ; [DS:5D5A]
_tile_source_set label dword
    dd     _graphics_tile_source_set    ; [DS:5D5E]
    dd     _graphics_from_selected      ; [DS:5D62]
    dd     graphics_slot_0f40           ; [DS:5D66]
    dd     graphics_slot_0f41           ; [DS:5D6A]
    dd     _graphics_empty              ; [DS:5D6E]
    dd     _graphics_page_exchange      ; [DS:5D72]
    dd     graphics_slot_0f7b           ; [DS:5D76]
    dd     graphics_slot_0f7c           ; [DS:5D7A]
    dd     graphics_slot_0f7d           ; [DS:5D7E]
    dd     graphics_slot_0f7e           ; [DS:5D82]
    dd     graphics_slot_0f7f           ; [DS:5D86]
_pixel_write label dword
    dd     _graphics_pixel_write        ; [DS:5D8A]
_page_window_save label dword
    dd     _graphics_page_save          ; [DS:5D8E]
    dd     graphics_slot_0fdf           ; [DS:5D92]
    dd     graphics_slot_0fe0           ; [DS:5D96]
    dd     graphics_entry_0067          ; [DS:5D9A]
_page_window_restore label dword
    dd     _graphics_page_restore       ; [DS:5D9E]
    dd     graphics_slot_1024           ; [DS:5DA2]
    dd     graphics_slot_1025           ; [DS:5DA6]
_rectangle_from_page label dword
    dd     _graphics_rectangle_from_page  ; [DS:5DAA]
_line_clip_bounds_set label dword
    dd     _line_clip_set               ; [DS:5DAE]
    dd     graphics_slot_110a           ; [DS:5DB2]
    dd     graphics_slot_110b           ; [DS:5DB6]
_glyph_colors_range_set label dword
    dd     _graphics_glyph_color_set    ; [DS:5DBA]
    dd     graphics_slot_1158           ; [DS:5DBE]
    dd     _graphics_zero_result        ; [DS:5DC2]
_tile_size_set label dword
    dd     _graphics_tile_size_set      ; [DS:5DC6]
_screen_shake label dword
    dd     _graphics_crtc_pulse         ; [DS:5DCA]
_rectangle_size label dword
    dd     _graphics_rectangle_size     ; [DS:5DCE]
    dd     _graphics_rect_copy_transparent  ; [DS:5DD2]
_page_row_offsets label dword
    dd     _graphics_row_offsets        ; [DS:5DD6]
_DATA ends
DGROUP group _DATA

ROW040_TEXT segment word public 'CODE'
assume cs:ROW040_TEXT

; [200A:000E] The module entry, called by graphics_driver_start:
;   unsigned long far graphics_startup_entry(void (far *callback)(void));
; The argument is not read. See _graphics_module_span for the result.
public _graphics_startup_entry
_graphics_startup_entry:
    jmp    near ptr _graphics_module_span

; [200A:0011] What the library needs from the program: seven far pointers
; and a count. graphics_driver_state (gfxptrs.asm) lists the same seven.
; The routines that draw use only the first three.
graphics_callback_slots label dword
current_font_slot_pointer dd _font_current  ; [200A:0011]
page_table_pointer label dword          ; [200A:0015]
page_table_offset label word
page_table_segment equ word ptr page_table_offset+2
    dd     _page_segments
page_number_pointer label dword         ; [200A:0019]
page_number_offset label word
page_number_segment equ word ptr page_number_offset+2
    dd     _page_selected
    dd     _memory_allocate             ; [200A:001D]
    dd     _memory_release              ; [200A:0021]
    dd     _mouse_record_get            ; [200A:0025]
    dd     _mouse_record_set            ; [200A:0029]
; [200A:002D] The number of slots _graphics_patch_callbacks goes through.
graphics_callback_count dw 0

; [200A:002F] The value _graphics_flag_exchange keeps; nothing else in
; this file reads it.
public _graphics_flag_byte
_graphics_flag_byte db 0
; [200A:0030] Four words that _page_window_save and _page_window_restore
; copy. No drawing routine reads them.
page_current label word
    dw     0,0,0,0
    dw     0                            ; [200A:0038] no user found
; [200A:003A] The colour of _graphics_fill_rectangle.
public _graphics_fill_color
_graphics_fill_color db 0
; [200A:003B] The saved copy of page_current.
page_saved label word
    dw     0,0,0,0
    ; [200A:0043] 47 zero bytes, no user found. The entry at DS:5D9A
    ; points into them.
    rept 36
    db     0
    endm
graphics_entry_0067 label far           ; [200A:0067]
    rept 11
    db     0
    endm

; [200A:0072] The clip rectangle of lines, inclusive, at first the whole
; screen. _line_clip_set changes it.
line_clip_xmin dw 0
line_clip_ymin dw 0
line_clip_xmax dw SCREEN_WIDTH-1
line_clip_ymax dw SCREEN_HEIGHT-1

; [200A:007A] Bytes from the end of a row of the rectangle, or of the
; glyph, to its start in the next row. The two routines share the word.
rect_row_gap label word
glyph_row_skip dw 0

; [200A:007C] Five words of the header of the current font, copied by
; _graphics_font_cache.
font_info_offset dw 0                   ; [200A:007C]
font_glyph_offsets dw 0                 ; [200A:007E]
font_width_offsets dw 0                 ; [200A:0080]
font_picture_offset dw 0                ; [200A:0082] not read
font_row_offsets dw 0                   ; [200A:0084]
; [200A:0086] The glyph being drawn: its character and width in pixels.
glyph_character dw 0
glyph_width dw 0
; [200A:008A] The current font; 0:0 until one is set.
font_buffer label dword
font_buffer_offset dw 0
font_buffer_segment dw 0
; [200A:008E] The rows of the glyph being drawn: empty rows below its
; pixels, empty rows above them, and rows with pixels.
glyph_bottom db 0
glyph_top db 0
glyph_rows db 0

; [200A:0091] The colours of the 16 pixel values of a glyph, as the first
; 246 bytes of a table of 16 by 16. A font holds two pixels to a byte.
; The low four bits, 0..15, are looked up in the first row of the table;
; the high four bits are looked up where they stand, 00h, 10h .. F0h, in
; its first column. _graphics_glyph_color_set writes both. At first each
; pixel value is its own colour.
; The other bytes are not looked up. The last five, from F1h on, serve
; _graphics_rect_xor as variables.
public _graphics_glyph_colors
_graphics_glyph_colors label byte
glyph_translation label byte
REMAP_INDEX = 0
    rept 246
        if REMAP_INDEX eq 0F1h
rect_width label word                   ; [200A:0182]
        endif
        if REMAP_INDEX eq 0F3h
rect_height label word                  ; [200A:0184]
        endif
        if REMAP_INDEX eq 0F5h
rect_color label byte                   ; [200A:0186]
        endif
        if REMAP_INDEX lt 16
            db REMAP_INDEX
        elseif (REMAP_INDEX mod 16) eq 0
            db REMAP_INDEX / 16
        else
            db 0
        endif
REMAP_INDEX = REMAP_INDEX + 1
    endm

; [200A:0187] The offset of each of the 200 rows in a page, then 64000,
; the end of the page. Other files reach it through _page_row_offsets.
public _graphics_row_offsets
_graphics_row_offsets label word
ROW_INDEX = 0
    rept 201
    dw     ROW_INDEX * SCREEN_WIDTH
ROW_INDEX = ROW_INDEX + 1
    endm
    ; [200A:0319] Six words, no user found.
    dw     0,0,0,0,0,0

; The variables of the tile routines, 0325..0358.
; [200A:0325] The palettes of the tiles, 16 colours each, and the table
; with the palette number of each tile. _graphics_tile_source_set.
blit_palette_source dd 0                ; [200A:0325]
blit_palette_numbers dd 0               ; [200A:0329]
; The pixels of the tiles.
blit_source_offset dw 0                 ; [200A:032D] always 0
blit_source_segment dw 0                ; [200A:032F]
blit_metadata_select dw 0ffffh          ; [200A:0331] not read
; [200A:0333] The 16 colours of the tile being drawn.
blit_palette_scratch dw 0,0,0,0,0,0,0,0
; The size of a tile. _graphics_tile_size_set.
blit_row_gap dw 0                       ; [200A:0343] row end to next row
blit_row_count dw 0                     ; [200A:0345] rows
blit_pairs_per_row dw 0                 ; [200A:0347] pixel pairs in a row
blit_dispatch dw 0                      ; [200A:0349] 0, 2: draw; 4: do not
blit_tile_paragraphs dw 0               ; [200A:034B] 16 byte units per tile
; Six words that _graphics_tile_size_set stores and nothing reads.
blit_value0 dw 0                        ; [200A:034D]
blit_value1 dw 0                        ; [200A:034F]
blit_argument0 dw 0                     ; [200A:0351]
blit_argument1 dw 0                     ; [200A:0353]
blit_width dw 0                         ; [200A:0355]
blit_height dw 0                        ; [200A:0357]

; Arguments of the two rectangle copies between pages.
arg_copy_source_x    equ 06h
arg_copy_source_y    equ 08h
arg_copy_target_x    equ 0ah
arg_copy_target_y    equ 0ch
arg_copy_width       equ 0eh
arg_copy_height      equ 10h
arg_copy_source_page equ 12h
arg_copy_target_page equ 14h
; Locals of the copy in pixels.
copy_width           equ -02h           ; bytes to copy in a row
copy_gap             equ -04h           ; bytes from row end to next row
copy_skip_zero       equ -05h           ; byte: 1 leaves out colour 0

; [200A:0359] Copy a rectangle from one page to another.
;   void far rectangle_copy(int source_x, int source_y, int target_x,
;       int target_y, int width, int height, int source_page,
;       int target_page);
; Everything is in pixels; what lies outside either page is cut off. Rows
; are copied from the top and pixels from the left, so a rectangle that
; overlaps its target further down or to the right repeats itself.
;
; DEFECT: a negative source x makes the width smaller, as it should, but
; moves the target x to the left by the same amount and not to the right;
; the other three edges at the top and left are treated the same way. The
; part that is left is therefore drawn at the wrong place, or not at all
; when the other coordinate becomes negative.
; DEFECT: a height of 0, given or left by the cutting, is not refused:
; the row loop then runs 65536 times.
_graphics_rectangle_copy proc far
    push   bp
    mov    bp,sp
    sub    sp,06h
    mov    byte ptr [bp+copy_skip_zero],00h
    jmp    short rectangle_copy_body

    ; Not reached.
    pop    bp
    retf

; [200A:0367] The same copy without the pixels of colour 0. Its entry in
; the table has no label and no user.
_graphics_rect_copy_transparent label far
    push   bp
    mov    bp,sp
    sub    sp,06h
    mov    byte ptr [bp+copy_skip_zero],01h
rectangle_copy_body:
    push   ax
    push   bx
    push   cx
    push   dx
    push   di
    push   ds
    push   es
    push   si

    ; AX, BX = source x, y; DI, SI = target x, y; CX, DX = width, height.
    ; First cut what lies left of or above a page.
    cld
    mov    ax,word ptr [bp+arg_copy_source_x]
    mov    bx,word ptr [bp+arg_copy_source_y]
    mov    di,word ptr [bp+arg_copy_target_x]
    mov    si,word ptr [bp+arg_copy_target_y]
    mov    cx,word ptr [bp+arg_copy_width]
    mov    dx,word ptr [bp+arg_copy_height]
    cmp    ax,SCREEN_WIDTH
    jge    short rectangle_copy_reject
    or     ax,ax
    jns    short rectangle_copy_src_x_ok
    add    di,ax
    add    cx,ax
    xor    ax,ax
rectangle_copy_src_x_ok:
    cmp    bx,SCREEN_HEIGHT
    jge    short rectangle_copy_reject
    or     bx,bx
    jns    short rectangle_copy_src_y_ok
    add    si,bx
    add    dx,bx
    xor    bx,bx
rectangle_copy_src_y_ok:
    cmp    di,SCREEN_WIDTH
    jge    short rectangle_copy_reject
    or     di,di
    jns    short rectangle_copy_dst_x_ok
    add    ax,di
    add    cx,di
    xor    di,di
rectangle_copy_dst_x_ok:
    cmp    si,SCREEN_HEIGHT
    jge    short rectangle_copy_reject
    or     si,si
    jns    short rectangle_copy_dst_y_ok
    add    bx,si
    add    dx,si
    xor    si,si
rectangle_copy_dst_y_ok:
    jmp    short rectangle_copy_clip_size
rectangle_copy_reject:
    jmp    near ptr rectangle_copy_exit
rectangle_copy_clip_size:
    ; Then what lies right of or below a page, source first.
    push   bx
    mov    bx,SCREEN_WIDTH
    sub    bx,ax
    sub    bx,cx
    jns    short rectangle_copy_src_width_ok
    add    cx,bx
rectangle_copy_src_width_ok:
    pop    bx
    push   ax
    mov    ax,SCREEN_HEIGHT
    sub    ax,bx
    sub    ax,dx
    jns    short rectangle_copy_src_height_ok
    add    dx,ax
rectangle_copy_src_height_ok:
    pop    ax
    push   ax
    mov    ax,SCREEN_WIDTH
    sub    ax,di
    sub    ax,cx
    jns    short rectangle_copy_dst_width_ok
    add    cx,ax
rectangle_copy_dst_width_ok:
    pop    ax
    push   ax
    mov    ax,SCREEN_HEIGHT
    sub    ax,si
    sub    ax,dx
    jns    short rectangle_copy_dst_height_ok
    add    dx,ax
rectangle_copy_dst_height_ok:
    pop    ax

    ; Give up unless the result lies inside both pages.
    or     ax,ax
    js     short rectangle_copy_reject
    cmp    ax,SCREEN_WIDTH
    jge    short rectangle_copy_reject
    or     di,di
    js     short rectangle_copy_reject
    cmp    di,SCREEN_WIDTH
    jge    short rectangle_copy_reject
    or     bx,bx
    js     short rectangle_copy_reject
    cmp    bx,SCREEN_HEIGHT
    jge    short rectangle_copy_reject
    or     si,si
    js     short rectangle_copy_reject
    cmp    si,SCREEN_HEIGHT
    jge    short rectangle_copy_reject
    or     cx,cx
    js     short rectangle_copy_reject
    cmp    cx,SCREEN_WIDTH
    jg     short rectangle_copy_reject
    or     dx,dx
    js     short rectangle_copy_reject
    cmp    dx,SCREEN_HEIGHT
    jg     short rectangle_copy_reject

    ; SI and DI = offsets of the first pixel in the two pages.
    shl    bx,1
    mov    bx,word ptr cs:[bx+_graphics_row_offsets]
    add    ax,bx
    mov    bx,si
    shl    bx,1
    mov    bx,word ptr cs:[bx+_graphics_row_offsets]
    add    bx,di
    mov    si,ax
    mov    di,bx
    mov    word ptr [bp+copy_width],cx
    neg    cx
    add    cx,SCREEN_WIDTH
    mov    word ptr [bp+copy_gap],cx

    ; DS and ES = segments of the two pages.
    mov    ax,word ptr [bp+arg_copy_source_page]
    call   near ptr _graphics_resource_slot_even
    mov    ds,ax
    mov    ax,word ptr [bp+arg_copy_target_page]
    call   near ptr _graphics_resource_slot_even
    mov    es,ax
    mov    bx,word ptr [bp+copy_gap]
    mov    ax,word ptr [bp+copy_width]
    cmp    byte ptr [bp+copy_skip_zero],01h
    je     short rectangle_copy_keyed_row

; AX = width, BX = gap, DX = rows left.
rectangle_copy_row:
    mov    cx,ax
    rep    movsb
    add    di,bx
    add    si,bx
    dec    dx
    jne    short rectangle_copy_row
    jmp    short rectangle_copy_exit

; The same without the pixels of colour 0.
rectangle_copy_keyed_row:
    mov    cx,word ptr [bp+copy_width]
rectangle_copy_keyed_pixel:
    lodsb
    or     al,al
    jne    short rectangle_copy_keyed_store
    inc    di
    loop   rectangle_copy_keyed_pixel
    jmp    short rectangle_copy_keyed_row_end
rectangle_copy_keyed_store:
    stosb
    loop   rectangle_copy_keyed_pixel
rectangle_copy_keyed_row_end:
    add    di,bx
    add    si,bx
    dec    dx
    jne    short rectangle_copy_keyed_row
rectangle_copy_exit:
    pop    si
    pop    es
    pop    ds
    pop    di
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_graphics_rectangle_copy endp

arg_from_page        equ 06h
arg_to_page          equ 08h

; [200A:04AF] Copy a whole page.
;   void far page_copy(int from, int to, void far *unused);
; The source is the odd word of its pair in page_segments, the target the
; even one. Nothing is done when one of the segments is 0 or both are the
; same. The third argument, which the callers pass, is not read.
; The direction flag is taken as it is and must be clear.
_graphics_page_copy proc far
    push   bp
    mov    bp,sp
    push   ax
    push   cx
    push   ds
    push   si
    push   es
    push   di
    mov    ax,word ptr [bp+arg_from_page]
    call   near ptr _graphics_resource_slot_odd
    mov    cx,ax
    mov    ax,word ptr [bp+arg_to_page]
    call   near ptr _graphics_resource_slot_even
    or     cx,cx
    je     short page_copy_exit
    or     ax,ax
    je     short page_copy_exit
    cmp    cx,ax
    je     short page_copy_exit
    mov    ds,cx
    mov    es,ax
    xor    si,si
    xor    di,di
    mov    cx,PAGE_WORDS
    rep    movsw
page_copy_exit:
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    cx
    pop    ax
    pop    bp
    retf
_graphics_page_copy endp

; Arguments of the copies between a page and memory.
arg_block_x          equ 06h            ; column
arg_block_y          equ 08h
arg_block_columns    equ 0ah            ; width in columns
arg_block_rows       equ 0ch
arg_block_memory     equ 0eh            ; far pointer: offset
arg_block_segment    equ 10h            ; and segment
; Local of the four routines.
block_page           equ -02h

; [200A:04E7] As _graphics_rectangle_to_page, on the selected page. Its
; entry in the table has no label and no user.
_graphics_to_selected proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   ax
    push   ds
    push   si
    lds    si,dword ptr cs:[page_number_offset]
    lodsw
    and    ax,PAGE_MASK
    pop    si
    pop    ds
    mov    word ptr [bp+block_page],ax
    jmp    short rectangle_to_page_body

    ; Not reached.
    pop    bp
    retf
_graphics_to_selected endp

; [200A:0502] Copy a rectangle from memory to page 0.
;   void far rectangle_to_page(int x, int y, int columns, unsigned rows,
;       void far *source);
; The memory holds the rows without gaps, columns * 8 bytes each. x and
; columns count 8 pixels.
;
; ORIGINAL: x and y are moved to the nearest place on the page, and the
; size is only limited to that of the page: a rectangle that passes the
; right edge goes on in the next row, one that passes the bottom goes on
; behind the page. A negative size counts as the largest one, because the
; comparison is unsigned.
_graphics_rectangle_to_page proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   ax
    mov    ax,0
    mov    word ptr [bp+block_page],ax
rectangle_to_page_body:
    push   bx
    push   cx
    push   dx
    push   ds
    push   es
    push   di
    push   si

    ; DI = 8 * x, DX = y, both limited to the page.
    cld
    mov    di,word ptr [bp+arg_block_x]
    cmp    di,0
    jge    to_x_nonnegative
    xor    di,di
to_x_nonnegative:
    cmp    di,SCREEN_COLUMNS
    jl     to_x_bounded
    mov    di,SCREEN_COLUMNS-1
to_x_bounded:
    shl    di,1
    shl    di,1
    shl    di,1
    mov    dx,word ptr [bp+arg_block_y]
    cmp    dx,0
    jge    to_y_nonnegative
    xor    dx,dx
to_y_nonnegative:
    cmp    dx,SCREEN_HEIGHT
    jl     to_y_bounded
    mov    dx,SCREEN_HEIGHT-1
to_y_bounded:
    ; BX = columns, CX = rows, limited; nothing to do for a size of 0.
    mov    bx,word ptr [bp+arg_block_columns]
    mov    cx,word ptr [bp+arg_block_rows]
    cmp    bx,SCREEN_COLUMNS
    jbe    to_width_bounded
    mov    bx,SCREEN_COLUMNS
to_width_bounded:
    or     bx,bx
    je     to_done
    js     to_done
    cmp    cx,SCREEN_HEIGHT
    jbe    to_height_bounded
    mov    cx,SCREEN_HEIGHT
to_height_bounded:
    or     cx,cx
    je     to_done

    ; DI = offset of the first pixel.
    push   bx
    mov    bx,dx
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    di,ax
    pop    bx

    ; DX = rows, BX = words in a row.
    mov    dx,cx
    shl    bx,1
    shl    bx,1
    mov    ax,word ptr [bp+block_page]
    call   _graphics_resource_slot_even
    mov    es,ax
    mov    si,word ptr [bp+arg_block_memory]
    mov    ds,word ptr [bp+arg_block_segment]

    ; AX = bytes from the end of a row to the next.
    mov    ax,SCREEN_WIDTH/2
    sub    ax,bx
    shl    ax,1
to_row:
    mov    cx,bx
    rep    movsw
    add    di,ax
    dec    dx
    jne    to_row
to_done:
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
_graphics_rectangle_to_page endp

; [200A:05A0] An empty entry.
graphics_slot_05a0 label far
    retf

arg_remap_palette     equ 06h
arg_remap_palette_seg equ 08h
arg_remap_output      equ 0ah
arg_remap_output_seg  equ 0ch
arg_remap_color       equ 0eh
arg_remap_factor      equ 10h

; [200A:05A1] Work out a colour table that shifts every colour of a
; palette towards one of them.
;   unsigned char far *far remap_generate(unsigned char far *palette,
;       unsigned char far *output, int color, int factor);
;
;   palette  256 colours of three bytes: red, green, blue
;   output   takes the 256 bytes of the table; may be null
;   color    number of the colour to shift to
;   factor   how far, in 256ths, 0..255; its lowest bit is lost
;   returns  DX:AX = the library's own copy of the table; no caller in
;            the program uses it
;
; For each colour from 1 on: its components are moved towards those of
; the reference colour, and the entry becomes the colour of the palette
; that comes closest, by the sum of the squared differences; of equal ones
; the last. Colour 0 is never chosen and maps to itself. The colour itself
; is not chosen either, unless it is the reference colour.
; The differences are signed bytes, enough for components of 6 bits.
; With a null palette the old table stays and output is not written.
_graphics_remap_generate proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   es
    push   si
    push   di
    push   ds
    cld
    mov    si,word ptr [bp+arg_remap_palette]
    mov    ds,word ptr [bp+arg_remap_palette_seg]
    mov    ax,ds
    or     ax,si
    jne    short remap_nonnull
    jmp    remap_return
remap_nonnull:
    ; Keep the factor and the reference colour.
    mov    ax,word ptr [bp+arg_remap_factor]
    mov    byte ptr cs:[remap_factor],al
    push   si
    mov    bx,word ptr [bp+arg_remap_color]
    mov    byte ptr cs:[remap_reference_index],bl
    add    si,bx
    add    si,bx
    add    si,bx
    lodsb
    mov    byte ptr cs:[remap_reference_r],al
    lodsb
    mov    byte ptr cs:[remap_reference_g],al
    lodsb
    mov    byte ptr cs:[remap_reference_b],al

    ; SI = the palette from colour 1 on; BL = the colour to look up.
    pop    si
    add    si,3
    push   ds
    pop    es
    mov    di,si
    xor    bx,bx
    mov    byte ptr cs:[bx+_graphics_remap_table],0
    inc    bx
remap_next_color:
    ; Move each component c towards the reference r:
    ; c - (c - r) * factor / 256. DL = factor / 2.
    mov    dl,byte ptr cs:[remap_factor]
    shr    dl,1
    lodsb
    mov    dh,al
    sub    al,byte ptr cs:[remap_reference_r]
    imul   dl
    shl    ax,1
    sub    dh,ah
    mov    byte ptr cs:[remap_adjusted_r],dh
    lodsb
    mov    dh,al
    sub    al,byte ptr cs:[remap_reference_g]
    imul   dl
    shl    ax,1
    sub    dh,ah
    mov    byte ptr cs:[remap_adjusted_g],dh
    lodsb
    mov    dh,al
    sub    al,byte ptr cs:[remap_reference_b]
    imul   dl
    shl    ax,1
    sub    dh,ah
    mov    byte ptr cs:[remap_adjusted_b],dh

    ; Look for the closest colour, from 1 on, starting with the reference
    ; colour at the largest distance.
    mov    di,word ptr [bp+arg_remap_palette]
    mov    es,word ptr [bp+arg_remap_palette_seg]
    add    di,3
    mov    bh,byte ptr cs:[remap_reference_index]
    mov    byte ptr cs:[remap_best_index],bh
    mov    word ptr cs:[remap_best_distance],0ffffh
    mov    cx,0ffh
    xor    bh,bh
remap_next_candidate:
    ; BH = the candidate, DX = the sum of the squares.
    inc    bh
    xor    dx,dx
    mov    al,byte ptr es:[di]
    inc    di
    sub    al,byte ptr cs:[remap_adjusted_r]
    mov    ah,al
    imul   ah
    add    dx,ax
    mov    al,byte ptr es:[di]
    inc    di
    sub    al,byte ptr cs:[remap_adjusted_g]
    mov    ah,al
    imul   ah
    add    dx,ax
    mov    al,byte ptr es:[di]
    inc    di
    sub    al,byte ptr cs:[remap_adjusted_b]
    mov    ah,al
    imul   ah
    add    dx,ax

    ; Take it if it is as close as the best one and not the colour that is
    ; looked up; the reference colour may always be taken.
    cmp    dx,word ptr cs:[remap_best_distance]
    ja     short remap_skip_candidate
    cmp    bh,byte ptr cs:[remap_reference_index]
    je     short remap_accept_candidate
    cmp    bl,bh
    je     short remap_skip_candidate
remap_accept_candidate:
    mov    word ptr cs:[remap_best_distance],dx
    mov    byte ptr cs:[remap_best_index],bh
remap_skip_candidate:
    loop   remap_next_candidate

    ; Store the result in the library's table.
    mov    al,byte ptr cs:[remap_best_index]
    xor    bh,bh
    mov    byte ptr cs:[bx+_graphics_remap_table],al
    inc    bl
    je     short remap_copy
    jmp    remap_next_color
remap_copy:
    ; Copy the table to the caller.
    mov    di,word ptr [bp+arg_remap_output]
    mov    ax,word ptr [bp+arg_remap_output_seg]
    mov    es,ax
    or     ax,di
    je     short remap_return
    push   cs
    pop    ds
    mov    si,offset _graphics_remap_table
    mov    cx,80h
    rep    movsw
    jmp    short remap_return

; [200A:06C8] The variables of the routine, 11 bytes.
_graphics_remap_scratch label byte
remap_factor db 0                       ; the argument
remap_adjusted_r db 0                   ; the colour after the shift
remap_adjusted_g db 0
remap_adjusted_b db 0
remap_reference_r db 0                  ; the colour to shift to
remap_reference_g db 0
remap_reference_b db 0
remap_reference_index db 0              ; and its number
remap_best_index db 0                   ; closest colour so far
remap_best_distance dw 0                ; its distance, squared
remap_return:
    pop    ds
    pop    di
    pop    si
    pop    es
    pop    cx
    pop    bx
    mov    ax,offset _graphics_remap_table
    mov    dx,seg ROW040_TEXT
    pop    bp
    retf
_graphics_remap_generate endp

; [200A:06E1] Copy a rectangle of whole columns from one page to another.
;   void far rectangle_copy_columns(int source_x, int source_y,
;       int target_x, int target_y, int columns, int rows,
;       int source_page, int target_page);
; The arguments stand where those of rectangle_copy do; x and width count
; 8 pixels. page_copy_rect (clipcopy.c) cuts the rectangle first.
; Nothing is copied when x or y lies beyond the page or the width is not
; 1..40. A negative x or y becomes 0 without a change of the size, and a
; rectangle that passes the right edge goes on in the next row.
;
; ORIGINAL: a rectangle that passes the last row is cut to 199 - y rows,
; so row 199 is not copied; one that ends exactly there is copied whole.
; The y in this test is that of the target as given, also when it is
; negative and the copy starts at row 0 (original-defects-notes.txt,
; 200A:06E1). With a target wholly above the page the unsigned test
; takes the negative sum for a large one, and 199 - y rows are copied.
; DEFECT: a height of 0, given or left by that cut when y is 199, is
; not refused: the row loop then runs 65536 times.
_graphics_page_rect_copy proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    cld
    mov    cl,3

    ; SI = offset of the source: 8 * x + 320 * y.
    mov    ax,word ptr [bp+arg_copy_source_x]
    cmp    ax,SCREEN_COLUMNS
    jge    short columns_reject
    or     ax,ax
    jns    short source_x_nonnegative
    xor    ax,ax
source_x_nonnegative:
    shl    ax,cl
    mov    si,ax
    mov    ax,word ptr [bp+arg_copy_source_y]
    cmp    ax,SCREEN_HEIGHT
    jge    short columns_reject
    or     ax,ax
    jns    short source_y_nonnegative
    xor    ax,ax
source_y_nonnegative:
    mov    bx,ax
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    si,ax

    ; DI = offset of the target. CX = target y as given, for the height.
    mov    bx,SCREEN_WIDTH
    mov    ax,word ptr [bp+arg_copy_target_x]
    cmp    ax,SCREEN_COLUMNS
    jge    short columns_exit
    or     ax,ax
    jns    short destination_x_nonnegative
    xor    ax,ax
destination_x_nonnegative:
    shl    ax,cl
    mov    di,ax
    mov    ax,word ptr [bp+arg_copy_target_y]
    mov    cx,ax
    cmp    ax,SCREEN_HEIGHT
    jge    short columns_exit
    or     ax,ax
    jns    short destination_y_nonnegative
    xor    ax,ax
destination_y_nonnegative:
    mov    bx,ax
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    di,ax
    jmp    short columns_copy

columns_reject:
    jmp    short columns_exit

columns_copy:
    ; DS and ES = segments of the two pages.
    mov    ax,word ptr [bp+arg_copy_source_page]
    call   near ptr _graphics_resource_slot_even
    mov    ds,ax
    mov    ax,word ptr [bp+arg_copy_target_page]
    call   near ptr _graphics_resource_slot_even
    mov    es,ax

    ; DX = words in a row.
    mov    dx,word ptr [bp+arg_copy_width]
    cmp    dx,SCREEN_COLUMNS
    ja     short columns_exit
    cmp    dx,1
    jl     short columns_exit
    shl    dx,1
    shl    dx,1

    ; AX = rows, cut at the bottom.
    mov    ax,word ptr [bp+arg_copy_height]
    add    cx,ax
    cmp    cx,SCREEN_HEIGHT
    jbe    short columns_height_ready
    sub    cx,SCREEN_HEIGHT-1
    sub    ax,cx
columns_height_ready:
    or     ax,ax
    js     short columns_exit

    ; BX = bytes from the end of a row to the next.
    mov    bx,SCREEN_WIDTH/2
    sub    bx,dx
    shl    bx,1
columns_row:
    mov    cx,dx
    rep    movsw
    add    si,bx
    add    di,bx
    dec    ax
    jne    short columns_row
columns_exit:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_page_rect_copy endp

; [200A:07A0] Fill the selected page with colour 0.
;   void far page_clear_selected(void);
_graphics_clear_selected proc far
    push   bp
    mov    bp,sp
    push   ax
    push   cx
    push   di
    push   es
    cld
    call   _graphics_video_segment
    mov    es,ax
    xor    di,di
    mov    cx,PAGE_WORDS
    xor    ax,ax
    rep    stosw
    pop    es
    pop    di
    pop    cx
    pop    ax
    pop    bp
    retf
_graphics_clear_selected endp

; [200A:07BC] An empty entry.
graphics_slot_07bc label far
    retf

arg_glyph_character  equ 06h            ; only the low byte is used
arg_glyph_x          equ 08h
arg_glyph_y          equ 0ah

; [200A:07BD] Draw one character on the selected page. As C would call it
; (only textdraw.asm does):
;   void far glyph_draw(int character, int x, int y);
; x and y are the top left corner in pixels. Nothing is drawn unless the
; whole character lies on the page, or when no font is set or the font
; has no glyph for the character.
; The font gives the pixels only for the rows between the first and the
; last that are not empty. The colours are those of
; _glyph_colors_range_set; a pixel whose colour is 0 is left as it is.
; The direction flag is taken as it is and must be clear. AX is changed.
;
; DEFECT: for a glyph without any rows of pixels the empty rows below
; are not filled, also when pixel value 0 has a colour.
_graphics_glyph_draw proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    les    si,dword ptr cs:font_buffer
    mov    ax,es
    or     ax,si
    je     short glyph_reject

    ; CX = offset of the pixels in the font; 0 means no glyph.
    mov    bl,byte ptr [bp+arg_glyph_character]
    xor    bh,bh
    mov    word ptr cs:glyph_character,bx
    shl    bx,1
    add    bx,word ptr cs:font_glyph_offsets
    mov    cx,word ptr es:[bx+si]
    jcxz   glyph_reject
    mov    dx,word ptr [bp+arg_glyph_x]
    cmp    dx,SCREEN_WIDTH
    jb     short glyph_x_in_screen
glyph_reject:
    jmp    near ptr glyph_exit
glyph_x_in_screen:
    ; The width comes from the width table; test the right edge.
    mov    bx,word ptr cs:glyph_character
    add    bx,word ptr cs:font_width_offsets
    xor    ah,ah
    mov    al,byte ptr es:[bx+si]
    mov    word ptr cs:glyph_width,ax
    add    ax,dx
    cmp    ax,SCREEN_WIDTH
    ja     short glyph_reject
    mov    di,dx
    mov    dx,word ptr [bp+arg_glyph_y]
    cmp    dx,SCREEN_HEIGHT
    jae    short glyph_reject

    ; The height is that of the font; test the bottom edge.
    mov    bx,word ptr cs:font_info_offset
    xor    ah,ah
    mov    al,byte ptr es:[bx+si+INFO_HEIGHT]
    mov    byte ptr cs:glyph_bottom,al
    add    ax,dx
    cmp    ax,SCREEN_HEIGHT
    ja     short glyph_reject

    ; The row table has two bytes for a character: the empty rows above
    ; the pixels and the rows with pixels. The rest is empty below.
    mov    bx,word ptr cs:glyph_character
    shl    bx,1
    add    bx,word ptr cs:font_row_offsets
    mov    ah,byte ptr es:[bx+si]
    mov    byte ptr cs:glyph_top,ah
    mov    al,byte ptr es:[bx+si+01h]
    mov    byte ptr cs:glyph_rows,al
    add    ah,al
    sub    byte ptr cs:glyph_bottom,ah

    ; SI = the pixels, DI = the place on the page.
    add    si,cx
    mov    bx,dx
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    di,ax
    mov    ax,SCREEN_WIDTH
    sub    ax,word ptr cs:glyph_width
    mov    word ptr cs:glyph_row_skip,ax

    ; ES = the page, DS = the font.
    call   _graphics_video_segment
    mov    dx,es
    mov    es,ax
    mov    ds,dx

    ; The empty rows above: skip them, or fill them when pixel value 0
    ; has a colour.
    mov    bx,offset glyph_translation
    xor    ch,ch
    mov    cl,byte ptr cs:glyph_top
    or     cx,cx
    je     short glyph_body
    mov    al,00h
    xlat   cs:byte ptr [bx]
    or     al,al
    jne    short glyph_top_row
    mov    bx,cx
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    di,ax
    mov    bx,offset glyph_translation
    jmp    short glyph_body

glyph_top_row:
    mov    dx,word ptr cs:glyph_width
glyph_top_pixel:
    stosb
    dec    dx
    jne    short glyph_top_pixel
    add    di,word ptr cs:glyph_row_skip
    loop   glyph_top_row

; The rows with pixels. A byte holds two, the left one in its low four
; bits; each row starts with a new byte.
glyph_body:
    mov    cl,byte ptr cs:glyph_rows
    or     cx,cx
    je     short glyph_exit
glyph_body_row:
    mov    dx,word ptr cs:glyph_width
glyph_body_byte:
    lodsb
    mov    ah,al
    and    al,0fh
    xlat   cs:byte ptr [bx]
    or     al,al
    je     short glyph_low_pixel_done
    mov    byte ptr es:[di],al
glyph_low_pixel_done:
    inc    di
    dec    dx
    je     short glyph_body_row_end
    mov    al,ah
    and    al,0f0h
    xlat   cs:byte ptr [bx]
    or     al,al
    je     short glyph_high_pixel_done
    mov    byte ptr es:[di],al
glyph_high_pixel_done:
    inc    di
    dec    dx
    jne    short glyph_body_byte
glyph_body_row_end:
    add    di,word ptr cs:glyph_row_skip
    loop   glyph_body_row

    ; The empty rows below, filled when pixel value 0 has a colour.
    mov    cl,byte ptr cs:glyph_bottom
    or     cx,cx
    jle    short glyph_exit
    mov    al,00h
    xlat   cs:byte ptr [bx]
    or     al,al
    je     short glyph_exit
glyph_bottom_row:
    mov    dx,word ptr cs:glyph_width
glyph_bottom_pixel:
    stosb
    dec    dx
    jne    short glyph_bottom_pixel
    add    di,word ptr cs:glyph_row_skip
    loop   glyph_bottom_row
glyph_exit:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    bp
    retf
_graphics_glyph_draw endp

; [200A:090C] Take over the current font: keep its address and copy the
; five offsets _graphics_glyph_draw works with. font_bind calls it after
; it has set font_current.
;   void far glyph_font_set(void);
; For a null font nothing changes.
_graphics_font_cache proc far
    push   bp
    mov    bp,sp
    push   ax
    push   es
    push   si
    les    si,dword ptr cs:[current_font_slot_pointer]
    les    si,dword ptr es:[si]
    mov    ax,es
    or     ax,si
    je     font_cache_done
    mov    word ptr cs:[font_buffer_segment],es
    mov    word ptr cs:[font_buffer_offset],si
    mov    ax,word ptr es:[si+FONT_INFO]
    mov    word ptr cs:[font_info_offset],ax
    mov    ax,word ptr es:[si+FONT_GLYPHS]
    mov    word ptr cs:[font_glyph_offsets],ax
    mov    ax,word ptr es:[si+FONT_WIDTHS]
    mov    word ptr cs:[font_width_offsets],ax
    mov    ax,word ptr es:[si+FONT_PICTURES]
    mov    word ptr cs:[font_picture_offset],ax
    mov    ax,word ptr es:[si+FONT_ROWS]
    mov    word ptr cs:[font_row_offsets],ax
font_cache_done:
    pop    si
    pop    es
    pop    ax
    pop    bp
    retf
_graphics_font_cache endp

; Arguments of the routines that take two points and a colour.
arg_shape_x1         equ 06h
arg_shape_y1         equ 08h
arg_shape_x2         equ 0ah
arg_shape_y2         equ 0ch
arg_shape_color      equ 0eh

; [200A:0957] Draw a line on the selected page, both ends included, cut
; at the clip rectangle of _line_clip_set.
;   void far line_draw(int x1, int y1, int x2, int y2, int color);
; The direction flag is taken as it is and must be clear: a horizontal
; line is stored with string instructions.
_graphics_line_draw proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   di
    push   dx
    push   es
    call   _graphics_video_segment
    mov    es,ax
    mov    ax,word ptr [bp+arg_shape_x1]
    mov    bx,word ptr [bp+arg_shape_y1]
    mov    cx,word ptr [bp+arg_shape_x2]
    mov    dx,word ptr [bp+arg_shape_y2]
    mov    di,word ptr [bp+arg_shape_color]
    call   line_core
    pop    es
    pop    dx
    pop    di
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_line_draw endp

; [200A:097F] The line itself.
;   AX, BX   x and y of one end
;   CX, DX   x and y of the other end
;   DI       colour (the low byte)
;   ES       segment of the page
; All registers are kept.
line_core proc near
    push   bp
    mov    bp,sp
    push   ax
    push   bp
    push   bx
    push   cx
    push   di
    push   dx
    push   es
    push   si

    ; Nothing to cut when both ends lie inside the clip rectangle.
    mov    word ptr cs:[_line_color],di
    cmp    ax,word ptr cs:[line_clip_xmin]
    jl     clip_start
    cmp    ax,word ptr cs:[line_clip_xmax]
    jg     clip_start
    cmp    bx,word ptr cs:[line_clip_ymin]
    jl     clip_start
    cmp    bx,word ptr cs:[line_clip_ymax]
    jg     clip_start
    cmp    cx,word ptr cs:[line_clip_xmin]
    jl     clip_start
    cmp    cx,word ptr cs:[line_clip_xmax]
    jg     clip_start
    cmp    dx,word ptr cs:[line_clip_ymin]
    jl     clip_start
    cmp    dx,word ptr cs:[line_clip_ymax]
    jle    clipped

; Cut the line (the method of Cohen and Sutherland). Each end gets a
; code with a bit for each edge it lies beyond. SI = code of the second
; end, now in AX, BX; DI = code of the first, now in CX, DX.
clip_start:
    call   compute_outcode
    xchg   cx,ax
    xchg   bx,dx
    mov    di,si
    call   compute_outcode
    mov    bp,di
    or     bp,si
    je     clipped                      ; both ends are inside
    test   di,si
    jne    line_done                    ; both are beyond the same edge

    ; Move one end to an edge and test again: the second end if it lies
    ; outside, otherwise the first. The carry says that it was moved.
    shl    si,1
    call   word ptr cs:[si+line_clip_dispatch]
    jc     clip_start
    xchg   cx,ax
    xchg   bx,dx
    shl    di,1
    call   word ptr cs:[di+line_clip_dispatch]
    jmp    clip_start
clipped:
    jmp    draw_main
line_done:
    jmp    draw_finish

; [200A:09F7] The routine for each code, 0 to 15. A code with two bits
; is cut at one edge first. The codes 3, 7 and 11 to 15 stand for two
; opposite edges and cannot occur while the clip rectangle is not empty.
_line_dispatch_begin label byte
line_clip_dispatch dw offset clip_accept  ; 0: inside
    dw     offset clip_top              ; 1: above
    dw     offset clip_bottom           ; 2: below
    dw     offset clip_accept           ; 3
    dw     offset clip_left             ; 4: left
    dw     offset clip_left             ; 5: left and above
    dw     offset clip_bottom           ; 6: left and below
    dw     offset clip_accept           ; 7
    dw     offset clip_right            ; 8: right
    dw     offset clip_top              ; 9: right and above
    dw     offset clip_right            ; 10: right and below
    dw     offset clip_accept           ; 11 to 15
    dw     offset clip_accept
    dw     offset clip_accept
    dw     offset clip_accept
    dw     offset clip_accept
_line_dispatch_end label byte

; [200A:0A17] The clip routines. AX, BX = the end to move, CX, DX = the
; other end. The carry is set when the end was moved.
clip_accept:
    clc
    ret

clip_top:
    mov    si,word ptr cs:[line_clip_ymin]
    call   intersect_y
    stc
    ret

clip_bottom:
    mov    si,word ptr cs:[line_clip_ymax]

    ; With the signs of all y turned round the bottom is a top.
    neg    si
    neg    bx
    neg    dx
    call   intersect_y
    neg    bx
    neg    dx
    stc
    ret

; [200A:0A37] Move point 1 = AX, BX along the line to point 2 = CX, DX,
; as far as y = SI:
; x = x1 + (x2 - x1) * (SI - y1) / (y2 - y1).
intersect_y:
    push   dx
    push   ax
    mov    bp,dx
    sub    bp,bx
    neg    ax
    add    ax,cx
    mov    dx,si
    sub    dx,bx
    imul   dx
    idiv   bp
    pop    dx
    add    ax,dx
    pop    dx
    mov    bx,si
    ret

clip_left:
    mov    si,word ptr cs:[line_clip_xmin]
    call   intersect_x
    stc
    ret

clip_right:
    mov    si,word ptr cs:[line_clip_xmax]

    ; With the signs of all x turned round the right is a left.
    neg    ax
    neg    cx
    neg    si
    call   intersect_x
    neg    ax
    neg    cx
    stc
    ret

; [200A:0A6E] Move point 1 = AX, BX along the line to point 2 = CX, DX,
; as far as x = SI:
; y = y1 + (y2 - y1) * (SI - x1) / (x2 - x1).
intersect_x:
    push   dx
    mov    bp,cx
    sub    bp,ax
    sub    dx,bx
    neg    ax
    add    ax,si
    imul   dx
    idiv   bp
    add    bx,ax
    pop    dx
    mov    ax,si
    ret

; [200A:0A83] SI = the OUT_ bits of the point AX, BX.
compute_outcode:
    xor    si,si
    cmp    bx,word ptr cs:[line_clip_ymin]
    jge    outcode_ymax
    or     si,OUT_ABOVE
outcode_ymax:
    cmp    bx,word ptr cs:[line_clip_ymax]
    jle    outcode_xmin
    or     si,OUT_BELOW
outcode_xmin:
    cmp    ax,word ptr cs:[line_clip_xmin]
    jge    outcode_xmax
    or     si,OUT_LEFT
outcode_xmax:
    cmp    ax,word ptr cs:[line_clip_xmax]
    jle    outcode_done
    or     si,OUT_RIGHT
outcode_done:
    ret

; [200A:0AAE] Draw the line; both ends lie inside the clip rectangle now.
; The upper end becomes the start: AX = its x, BX = its y.
draw_main:
_line_draw_main label byte
    sub    dx,bx
    jne    draw_y_delta
    jmp    short draw_horizontal
draw_y_delta:
    jg     draw_y_positive
    neg    dx
    xchg   cx,ax
    sub    bx,dx

; BX = offset of the row, DX = height, CX = width, SI = step in x.
draw_y_positive:
    shl    bx,1
    mov    bx,word ptr cs:[bx+_graphics_row_offsets]
    mov    si,1
    sub    cx,ax
    jne    draw_x_delta
    jmp    short draw_vertical
draw_x_delta:
    jg     draw_x_positive
    neg    cx
    neg    si

; Sloping lines (the method of Bresenham). DI = the longer side, CX
; counts it down, DX = the shorter side, BP = the running remainder,
; BX = the offset of the pixel.
draw_x_positive:
    cmp    cx,dx
    jge    draw_shallow

    ; Steep: one pixel in every row.
    xchg   cx,dx
    mov    di,cx
    mov    bp,cx
    shr    bp,1
    add    bx,ax
    mov    ax,word ptr cs:[_line_color]
draw_steep_loop:
    mov    byte ptr es:[bx],al
    dec    cx
    jl     draw_finish
    add    bx,SCREEN_WIDTH
    sub    bp,dx
    jge    draw_steep_loop
    add    bp,di
    add    bx,si
    jmp    draw_steep_loop

; Shallow: one pixel in every x.
draw_shallow:
    mov    di,cx
    mov    bp,cx
    shr    bp,1
    add    bx,ax
    mov    ax,word ptr cs:[_line_color]
draw_shallow_loop:
    mov    byte ptr es:[bx],al
    dec    cx
    jl     draw_finish
    add    bx,si
    sub    bp,dx
    jge    draw_shallow_loop
    add    bp,di
    add    bx,SCREEN_WIDTH
    jmp    draw_shallow_loop

; AX, CX = the two x in either order, BX = the row.
draw_horizontal:
_line_draw_horizontal label byte
    cmp    ax,cx
    jl     horizontal_ordered
    xchg   cx,ax
horizontal_ordered:
    sub    cx,ax
    inc    cx
    shl    bx,1
    mov    bx,word ptr cs:[bx+_graphics_row_offsets]
    add    bx,ax
    mov    di,bx
    mov    ax,word ptr cs:[_line_color]
    mov    ah,al

    ; One byte first when the offset is odd, then words, then the last
    ; byte.
    test   di,1
    je     horizontal_words
    stosb
    dec    cx
horizontal_words:
    mov    dx,cx
    shr    cx,1
    je     horizontal_tail
    rep    stosw
horizontal_tail:
    test   dx,1
    je     horizontal_done
    stosb
horizontal_done:
    jmp    short draw_finish

draw_vertical:
    mov    cx,dx
    inc    cx
    add    bx,ax
    mov    ax,word ptr cs:[_line_color]
vertical_loop:
    mov    byte ptr es:[bx],al
    add    bx,SCREEN_WIDTH
    loop   vertical_loop
    jmp    short draw_finish
_line_color dw 0                        ; [200A:0B5D] the colour
draw_finish:
_line_draw_finish label byte
    pop    si
    pop    es
    pop    dx
    pop    di
    pop    cx
    pop    bx
    pop    bp
    pop    ax
    pop    bp
    ret
line_core endp

; [200A:0B69] An empty entry.
graphics_slot_0b69 label far
    retf

arg_tile_number      equ 06h
arg_tile_column      equ 08h            ; x in columns
arg_tile_y           equ 0ah
arg_tile_house       equ 0ch            ; bits 0..3 are used

; [200A:0B6A] Draw one map tile on the selected page.
;   void far tile_draw(int number, int column, int y, int house);
; The pixels and palettes are those of _tile_source_set, the size is that
; of _tile_size_set. Each tile has a palette of 16 colours, chosen by a
; table with one byte for each tile. The colours 90h..A0h of the palette
; are raised by 16 for each house. A pixel whose colour is 0 is left as it
; is. Nothing is cut at the edges of the page, and the tile number is not
; checked.
;
; ORIGINAL: with A0h the range has 17 colours, one more than a house has.
; DEFECT: ui_widget_draw (widget.c) passes three arguments only; the house
; is then the word above them on the stack (original-defects-notes.txt,
; 32A1:0729).
_graphics_tile_draw proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    cld

    ; The shade: 16 * house.
    mov    ax,word ptr [bp+arg_tile_house]
    and    ax,000fh
    shl    ax,1
    shl    ax,1
    shl    ax,1
    shl    ax,1
    mov    byte ptr cs:[blit_shade],al

    ; SI = the palette of the tile.
    lds    si,dword ptr cs:[blit_palette_numbers]
    mov    ax,word ptr [bp+arg_tile_number]
    add    si,ax
    lodsb
    xor    ah,ah
    mov    cx,4
    shl    ax,cl
    lds    si,dword ptr cs:[blit_palette_source]
    add    si,ax

    ; Copy it to blit_palette_scratch, with the colours of the house.
    mov    ax,cs
    mov    es,ax
    mov    di,offset blit_palette_scratch
    mov    cx,0010h
blit_palette_entry:
    lodsb
    cmp    al,HOUSE_COLOR_FIRST
    jl     blit_palette_store
    cmp    al,HOUSE_COLOR_LAST
    jg     blit_palette_store
    add    al,byte ptr cs:[blit_shade]
blit_palette_store:
    stosb
    loop   blit_palette_entry

    ; ES:DI = the place on the page.
    mov    di,word ptr [bp+arg_tile_y]
    shl    di,1
    mov    di,word ptr cs:[di+_graphics_row_offsets]
    mov    ax,word ptr [bp+arg_tile_column]
    shl    ax,1
    shl    ax,1
    shl    ax,1
    add    di,ax
    call   _graphics_video_segment
    mov    es,ax
    mov    si,word ptr cs:[blit_dispatch]
    jmp    word ptr cs:[si+_graphics_blit_dispatch_begin]
_graphics_blit_dispatch_begin label word  ; [200A:0BE0]
    dw     offset blit_decode_entry     ; 0: 8 by 8 pixels
    dw     offset blit_decode_entry     ; 2: 16 by 16 pixels
    dw     offset blit_skip_entry       ; 4: any other size, nothing
_graphics_blit_dispatch_end label byte

blit_decode_entry:
    mov    ax,word ptr [bp+arg_tile_number]
    call   blit_decode_stream
    jmp    short blit_cleanup
blit_skip_entry:
    jmp    short blit_cleanup

; [200A:0BF0] Draw the pixels of tile AX at ES:DI. A byte holds two
; pixels, the left one in its high four bits.
blit_decode_stream proc near
    ; DS:SI = the pixels of the tile.
    mov    dx,word ptr cs:[blit_tile_paragraphs]
    mul    dx
    mov    si,word ptr cs:[blit_source_offset]
    add    ax,word ptr cs:[blit_source_segment]
    mov    ds,ax

    ; DH = rows, CH = pairs in a row, BX = the colours, BP = the gap.
    mov    dx,word ptr cs:[blit_row_count]
    mov    dh,dl
    mov    cx,word ptr cs:[blit_pairs_per_row]
    mov    ch,cl
    mov    bx,offset blit_palette_scratch
    mov    bp,word ptr cs:[blit_row_gap]
    mov    cl,4                         ; for the shift below
blit_row_begin:
    push   cx
    mov    dl,ch                        ; pairs left in the row
blit_pair:
    ; AL = colour of the left pixel, AH = colour of the right one. The
    ; carry of each addition or subtraction tells whether it is 0; both
    ; answers go into CH: bit 1 = the right one is not 0, bit 0 = the left
    ; one is 0.
    xor    ch,ch
    lodsb
    mov    ah,al
    shr    ah,cl
    and    al,0fh
    xlat   byte ptr cs:[bx]
    add    al,0ffh
    rcl    ch,1
    inc    al
    xchg   ah,al
    xlat   byte ptr cs:[bx]
    sub    al,1
    rcl    ch,1
    inc    al

    ; Now the carry = the left one is 0, zero = the right one is 0.
    shr    ch,1
    jbe    blit_one_or_skip
    stosw
    dec    dl
    jne    blit_pair
    jmp    short blit_row_end

blit_one_or_skip:
    jb     blit_skip_left
    stosb                               ; the left pixel only
    inc    di
    dec    dl
    jne    blit_pair
    jmp    short blit_row_end

blit_skip_left:
    je     blit_skip_both
    inc    di
    xchg   ah,al
    stosb                               ; the right pixel only
    dec    dl
    jne    blit_pair
    jmp    short blit_row_end
blit_skip_both:
    inc    di
    inc    di
    dec    dl
    jne    blit_pair
blit_row_end:
    pop    cx
    add    di,bp
    dec    dh
    jne    blit_row_begin
    ret
blit_decode_stream endp

blit_cleanup:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_tile_draw endp

; [200A:0C72] What _graphics_tile_draw adds to the house colours.
blit_shade db 0

; [200A:0C73] Combine every pixel of a rectangle on the selected page with
; a colour by exclusive or. Doing it twice restores the picture.
;   void far rectangle_xor(int x1, int y1, int x2, int y2, int color);
; Both corners belong to the rectangle and may come in any order. Each
; coordinate is limited to the page, so a rectangle wholly outside it
; still changes the pixels at the edge.
_graphics_rect_xor proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   di
    push   dx
    push   es

    ; DI = x1, limited to 0..319; the other three follow in the same way.
    mov    di,word ptr [bp+arg_shape_x1]
    cmp    di,0
    jge    rect_x1_nonnegative
    xor    di,di
rect_x1_nonnegative:
    cmp    di,SCREEN_WIDTH
    jl     rect_x1_bounded
    mov    di,SCREEN_WIDTH-1
rect_x1_bounded:
    mov    dx,word ptr [bp+arg_shape_y1]
    cmp    dx,0
    jge    rect_y1_nonnegative
    xor    dx,dx
rect_y1_nonnegative:
    cmp    dx,SCREEN_HEIGHT
    jl     rect_y1_bounded
    mov    dx,SCREEN_HEIGHT-1
rect_y1_bounded:
    mov    ax,word ptr [bp+arg_shape_x2]
    cmp    ax,0
    jge    rect_x2_nonnegative
    xor    ax,ax
rect_x2_nonnegative:
    cmp    ax,SCREEN_WIDTH
    jl     rect_x2_bounded
    mov    ax,SCREEN_WIDTH-1
rect_x2_bounded:
    ; Put the two x in order; the width.
    cmp    ax,di
    jge    rect_x_ordered
    xchg   di,ax
rect_x_ordered:
    sub    ax,di
    inc    ax
    mov    word ptr cs:[rect_width],ax
    mov    ax,word ptr [bp+arg_shape_y2]
    cmp    ax,0
    jge    rect_y2_nonnegative
    xor    ax,ax
rect_y2_nonnegative:
    cmp    ax,SCREEN_HEIGHT
    jl     rect_y2_bounded
    mov    ax,SCREEN_HEIGHT-1
rect_y2_bounded:
    ; Put the two y in order; the height.
    cmp    ax,dx
    jge    rect_y_ordered
    xchg   dx,ax
rect_y_ordered:
    sub    ax,dx
    inc    ax
    mov    word ptr cs:[rect_height],ax
    mov    ax,word ptr [bp+arg_shape_color]
    mov    byte ptr cs:[rect_color],al

    ; DI = offset of the first pixel.
    mov    bx,dx
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    di,ax
    mov    ax,SCREEN_WIDTH
    sub    ax,word ptr cs:[rect_width]
    mov    word ptr cs:[rect_row_gap],ax
    call   _graphics_video_segment
    mov    es,ax
    mov    cx,word ptr cs:[rect_height]
    mov    bl,byte ptr cs:[rect_color]

rect_xor_row:
    mov    dx,word ptr cs:[rect_width]
rect_xor_pixels:
    xor    byte ptr es:[di],bl
    inc    di
    dec    dx
    jne    rect_xor_pixels
    add    di,word ptr cs:[rect_row_gap]
    loop   rect_xor_row
    pop    es
    pop    dx
    pop    di
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_rect_xor endp

arg_flag             equ 06h

; [200A:0D26] Store a byte in _graphics_flag_byte and return the old one
; in AX. What it stands for is not known: nothing else in this file reads
; it, and the entry in the table has no label and no user.
_graphics_flag_exchange proc far
    push   bp
    mov    bp,sp
    push   bx
    xor    ax,ax
    mov    al,byte ptr cs:[_graphics_flag_byte]
    mov    bx,word ptr [bp+arg_flag]
    mov    byte ptr cs:[_graphics_flag_byte],bl
    pop    bx
    pop    bp
    retf
_graphics_flag_exchange endp

; [200A:0D3B] Fill a rectangle on the selected page.
;   void far rectangle_fill(int x1, int y1, int x2, int y2, int color);
; Both corners belong to the rectangle; x1, y1 must be the top left one,
; otherwise nothing is drawn.
;
; DEFECT: a rectangle that passes the right edge or the bottom of the
; page is not drawn at all; the limiting of x2 and y2 to the last pixel
; comes after that test and never happens. At the left and the top a
; negative coordinate becomes 0, so a rectangle wholly outside there
; still fills the first column or row.
_graphics_fill_rectangle proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   di
    push   dx
    push   es
    push   si
    cld
    mov    ax,word ptr [bp+arg_shape_color]
    mov    byte ptr cs:[_graphics_fill_color],al
    call   _graphics_video_segment
    mov    es,ax

    ; AX = x1, BX = y1, CX = x2, DX = y2.
    mov    ax,word ptr [bp+arg_shape_x1]
    cmp    ax,SCREEN_WIDTH
    jge    fill_done
    or     ax,ax
    jns    fill_x_nonnegative
    xor    ax,ax
fill_x_nonnegative:
    mov    bx,word ptr [bp+arg_shape_y1]
    cmp    bx,SCREEN_HEIGHT
    jge    fill_done
    or     bx,bx
    jns    fill_y_nonnegative
    xor    bx,bx
fill_y_nonnegative:
    mov    cx,word ptr [bp+arg_shape_x2]
    cmp    cx,0
    jge    fill_x2_nonnegative
    xor    cx,cx
fill_x2_nonnegative:
    cmp    cx,SCREEN_WIDTH
    jge    fill_done
    mov    dx,word ptr [bp+arg_shape_y2]
    cmp    dx,0
    jge    fill_y2_nonnegative
    xor    dx,dx
fill_y2_nonnegative:
    cmp    dx,SCREEN_HEIGHT
    jge    fill_done
    cmp    ax,cx
    ja     fill_done
    cmp    bx,dx
    ja     fill_done

    ; Never true, see above.
    cmp    cx,SCREEN_WIDTH
    jl     fill_x2_bounded
    mov    cx,SCREEN_WIDTH-1
fill_x2_bounded:
    cmp    dx,SCREEN_HEIGHT
    jl     fill_y2_bounded
    mov    dx,SCREEN_HEIGHT-1
fill_y2_bounded:
    ; DI = offset of the first pixel, BP = rows, CX and DX = width,
    ; BX = bytes from the end of a row to the next.
    mov    si,ax
    mov    di,ax
    mov    bp,dx
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    di,ax
    shr    bx,1
    sub    bp,bx
    inc    bp
    inc    cx
    sub    cx,si
    mov    bx,SCREEN_WIDTH
    sub    bx,cx
    mov    dx,cx
    mov    al,byte ptr cs:[_graphics_fill_color]
fill_row:
    rep    stosb
    mov    cx,dx
    add    di,bx
    dec    bp
    jg     fill_row
fill_done:
    pop    si
    pop    es
    pop    dx
    pop    di
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_fill_rectangle endp

; [200A:0DDD] AX = the odd word of the selected page in page_segments.
; Nothing in the program calls it.
_graphics_current_odd_page proc near
    push   ds
    push   si
    mov    ds,word ptr cs:[page_number_segment]
    mov    si,word ptr cs:[page_number_offset]
    lodsb
    and    ax,PAGE_MASK
    or     ax,1
    shl    ax,1
    mov    ds,word ptr cs:[page_table_segment]
    mov    si,word ptr cs:[page_table_offset]
    add    si,ax
    lodsw
    pop    si
    pop    ds
    ret
_graphics_current_odd_page endp

; [200A:0E02] AX = the segment of the selected page, the even word of its
; pair. The routines that draw on the selected page call it, all but
; _graphics_to_selected, which passes the page to
; _graphics_resource_slot_even.
_graphics_video_segment proc near
    push   ds
    push   si
    mov    ds,word ptr cs:[page_number_segment]
    mov    si,word ptr cs:[page_number_offset]
    lodsb
    and    ax,PAGE_EVEN_MASK
    shl    ax,1
    mov    ds,word ptr cs:[page_table_segment]
    mov    si,word ptr cs:[page_table_offset]
    add    si,ax
    lodsw
    pop    si
    pop    ds
    ret
_graphics_video_segment endp

; [200A:0E24] AX = the odd word of page AX in page_segments. Higher bits
; of the page number are ignored.
_graphics_resource_slot_odd proc near
    and    ax,PAGE_EVEN_MASK
    add    ax,1
    jmp    short page_table_read

; [200A:0E2C] The same for the even word.
_graphics_resource_slot_even:
    and    ax,PAGE_EVEN_MASK
page_table_read:
    push   ds
    push   si
    shl    ax,1
    lds    si,dword ptr cs:[page_table_pointer]
    add    si,ax
    lodsw
    pop    si
    pop    ds
    ret
_graphics_resource_slot_odd endp

; Arguments of the two pixel routines.
arg_pixel_x          equ 06h
arg_pixel_y          equ 08h
arg_pixel_color      equ 0ah

; [200A:0E3E] The colour of a pixel of the selected page, 0 outside it.
;   int far pixel_read(int x, int y);
_graphics_pixel_read proc far
    push   bp
    mov    bp,sp
    push   bx
    push   ds
    push   si
    mov    bx,word ptr [bp+arg_pixel_y]
    or     bx,bx
    js     graphics_pixel_invalid
    cmp    bx,SCREEN_HEIGHT
    jge    graphics_pixel_invalid
    shl    bx,1
    mov    si,word ptr cs:[bx+_graphics_row_offsets]
    mov    ax,word ptr [bp+arg_pixel_x]
    or     ax,ax
    js     graphics_pixel_invalid
    cmp    ax,SCREEN_WIDTH
    jge    graphics_pixel_invalid
    add    si,ax
    call   _graphics_video_segment
    mov    ds,ax
    lodsb
    xor    ah,ah
    jmp    short graphics_pixel_done
graphics_pixel_invalid:
    xor    ax,ax
graphics_pixel_done:
    pop    si
    pop    ds
    pop    bx
    pop    bp
    retf
_graphics_pixel_read endp

arg_list             equ 06h
arg_list_seg         equ 08h

; [200A:0E77] Exchange a list of far pointers with
; graphics_callback_slots, as far as graphics_callback_count goes:
;   void far patch(void far *far *list);
; A pointer of the list that is not null goes into its slot. For a null
; one the list gets the offset that the slot holds, with the segment of
; this library. The carry is set when that offset is 0 as well, and the
; work ends there.
; Its address is what _graphics_module_span returns, but the program does
; not call it: graphics_driver_start ignores the result.
;
; ORIGINAL: the count is 0 and is not tested, so a call would go through
; 65536 pointers unless a missing one ended it.
_graphics_patch_callbacks proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    cld
    mov    si,word ptr [bp+arg_list]
    mov    ds,word ptr [bp+arg_list_seg]
    mov    di,offset graphics_callback_slots
    mov    ax,cs
    mov    es,ax
    mov    cx,word ptr cs:[graphics_callback_count]
graphics_callback_next:
    ; DX = offset, AX = segment from the list; BX = 0 when both are 0.
    xor    bx,bx
    lodsw
    mov    dx,ax
    lodsw
    or     bx,ax
    or     bx,dx
    je     graphics_callback_default
    xchg   ax,dx
    stosw
    xchg   ax,dx
    stosw
    loop   graphics_callback_next
    jmp    short graphics_callback_success

graphics_callback_default:
    sub    si,4
    mov    dx,word ptr es:[di]
    add    di,4
    or     dx,dx
    je     graphics_callback_missing
    mov    word ptr [si],dx
    add    si,2
    mov    word ptr [si],es
    add    si,2
    loop   graphics_callback_next
graphics_callback_success:
    clc
    jmp    short graphics_callback_return
graphics_callback_missing:
    stc
graphics_callback_return:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_patch_callbacks endp

; [200A:0ED0] What the module entry returns: AX = the offset of
; _graphics_patch_callbacks, DX = the size of the library in paragraphs of
; 16 bytes, rounded up. BX is changed.
_graphics_module_span proc far
    push   bp
    mov    bp,sp
    push   cx
    mov    bx,offset row040_end
    mov    cl,4
    shr    bx,cl
    inc    bx
    mov    dx,bx
    mov    ax,offset _graphics_patch_callbacks
    pop    cx
    pop    bp
    retf
_graphics_module_span endp

; [200A:0EE4] An empty entry.
graphics_slot_0ee4 label far
    retf

arg_tiles_page         equ 06h
arg_tiles_palettes     equ 08h
arg_tiles_palettes_seg equ 0ah
arg_tiles_numbers      equ 0ch
arg_tiles_numbers_seg  equ 0eh

; [200A:0EE5] Set where _graphics_tile_draw takes its tiles from.
;   void far tile_source_set(int page, void far *palettes,
;       void far *numbers, unsigned count);
;
;   page      the page whose memory holds the pixels (icon_load)
;   palettes  16 bytes each
;   numbers   the palette number of each tile, one byte each
;   count     the number of tiles; not read
_graphics_tile_source_set proc far
    push   bp
    mov    bp,sp
    push   ax
    mov    ax,word ptr [bp+arg_tiles_page]
    call   _graphics_resource_slot_odd
    mov    word ptr cs:[blit_source_segment],ax
    mov    word ptr cs:[blit_source_offset],0
    mov    ax,word ptr [bp+arg_tiles_palettes]
    mov    word ptr cs:[blit_palette_source],ax
    mov    ax,word ptr [bp+arg_tiles_palettes_seg]
    mov    word ptr cs:[blit_palette_source+2],ax
    mov    ax,word ptr [bp+arg_tiles_numbers]
    mov    word ptr cs:[blit_palette_numbers],ax
    mov    ax,word ptr [bp+arg_tiles_numbers_seg]
    mov    word ptr cs:[blit_palette_numbers+2],ax
    mov    ax,0ffffh
    mov    word ptr cs:[blit_metadata_select],ax
    pop    ax
    pop    bp
    retf
_graphics_tile_source_set endp

; [200A:0F20] As _graphics_rectangle_from_page, from the selected page.
; Its entry in the table has no label and no user.
_graphics_from_selected proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    push   ds
    push   si
    mov    ds,word ptr cs:[page_number_segment]
    mov    si,word ptr cs:[page_number_offset]
    lodsw
    and    ax,PAGE_MASK
    pop    si
    pop    ds
    mov    word ptr [bp+block_page],ax
    jmp    near ptr rectangle_from_page_body

    ; Not reached.
    pop    bp
    retf
_graphics_from_selected endp

; [200A:0F40] Two empty entries.
graphics_slot_0f40 label far
    retf

graphics_slot_0f41 label far
    retf

; [200A:0F42] An entry that does nothing; no user.
_graphics_empty proc far
    push   bp
    mov    bp,sp
    pop    bp
    retf
_graphics_empty endp

arg_swap_page        equ 06h

; [200A:0F47] Exchange the contents of a page with those of page 0. Its
; entry in the table has no label and no user.
_graphics_page_exchange proc far
    push   bp
    mov    bp,sp
    push   ax
    push   cx
    push   di
    push   ds
    push   es
    push   si
    xor    cx,cx
    mov    si,cx
    mov    di,cx
    mov    ax,word ptr [bp+arg_swap_page]
    call   near ptr _graphics_resource_slot_even
    mov    ds,ax
    mov    ax,0
    call   near ptr _graphics_resource_slot_even
    mov    es,ax
    mov    cx,PAGE_WORDS
    cld
page_exchange_word:
    ; MOVSW stores the word of the page in page 0; the old one goes back.
    mov    ax,word ptr es:[di]
    movsw
    mov    word ptr [si-2],ax
    loop   page_exchange_word
    pop    si
    pop    es
    pop    ds
    pop    di
    pop    cx
    pop    ax
    pop    bp
    retf
_graphics_page_exchange endp

; [200A:0F7B] Five empty entries.
graphics_slot_0f7b label far
    retf

graphics_slot_0f7c label far
    retf

graphics_slot_0f7d label far
    retf

graphics_slot_0f7e label far
    retf

graphics_slot_0f7f label far
    retf

; [200A:0F80] Set a pixel of the selected page; nothing happens outside
; it.
;   void far pixel_write(int x, int y, int color);
_graphics_pixel_write proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   es
    push   di
    mov    bx,word ptr [bp+arg_pixel_y]
    or     bx,bx
    js     graphics_write_invalid
    cmp    bx,SCREEN_HEIGHT
    jge    graphics_write_invalid
    shl    bx,1
    mov    di,word ptr cs:[bx+_graphics_row_offsets]
    mov    ax,word ptr [bp+arg_pixel_x]
    or     ax,ax
    js     graphics_write_invalid
    cmp    ax,SCREEN_WIDTH
    jge    graphics_write_invalid
    add    di,ax
    call   _graphics_video_segment
    mov    es,ax
    mov    ax,word ptr [bp+arg_pixel_color]
    stosb
graphics_write_invalid:
    pop    di
    pop    es
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_pixel_write endp

; [200A:0FB8] Copy the four words of page_current to page_saved. The mouse
; routines call this and _graphics_page_restore around the drawing of the
; pointer. No drawing routine of this library reads either set, so the
; two have no effect on the picture.
;   void far page_window_save(void);
_graphics_page_save proc far
    push   bp
    mov    bp,sp
    push   ax
    mov    ax,word ptr cs:[page_current]
    mov    word ptr cs:[page_saved],ax
    mov    ax,word ptr cs:[page_current+2]
    mov    word ptr cs:[page_saved+2],ax
    mov    ax,word ptr cs:[page_current+4]
    mov    word ptr cs:[page_saved+4],ax
    mov    ax,word ptr cs:[page_current+6]
    mov    word ptr cs:[page_saved+6],ax
    pop    ax
    pop    bp
    retf
_graphics_page_save endp

; [200A:0FDF] Two empty entries.
graphics_slot_0fdf label far
    retf

graphics_slot_0fe0 label far
    retf

; [200A:0FE1] Copy page_saved back to page_current and set page_saved to
; 0, 40, 0, 200. The mouse routines pass a far pointer, which is not read.
;   void far page_window_restore(void far *unused);
; GUESS: the four words are a window on the page, 40 columns by 200 rows
; being the whole of it.
_graphics_page_restore proc far
    push   bp
    mov    bp,sp
    push   ax
    mov    ax,word ptr cs:[page_saved]
    mov    word ptr cs:[page_current],ax
    mov    word ptr cs:[page_saved],0
    mov    ax,word ptr cs:[page_saved+2]
    mov    word ptr cs:[page_current+2],ax
    mov    word ptr cs:[page_saved+2],0028h
    mov    ax,word ptr cs:[page_saved+4]
    mov    word ptr cs:[page_current+4],ax
    mov    word ptr cs:[page_saved+4],0
    mov    ax,word ptr cs:[page_saved+6]
    mov    word ptr cs:[page_current+6],ax
    mov    word ptr cs:[page_saved+6],00C8h
    pop    ax
    pop    bp
    retf
_graphics_page_restore endp

; [200A:1024] Two empty entries.
graphics_slot_1024 label far
    retf

graphics_slot_1025 label far
    retf

; [200A:1026] Copy a rectangle from page 0 to memory.
;   unsigned far rectangle_from_page(int x, int y, int columns,
;       unsigned rows, void far *target);
; The reverse of _graphics_rectangle_to_page, with the same arguments and
; the same treatment of x, y and of the edges. It returns the bytes
; written in AX; no caller in the program uses the result. A size that
; is not positive copies nothing here and returns 0.
_graphics_rectangle_from_page proc far
    push   bp
    mov    bp,sp
    sub    sp,2
    mov    ax,0
    mov    word ptr [bp+block_page],ax
rectangle_from_page_body:
    push   bx
    push   cx
    push   dx
    push   di
    push   si
    push   ds
    push   es

    ; SI = 8 * x, DX = y, both limited to the page.
    cld
    mov    si,word ptr [bp+arg_block_x]
    cmp    si,0
    jge    from_x_nonnegative
    xor    si,si
from_x_nonnegative:
    cmp    si,SCREEN_COLUMNS
    jl     from_x_bounded
    mov    si,SCREEN_COLUMNS-1
from_x_bounded:
    shl    si,1
    shl    si,1
    shl    si,1
    mov    dx,word ptr [bp+arg_block_y]
    cmp    dx,0
    jge    from_y_nonnegative
    xor    dx,dx
from_y_nonnegative:
    cmp    dx,SCREEN_HEIGHT
    jl     from_y_bounded
    mov    dx,SCREEN_HEIGHT-1
from_y_bounded:
    ; BX = columns, CX = rows, limited.
    mov    bx,word ptr [bp+arg_block_columns]
    cmp    bx,0
    jg     from_width_positive
from_empty:
    xor    ax,ax
    jmp    short from_done
from_width_positive:
    cmp    bx,SCREEN_COLUMNS
    jle    from_width_signed_bounded
    mov    bx,SCREEN_COLUMNS
from_width_signed_bounded:
    mov    cx,word ptr [bp+arg_block_rows]
    cmp    cx,0
    jle    from_empty
    cmp    cx,SCREEN_HEIGHT
    jle    from_height_signed_bounded
    mov    cx,SCREEN_HEIGHT
from_height_signed_bounded:
    ; The start stays on the stack for the count at the end.
    mov    di,word ptr [bp+arg_block_memory]
    push   di
    mov    es,word ptr [bp+arg_block_segment]

    ; The size is tested a second time, unsigned; it always passes.
    cmp    bx,SCREEN_COLUMNS
    jbe    from_width_bounded
    mov    bx,SCREEN_COLUMNS
from_width_bounded:
    or     bx,bx
    jne    from_width_nonzero
from_finish:
    jmp    short from_count
from_width_nonzero:
    cmp    cx,SCREEN_HEIGHT
    jbe    from_height_bounded
    mov    cx,SCREEN_HEIGHT
from_height_bounded:
    or     cx,cx
    je     from_finish

    ; SI = offset of the first pixel.
    push   bx
    mov    bx,dx
    shl    bx,1
    mov    ax,word ptr cs:[bx+_graphics_row_offsets]
    add    si,ax
    pop    bx

    ; DX = rows, BX = words in a row.
    mov    dx,cx
    shl    bx,1
    shl    bx,1
    mov    ax,word ptr [bp+block_page]
    call   _graphics_resource_slot_even
    mov    ds,ax

    ; AX = bytes from the end of a row to the next.
    mov    ax,SCREEN_WIDTH/2
    sub    ax,bx
    shl    ax,1
from_row:
    mov    cx,bx
    rep    movsw
    add    si,ax
    dec    dx
    jne    from_row

from_count:
    mov    ax,di
    pop    di
    sub    ax,di
from_done:
    pop    es
    pop    ds
    pop    si
    pop    di
    pop    dx
    pop    cx
    pop    bx
    mov    sp,bp
    pop    bp
    retf
_graphics_rectangle_from_page endp

; [200A:10E7] Set the clip rectangle of the lines; its edges belong to it.
;   void far line_clip_bounds_set(int x1, int y1, int x2, int y2);
; It is not checked against the page.
_line_clip_set proc far
    push   bp
    mov    bp,sp
    push   ax
    mov    ax,word ptr [bp+arg_shape_x1]
    mov    word ptr cs:[line_clip_xmin],ax
    mov    ax,word ptr [bp+arg_shape_y1]
    mov    word ptr cs:[line_clip_ymin],ax
    mov    ax,word ptr [bp+arg_shape_x2]
    mov    word ptr cs:[line_clip_xmax],ax
    mov    ax,word ptr [bp+arg_shape_y2]
    mov    word ptr cs:[line_clip_ymax],ax
    pop    ax
    pop    bp
    retf
_line_clip_set endp

; [200A:110A] Two empty entries.
graphics_slot_110a label far
    retf

graphics_slot_110b label far
    retf

arg_colors_source     equ 06h
arg_colors_source_seg equ 08h
arg_colors_first      equ 0ah
arg_colors_last       equ 0ch

; [200A:110C] Set the colours of the glyph pixel values first..last.
;   void far glyph_colors_range_set(const unsigned char far *source,
;       unsigned first, unsigned last);
; source has one byte for each of them. Only bits 0..3 of first and last
; count; nothing is done when last is below first. Each colour goes into
; the first row and the first column of _graphics_glyph_colors.
_graphics_glyph_color_set proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   es
    push   si
    push   di
    push   ds
    cld
    mov    si,word ptr [bp+arg_colors_source]
    mov    ds,word ptr [bp+arg_colors_source_seg]
    mov    bx,word ptr [bp+arg_colors_first]
    and    bx,000fh
    mov    cx,word ptr [bp+arg_colors_last]
    and    cx,000fh
    cmp    cx,bx
    jl     short glyph_colors_done
    sub    cx,bx
    inc    cx
    mov    ax,cs
    mov    es,ax

    ; DI = place in the first row, BX = place in the first column.
    mov    di,offset _graphics_glyph_colors
    add    di,bx
    shl    bx,1
    shl    bx,1
    shl    bx,1
    shl    bx,1
    add    bx,offset _graphics_glyph_colors
glyph_colors_next:
    lodsb
    stosb
    mov    byte ptr es:[bx],al
    add    bx,0010h
    loop   glyph_colors_next
glyph_colors_done:
    pop    ds
    pop    di
    pop    si
    pop    es
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_glyph_color_set endp

; [200A:1158] An empty entry.
graphics_slot_1158 label far
    retf

; [200A:1159] Return 0 in DX:AX. Its entry in the table has no label and
; no user.
_graphics_zero_result proc far
    push   bp
    mov    bp,sp
    xor    ax,ax
    xor    dx,dx
    pop    bp
    retf
_graphics_zero_result endp

arg_size_columns     equ 06h
arg_size_rows        equ 08h
arg_size_third       equ 0ah
arg_size_third_high  equ 0ch

; [200A:1162] Set the size of the tiles for _graphics_tile_draw.
;   void far tile_size_set(int columns, int rows, unsigned long third);
; columns and rows count 8 pixels. Only square tiles below 3 by 3 are
; drawn; for any other size _graphics_tile_draw draws nothing. third is
; stored and not read (icon_load passes 0).
;
; DEFECT: for tiles of 1 by 1 the size of a tile comes out as 0
; paragraphs, so every number draws tile 0. A tile of 2 by 2 has 8
; paragraphs, which is right.
_graphics_tile_size_set proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    mov    ax,word ptr [bp+arg_size_third]
    mov    word ptr cs:[blit_argument0],ax
    mov    ax,word ptr [bp+arg_size_third_high]
    mov    word ptr cs:[blit_argument1],ax
    mov    ax,word ptr [bp+arg_size_columns]
    mov    bx,word ptr [bp+arg_size_rows]
    cmp    ax,bx
    jne    tile_size_general
    cmp    ax,3
    jge    tile_size_general
    mov    word ptr cs:[blit_width],1
    mov    word ptr cs:[blit_height],1
    mov    cx,ax
    and    cx,2                         ; 0 or 2, both draw
    mov    word ptr cs:[blit_dispatch],cx

    ; Paragraphs in a tile: 8 for size 2, 0 for size 1.
    mov    cx,ax
    rcr    cx,1
    shl    cx,1
    rcl    cx,1
    shl    cx,1
    mov    word ptr cs:[blit_tile_paragraphs],cx

    ; 4 pixel pairs and 8 rows for each unit of the size.
    mov    cx,ax
    shl    cx,1
    shl    cx,1
    mov    word ptr cs:[blit_pairs_per_row],cx
    shl    cx,1
    mov    word ptr cs:[blit_row_count],cx
    neg    cx                           ; 320 - width in pixels
    add    cx,SCREEN_WIDTH
    mov    word ptr cs:[blit_row_gap],cx
    jmp    short tile_size_common

; A size that is not drawn: only the values are stored.
tile_size_general:
    mov    word ptr cs:[blit_dispatch],4
    mov    word ptr cs:[blit_tile_paragraphs],2
    mov    word ptr cs:[blit_pairs_per_row],4
    mov    word ptr cs:[blit_row_count],8
    mov    word ptr cs:[blit_row_gap],SCREEN_WIDTH-8
    mov    word ptr cs:[blit_width],ax
    mov    word ptr cs:[blit_height],bx
    mov    ax,1
    mov    bx,ax
tile_size_common:
    mov    word ptr cs:[blit_value1],ax
    mov    word ptr cs:[blit_value0],bx
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_graphics_tile_size_set endp

arg_shake_count      equ 06h

; [200A:120A] Shake the screen: show the page from another start address
; until two more vertical retraces have passed, then from its start again,
; count times.
;   void far screen_shake(int count);
; The address is 0140h. In the 256 colour mode it counts 4 bytes, so the
; picture stands 4 rows higher.
;
; ORIGINAL: a count of 0 shakes 65536 times.
_graphics_crtc_pulse proc far
    push   bp
    mov    bp,sp
    push   ax
    push   cx
    push   dx
    push   es
    mov    cx,word ptr [bp+arg_shake_count]

    ; DX = the status port, 3DAh when the index port is 3D4h.
    mov    ax,BIOS_DATA
    mov    es,ax
    mov    dx,word ptr es:[BIOS_CRTC_PORT]
    add    dl,6

; Wait for the start of a vertical retrace and for its end.
crtc_first_high:
    in     al,dx
    test   al,STATUS_RETRACE
    je     short crtc_first_high
crtc_first_low:
    in     al,dx
    test   al,STATUS_RETRACE
    jne    short crtc_first_low

    ; Start address 0140h, high byte in register 0Ch, low byte in 0Dh. DX =
    ; index port; the data port follows it.
    cli
    sub    dl,6
    mov    ah,1
    mov    al,CRTC_START_HIGH
    out    dx,al
    xchg   ah,al
    inc    dx
    out    dx,al
    xchg   ah,al
    dec    dx
    mov    ah,040h
    inc    al
    out    dx,al
    xchg   ah,al
    inc    dx
    out    dx,al
    xchg   ah,al
    sti
    add    dl,5                         ; from the data port to the status port

; Two more retraces.
crtc_second_high:
    in     al,dx
    test   al,STATUS_RETRACE
    je     short crtc_second_high
crtc_second_low:
    in     al,dx
    test   al,STATUS_RETRACE
    jne    short crtc_second_low
crtc_third_high:
    in     al,dx
    test   al,STATUS_RETRACE
    je     short crtc_third_high
crtc_third_low:
    in     al,dx
    test   al,STATUS_RETRACE
    jne    short crtc_third_low

    ; Start address 0, in the same way.
    cli
    sub    dl,6
    mov    ah,0
    mov    al,CRTC_START_HIGH
    out    dx,al
    xchg   ah,al
    inc    dx
    out    dx,al
    xchg   ah,al
    dec    dx
    mov    ah,0
    inc    al
    out    dx,al
    xchg   ah,al
    inc    dx
    out    dx,al
    xchg   ah,al
    sti
    add    dl,5                         ; to the status port
    loop   crtc_first_high
    pop    es
    pop    dx
    pop    cx
    pop    ax
    pop    bp
    retf
_graphics_crtc_pulse endp

arg_area_columns     equ 06h
arg_area_rows        equ 08h

; [200A:1285] The bytes that a rectangle takes in memory: 8 * columns *
; rows, for the copies between a page and memory.
;   unsigned far rectangle_size(int columns, unsigned rows);
; columns is limited to 1..40 and rows to 1..200, both as signed numbers.
_graphics_rectangle_size proc far
    push   bp
    mov    bp,sp
    push   cx
    push   dx
    mov    ax,word ptr [bp+arg_area_columns]
    cmp    ax,1
    jge    short rectangle_width_min
    mov    ax,1
rectangle_width_min:
    cmp    ax,SCREEN_COLUMNS
    jle    short rectangle_width_max
    mov    ax,SCREEN_COLUMNS
rectangle_width_max:
    mov    dx,word ptr [bp+arg_area_rows]
    cmp    dx,1
    jge    short rectangle_height_min
    mov    dx,1
rectangle_height_min:
    cmp    dx,SCREEN_HEIGHT
    jle    short rectangle_height_max
    mov    dx,SCREEN_HEIGHT
rectangle_height_max:
    mul    dx
    mov    cl,3
    shl    ax,cl
    pop    dx
    pop    cx
    pop    bp
    retf
_graphics_rectangle_size endp

    ; [200A:12BB] Two bytes that nothing reaches.
    ret
    retf

; [200A:12BD] The table _graphics_remap_generate works out. The zero byte
; behind it is where the entry at DS:5D32 leads.
_graphics_remap_table label byte
    rept   256
    db     0
    endm

graphics_entry_13bd label far
    db     0
row040_end label byte
ROW040_TEXT ends

end
