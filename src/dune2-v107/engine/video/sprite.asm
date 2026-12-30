; Sprites: raster_draw, which draws one sprite on a page, clipped to a
; screen window, with its many options, and small routines that find a
; sprite in a table and read its header.
;
; Resident segment 2738 (directory row 80), 000C..0895, and the data
; DS:6628..6631. One hand-written assembly source file; the names are
; assigned, not historical.
;
; Main data
;   a sprite             a header of 10 bytes (the header_ equates),
;                        16 colours if SPRITE_HAS_PALETTE is set, and the
;                        rows. A row is a string of bytes: a colour, or 0
;                        and a count of clear pixels. The rows are packed
;                        for resource_decode4 (decode.asm) unless
;                        SPRITE_NOT_PACKED is set.
;   sprite_scratch       where a packed sprite is unpacked before it is
;                        drawn; also used by the mouse (mousespr.asm)
;   the code segment     holds the dispatch tables and the few variables
;                        the pixel routines need while DS and ES are in
;                        other use
;
; How the routines relate
;   raster_draw reads its options, picks one routine of each kind from the
;   four dispatch tables by the flags, clips, and goes through the rows.
;   For each row it calls the skip routine for the source pixels left of
;   the window, the paint routine for the visible ones (it calls the pixel
;   routine once for each pixel that is not clear) and the rest routine
;   for the rest (v1.07; v1.0 had three tables and used the skip routine
;   for that too). All of them use the stack frame of raster_draw through
;   BP.
;   The program uses mirroring, remapping, wobble, the palettes and the
;   two placement flags. No call in it asks for DRAW_SCALED, DRAW_DITHER
;   or DRAW_PRIORITY, and nothing in it calls sprite_size,
;   sprite_scaled_width, sprite_scaled_height or raster_lookup_slots.
;
; Conventions: arguments as C passes them, the first at [bp+6]; the caller
; removes them. The far routines keep every register except the result in
; AX or DX:AX. The direction flag must be clear on entry; no routine here
; changes it.
;
; Build: tasm, 8086 instructions, without the option NOSMART.
_DATA segment word public 'DATA'
extrn _page_row_offsets:byte            ; far pointer to a table: the
                                        ; offset of each row in a page
extrn _screen_windows:byte              ; 16 byte window records
public _sprite_scratch,_sprite_scratch_segment
public _sprite_scratch_capacity
public _raster_lookup_a,_raster_lookup_b

; [DS:6628] The far pointer to the work area for packed sprites, offset
; and segment. Set by sprite_scratch_set.
_sprite_scratch label byte
    dw     0
_sprite_scratch_segment label byte
    dw     0
; [DS:662C] The size of the work area in bytes. No reader in the
; program: nothing checks a sprite against it. The routine of SETUP that
; makes sprites leaves one unpacked that is larger (src/setup/sprite.asm).
_sprite_scratch_capacity label byte
    dw     0
; [DS:662E] The segments of the priority page and of the cover page, set
; by raster_lookup_slots and read by wsaframe.asm. raster_draw uses its
; own copies in the code segment.
_raster_lookup_a label byte
    dw     0
_raster_lookup_b label byte
    dw     0
_DATA ends
DGROUP group _DATA
extrn _memory_normalize:far
extrn _resource_slot:far,_resource_slot_even:far,_resource_decode4:far

SCREEN_WIDTH          equ 320           ; bytes from one row to the next

; The flags argument of raster_draw; the names are those of gui.h.
DRAW_MIRROR           equ 0001h         ; left and right exchanged
DRAW_UPSIDE_DOWN      equ 0002h         ; rows drawn from the bottom up
DRAW_SCALED           equ 0004h         ; + scale x, scale y
DRAW_REMAP            equ 0100h         ; + far table, count
DRAW_WOBBLE           equ 0200h         ; copy pixels from the right
DRAW_OWN_PALETTE      equ 0400h         ; look colours up in a palette
DRAW_PRIORITY         equ 0800h         ; + priority
DRAW_DITHER           equ 1000h         ; + step for DRAW_WOBBLE
DRAW_PALETTE          equ 2000h         ; + far palette
DRAW_IN_WINDOW        equ 4000h         ; x, y from the window's corner
DRAW_CENTRED          equ 8000h         ; x, y are the sprite's middle

; The header of a sprite, 10 bytes.
header_flags          equ 0             ; word, the SPRITE_ bits
header_height         equ 2             ; byte
header_width          equ 3             ; word
header_height_copy    equ 5             ; byte: see sprsize.c
header_size           equ 6             ; word: bytes the sprite takes
header_decoded_size   equ 8             ; word: bytes of the unpacked rows

; Bits of header_flags, with the names of gui.h.
SPRITE_HAS_PALETTE    equ 1             ; 16 colours follow the header
SPRITE_NOT_PACKED     equ 2             ; the rows are stored as they are
SPRITE_COLOR_COUNT    equ 16

; Members of a window record, the type Window of gui.h.
window_rec_x          equ 0             ; in units of 8 pixels
window_rec_y          equ 2
window_rec_width      equ 4             ; in units of 8 pixels
window_rec_height     equ 6

FULL_SCALE            equ 0100h         ; scale of a sprite at its size
DITHER_ALL            equ 0100h         ; dither step: every pixel
PRIORITY_MASK         equ 07fh          ; bits used of the priority page
; v1.07: a second mask behind the first; bits 0..2 are left.
LAYER_MASK            equ 087h
; v1.07: only a return value now. It is not 0, so that raster_draw calls
; the rest routine, which finds the count in row_left.
ROW_REST              equ 0ffffh

RASTER_TEXT segment byte public 'CODE'
assume cs:RASTER_TEXT, ds:DGROUP
public _sprite_select
public _sprite_flags_get
public _sprite_size
public _sprite_scaled_width
public _sprite_scaled_height
public _raster_lookup_slots
public _raster_draw
public _sprite_scratch_set

; The three row tables are indexed by the low byte of the flags, which must
; be 0..7: DRAW_MIRROR, DRAW_UPSIDE_DOWN and DRAW_SCALED. Drawing upside
; down needs no routine of its own.

; [2738:000C] The routines that pass over source pixels.
raster_skip_dispatch:
    dw     offset skip_forward
    dw     offset skip_mirrored
    dw     offset skip_forward
    dw     offset skip_mirrored
    dw     offset skip_scaled
    dw     offset skip_scaled_mirrored
    dw     offset skip_scaled
    dw     offset skip_scaled_mirrored

; v1.07: a table of its own for the routines that pass over what is left
; of a source row. Only the entries of the scaled rows differ.
raster_rest_dispatch:
    dw     offset skip_forward
    dw     offset skip_mirrored
    dw     offset skip_forward
    dw     offset skip_mirrored
    dw     offset rest_scaled
    dw     offset rest_scaled_mirrored
    dw     offset rest_scaled
    dw     offset rest_scaled_mirrored

; [2738:001C] The routines that paint source pixels.
raster_draw_dispatch:
    dw     offset draw_forward
    dw     offset draw_mirrored
    dw     offset draw_forward
    dw     offset draw_mirrored
    dw     offset draw_scaled
    dw     offset draw_scaled_mirrored
    dw     offset draw_scaled
    dw     offset draw_scaled_mirrored

; [2738:002C] The routines that write one pixel, indexed by bits 8..11 of
; the flags: 1 DRAW_REMAP, 2 DRAW_WOBBLE, 4 DRAW_OWN_PALETTE,
; 8 DRAW_PRIORITY. Remap and wobble together mean something of their own:
; the pixel on the screen is remapped, whatever colour the sprite has.
; mapview.c draws shadows with it.
raster_pixel_dispatch:
    dw     offset pixel_plain           ; 0
    dw     offset pixel_remap           ; 1
    dw     offset pixel_wobble          ; 2
    dw     offset pixel_remap_under     ; 3
    dw     offset pixel_palette         ; 4
    dw     offset pixel_palette_remap   ; 5
    dw     offset pixel_palette_wobble  ; 6
    dw     offset pixel_remap_under     ; 7
    dw     offset pixel_priority        ; 8
    dw     offset pixel_priority_remap  ; 9
    dw     offset pixel_priority_wobble ; 10
    dw     offset pixel_priority_under  ; 11
    dw     offset pixel_priority_palette ; 12
    dw     offset pixel_priority_palette_remap ; 13
    dw     offset pixel_priority_palette_wobble ; 14
    dw     offset pixel_priority_under  ; 15

; [2738:004C] Offset of the current word in wobble_offsets. Each draw with
; DRAW_WOBBLE moves it on by one word, so the picture changes from one
; draw to the next.
wobble_index:
    dw     0
; [2738:004E] How many pixels to the right a wobbling pixel is copied from.
; v1.07: 1 to 5 pixels, odd distances too; v1.0 had 2,4,6,4,2,4,6,4.
wobble_offsets:
    dw     1,3,2,5,4,3,2,1

; [2738:005E] The word of wobble_offsets for this draw. The 1 is never
; used: a draw with DRAW_WOBBLE sets the word first.
; v1.07: 1 in the place of 5.
wobble_distance:
    db 001h,000h

; [2738:0060] How often a pixel wobbles: this is added to the fraction for
; each pixel, and the pixel wobbles when the sum reaches 256.
raster_dither_step:
    rept 2
        db 0
    endm

; [2738:0062] The fraction, 0 at the start of a draw.
raster_dither_fraction:
    rept 2
        db 0
    endm

; [2738:0064] The segment of the priority page (raster_lookup_slots).
priority_page_segment:
    rept 2
        db 0
    endm

; [2738:0066] The segment of the cover page (raster_lookup_slots).
cover_page_segment:
    rept 2
        db 0
    endm

; Arguments of sprite_select.
arg_select_table      equ 06h
arg_select_table_seg  equ 08h
arg_select_index      equ 0ah

; [2738:0068] Find a sprite in a table of sprites.
;   unsigned char far *far sprite_select(unsigned char far *table,
;       int index);
; v1.07: the table begins with a word, the number of sprites, and two words
; for each of them: its offset, counted from behind the first word of the
; table, and a number that is added to the segment, 0 in all files of the
; game. In v1.0 it was one word, the offset from the start of the table.
; The pointer is normalized, so that its offset is below 16.
; Returns a far pointer
; in DX:AX, or 0 if the segment of the table is 0, the index is not below
; the number or the offset is 0.
_sprite_select:
    push   bp
    mov    bp,sp
    push   cx
    push   ds
    push   si
    xor    dx,dx
    xor    ax,ax
    cmp    word ptr [bp+arg_select_table_seg],00h
    je     sprite_select_return
    push   ds
    push   si
    lds    si,Dword ptr [bp+arg_select_table]
    lodsw
    mov    cx,ax                        ; the number of sprites
    mov    ax,word ptr [bp+arg_select_index]

    ; Unsigned, so a negative index fails too.
    cmp    ax,cx
    jae    sprite_select_null

    ; SI = the offset word of this sprite.
    add    ax,ax
    add    ax,ax
    add    si,ax
    cmp    word ptr [si],00h
    jne    sprite_select_found
sprite_select_null:
    pop    si
    pop    ds
    xor    dx,dx
    xor    ax,ax
    jmp    short sprite_select_return
sprite_select_found:
    mov    dx,ds
    add    dx,word ptr [si+2]
    mov    ax,word ptr [si]
    add    ax,word ptr [bp+arg_select_table]
    add    ax,02h
    pop    si
    pop    ds                           ; DS as the caller had it
    push   dx
    push   ax
    call   far ptr _memory_normalize
    add    sp,04h
sprite_select_return:
    pop    si
    pop    ds
    pop    cx
    pop    bp
    retf

; Arguments of the four routines that read a sprite header.
arg_info_sprite       equ 06h
arg_info_sprite_seg   equ 08h
arg_info_scale        equ 0ah           ; 256 is full size

; [2738:00A2] The flags of a sprite (the SPRITE_ bits).
;   int far sprite_flags_get(void far *sprite);
; Returns 0 for a sprite whose segment is 0.
_sprite_flags_get:
    push   bp
    mov    bp,sp
    push   ds
    push   si
    xor    ax,ax
    cmp    word ptr [bp+arg_info_sprite_seg],00h
    je     sprite_flags_return
    lds    si,Dword ptr [bp+arg_info_sprite]
    lodsw
sprite_flags_return:
    pop    si
    pop    ds
    pop    bp
    retf

; [2738:00B7] The word at +6 of a sprite, its size in bytes. As a C
; routine: unsigned far sprite_size(void far *sprite). Returns 0 for a
; sprite whose segment is 0. Nothing in the program calls it.
_sprite_size:
    push   bp
    mov    bp,sp
    push   ds
    push   si
    xor    ax,ax
    cmp    word ptr [bp+arg_info_sprite_seg],00h
    je     sprite_size_return
    lds    si,Dword ptr [bp+arg_info_sprite]
    mov    ax,word ptr [si+header_size]
sprite_size_return:
    pop    si
    pop    ds
    pop    bp
    retf

; [2738:00CE] The width of a sprite in pixels when it is drawn with a
; scale: width * scale / 256, rounded down. As a C routine: unsigned far
; sprite_scaled_width(void far *sprite, unsigned scale). The pointer is
; not tested. Nothing in the program calls it.
_sprite_scaled_width:
    push   bp
    mov    bp,sp
    push   ds
    push   si
    push   dx
    mov    ax,word ptr [bp+arg_info_scale]
    lds    si,Dword ptr [bp+arg_info_sprite]
    mul    word ptr [si+header_width]

    ; AX = the middle two bytes of DX:AX, the product / 256.
    mov    al,ah
    mov    ah,dl
    pop    dx
    pop    si
    pop    ds
    pop    bp
    retf

; [2738:00E6] The same for the height, a byte in the header. As a C
; routine: unsigned far sprite_scaled_height(void far *sprite, unsigned
; scale). Nothing in the program calls it.
_sprite_scaled_height:
    push   bp
    mov    bp,sp
    push   ds
    push   si
    push   dx
    lds    si,Dword ptr [bp+arg_info_sprite]
    add    si,header_height
    xor    ax,ax
    lodsb
    mul    word ptr [bp+arg_info_scale]
    mov    al,ah
    mov    ah,dl
    pop    dx
    pop    si
    pop    ds
    pop    bp
    retf

; Arguments of raster_lookup_slots.
arg_lookup_priority   equ 06h
arg_lookup_cover      equ 08h

; [2738:0101] Choose the two pages DRAW_PRIORITY works with. As a C
; routine: void far raster_lookup_slots(int priority_page, int
; cover_page). Nothing in the program calls it.
;
; The priority page holds a number for each pixel of the screen, the cover
; page a picture. A pixel is drawn if the priority of the sprite is not
; below the number there; else it gets the colour of the cover page, so
; that what is on that page seems to stand in front of the sprite.
_raster_lookup_slots:
    push   bp
    mov    bp,sp
    push   ax
    push   dx
    mov    ax,word ptr [bp+arg_lookup_priority]
    push   ax
    call   far ptr _resource_slot
    pop    ax
    mov    word ptr cs:[priority_page_segment],dx
    mov    word ptr ds:[_raster_lookup_a],dx
    mov    ax,word ptr [bp+arg_lookup_cover]
    push   ax
    call   far ptr _resource_slot
    pop    ax
    mov    word ptr cs:[cover_page_segment],dx
    mov    word ptr ds:[_raster_lookup_b],dx
    pop    dx
    pop    ax
    pop    bp
    retf

; Arguments of raster_draw. x and y are changed on the way.
arg_draw_page         equ 06h
arg_draw_sprite       equ 08h
arg_draw_sprite_seg   equ 0ah
arg_draw_x            equ 0ch
arg_draw_y            equ 0eh
arg_draw_window       equ 10h
arg_draw_flags        equ 12h           ; what the flags announce follows
; Locals of raster_draw, words unless noted. The row and pixel routines
; use them too.
pixel_routine         equ -02h          ; the three routines picked by
skip_routine          equ -04h          ; the flags
; v1.07: a routine of its own for the rest of a row, so that each member
; from here on lies 2 further from BP.
rest_routine          equ -06h
draw_routine          equ -08h
window_top            equ -0ah          ; screen rows of the window: the
window_bottom         equ -0ch          ; first, and the one behind it
window_right          equ -0eh          ; width of the window in pixels
sprite_flags          equ -10h          ; header_flags
draw_height           equ -12h          ; screen rows still to draw
draw_width            equ -14h          ; screen pixels to draw in a row
full_width            equ -16h          ; the width before clipping
priority              equ -18h          ; byte
source_width          equ -1ah          ; pixels in a row of the sprite
row_left              equ -1ch          ; source pixels not read yet; only
                                        ; the scaled routines keep it
skip_left             equ -1eh          ; pixels to skip in front of the
skip_right            equ -20h          ; visible ones and behind them
row_start             equ -22h          ; page offset of the current row
remap_seg             equ -24h          ; far pointer: the remap table
remap_ptr             equ -26h
remap_count           equ -28h          ; how often a colour goes through
saved_count           equ -2ah          ; rows to skip; later a place
                                        ; for CX
scale_x               equ -30h
scale_y               equ -32h
y_whole               equ -33h          ; byte, the high half of y_accum:
                                        ; how often to draw a source row
y_accum               equ -34h          ; the sum of scale_y, 256 to a row
source_seg            equ -36h          ; far pointer: the start of the
source_off            equ -38h          ; current source row
line_step             equ -3ah          ; from one screen row to the next
palette_seg           equ -3ch          ; far pointer: 16 colours
palette_ptr           equ -3eh
caller_ds             equ -40h          ; DGROUP
x_fraction            equ -42h          ; what DX starts with in a row
                                        ; that is scaled and cut
; v1.07: new, the pixels cut off in front of a scaled row.
skip_screen           equ -44h

; [2738:0130] Draw a sprite on a page, clipped to a screen window.
;   void far raster_draw(int page, unsigned char far *sprite, int x,
;       int y, int window, int flags, ...);
;
;   x, y     pixels from the corner of the screen, or of the window with
;            DRAW_IN_WINDOW; the top left corner of the sprite, or its
;            middle with DRAW_CENTRED
;   window   an index of screen_windows
;   flags    the DRAW_ bits. Some announce arguments, which follow the
;            flags in this order:
;            DRAW_PALETTE   far pointer to 16 colours, used in place of
;                           those of the sprite
;            DRAW_REMAP     far pointer to a table of 256 colours, and how
;                           many times a colour goes through it; 0 turns
;                           the flag off
;            DRAW_DITHER    a step: of 256 pixels, how many wobble
;            DRAW_PRIORITY  the priority of the sprite
;            DRAW_SCALED    scale x and scale y, 256 is full size
;
; Colour 0 is clear. Nothing is drawn for a null sprite (its segment plus
; its offset is 0), nor when the scaled width or height is 0.
; DRAW_OWN_PALETTE is set here for a sprite that has a palette; a
; DRAW_PALETTE for a sprite without one has no effect.
;
; v1.07: when the window cuts off the side a scaled row starts at (the
; left, or the right for a mirrored sprite), the part of the first source
; pixel that lies outside is taken from the start fraction. v1.0 added it,
; and ignored it when the cut lay within the first source pixel, so that
; the row came out too far along.
_raster_draw:
    push   bp
    mov    bp,sp
    sub    sp,044h
    push   ax
    push   bx
    push   cx
    push   dx
    push   ds
    push   es
    push   di
    push   si
    les    di,Dword ptr [bp+arg_draw_sprite]
    mov    ax,es
    add    ax,di
    jne    draw_begin
    jmp    near ptr draw_exit

draw_begin:
    ; A sprite with colours of its own always has them looked up.
    mov    word ptr [bp+caller_ds],ds
    test   byte ptr es:[di],SPRITE_HAS_PALETTE
    je     take_palette
    or     word ptr [bp+arg_draw_flags],DRAW_OWN_PALETTE

take_palette:
    ; Fetch the optional arguments, in the order of the flags above.
    ; [bp+di+arg_draw_flags] is the next optional argument from here on.
    mov    di,02h
    test   word ptr [bp+arg_draw_flags],DRAW_PALETTE
    je     take_remap
    les    ax,Dword ptr [bp+di+arg_draw_flags]
    mov    word ptr [bp+palette_ptr],ax
    mov    word ptr [bp+palette_seg],es
    add    di,04h

take_remap:
    ; The remap table and how often to use it.
    test   word ptr [bp+arg_draw_flags],DRAW_REMAP
    je     take_wobble
    les    ax,Dword ptr [bp+di+arg_draw_flags]
    mov    word ptr [bp+remap_ptr],ax
    mov    word ptr [bp+remap_seg],es
    mov    ax,word ptr [bp+di+arg_draw_flags+4]
    or     ax,ax
    jne    have_remap_count
    and    word ptr [bp+arg_draw_flags],NOT DRAW_REMAP

have_remap_count:
    mov    word ptr [bp+remap_count],ax
    add    di,06h

take_wobble:
    test   word ptr [bp+arg_draw_flags],DRAW_WOBBLE
    je     take_dither

    ; Go to the next of the eight distances.
    inc    word ptr cs:[wobble_index]
    inc    word ptr cs:[wobble_index]
    and    word ptr cs:[wobble_index],0fh
    mov    bx,offset wobble_offsets
    add    bx,word ptr cs:[wobble_index]
    mov    ax,word ptr cs:[bx]
    mov    word ptr cs:[wobble_distance],ax

    ; Every pixel wobbles, unless DRAW_DITHER gives another step.
    mov    word ptr cs:[raster_dither_fraction],00h
    mov    word ptr cs:[raster_dither_step],DITHER_ALL

take_dither:
    test   word ptr [bp+arg_draw_flags],DRAW_DITHER
    je     take_priority
    mov    ax,word ptr [bp+di+arg_draw_flags]
    mov    word ptr cs:[raster_dither_step],ax
    add    di,02h

take_priority:
    ; The priority and the two scales.
    test   word ptr [bp+arg_draw_flags],DRAW_PRIORITY
    je     take_scale
    mov    ax,word ptr [bp+di+arg_draw_flags]
    mov    byte ptr [bp+priority],al
    add    di,02h

take_scale:
    test   word ptr [bp+arg_draw_flags],DRAW_SCALED
    je     no_scale
    les    ax,Dword ptr [bp+di+arg_draw_flags]
    mov    word ptr [bp+scale_x],ax
    mov    word ptr [bp+scale_y],es
    add    di,04h
    jmp    short pick_routines

no_scale:
    ; Unscaled rows go through y_accum too, one row at a time.
    mov    word ptr [bp+scale_y],FULL_SCALE

pick_routines:
    ; Pick the four routines.
    mov    word ptr [bp+y_accum],00h
    xor    bx,bx
    mov    bl,byte ptr [bp+arg_draw_flags]
    shl    bl,1
    mov    ax,word ptr cs:[bx+raster_skip_dispatch]
    mov    word ptr [bp+skip_routine],ax
    mov    ax,word ptr cs:[bx+raster_rest_dispatch]
    mov    word ptr [bp+rest_routine],ax
    mov    ax,word ptr cs:[bx+raster_draw_dispatch]
    mov    word ptr [bp+draw_routine],ax
    mov    bl,byte ptr [bp+arg_draw_flags+1]
    and    bl,0fh
    shl    bl,1
    mov    ax,word ptr cs:[bx+raster_pixel_dispatch]
    mov    word ptr [bp+pixel_routine],ax

    ; ES:DI = the page, SI = the window record.
    push   word ptr [bp+arg_draw_page]
    call   far ptr _resource_slot_even
    pop    ax
    mov    es,dx
    xor    di,di
    mov    si,offset DGROUP:_screen_windows
    mov    cl,04h
    mov    ax,word ptr [bp+arg_draw_window]
    shl    ax,cl
    add    si,ax

    ; DI moves to the left edge of the window; x counts from there from now
    ; on. y stays, or becomes, a row of the screen.
    mov    cl,03h
    mov    ax,word ptr [si+window_rec_x]
    shl    ax,cl
    add    di,ax
    test   word ptr [bp+arg_draw_flags],DRAW_IN_WINDOW
    jne    window_size
    sub    word ptr [bp+arg_draw_x],ax

window_size:
    mov    ax,word ptr [si+window_rec_width]
    shl    ax,cl
    mov    word ptr [bp+window_right],ax
    mov    ax,word ptr [si+window_rec_y]
    mov    word ptr [bp+window_top],ax
    test   word ptr [bp+arg_draw_flags],DRAW_IN_WINDOW
    je     read_header
    add    word ptr [bp+arg_draw_y],ax

read_header:
    add    ax,word ptr [si+window_rec_height]
    mov    word ptr [bp+window_bottom],ax

    ; The header. AX = the height, scaled if asked for.
    lds    si,Dword ptr [bp+arg_draw_sprite]
    lodsw
    mov    word ptr [bp+sprite_flags],ax
    xor    ax,ax
    lodsb
    test   word ptr [bp+arg_draw_flags],DRAW_SCALED
    je     center_y
    mul    word ptr [bp+scale_y]
    mov    al,ah
    mov    ah,dl
    or     ax,ax
    jne    center_y
    jmp    near ptr draw_exit

center_y:
    test   word ptr [bp+arg_draw_flags],DRAW_CENTRED
    je     have_height
    mov    dx,ax
    shr    dx,1
    sub    word ptr [bp+arg_draw_y],dx

have_height:
    mov    word ptr [bp+draw_height],ax

    ; The same for the width.
    lodsw
    mov    word ptr [bp+source_width],ax
    test   word ptr [bp+arg_draw_flags],DRAW_SCALED
    je     center_x
    mul    word ptr [bp+scale_x]
    mov    al,ah
    mov    ah,dl
    or     ax,ax
    jne    center_x
    jmp    near ptr draw_exit

center_x:
    test   word ptr [bp+arg_draw_flags],DRAW_CENTRED
    je     have_width
    mov    dx,ax
    shr    dx,1
    sub    word ptr [bp+arg_draw_x],dx

have_width:
    mov    word ptr [bp+draw_width],ax
    mov    word ptr [bp+full_width],ax

    ; BX = the size of the unpacked rows.
    add    si,header_decoded_size-header_height_copy
    lodsw
    mov    bx,ax

    ; Use the palette of the sprite if none was passed.
    test   word ptr [bp+sprite_flags],SPRITE_HAS_PALETTE
    je     skip_palette
    test   word ptr [bp+arg_draw_flags],DRAW_PALETTE
    jne    skip_palette
    mov    word ptr [bp+palette_ptr],si
    mov    word ptr [bp+palette_seg],ds

skip_palette:
    test   word ptr [bp+arg_draw_flags],DRAW_OWN_PALETTE
    je     check_packed
    add    si,SPRITE_COLOR_COUNT

check_packed:
    ; Unpack the rows to the scratch area. DS is DGROUP for the call.
    test   word ptr [bp+sprite_flags],SPRITE_NOT_PACKED
    jne    clip_top
    push   es
    push   di
    push   bx                           ; the size, last argument of the call
    mov    bx,ds                        ; BX:SI = the packed rows
    mov    ds,word ptr [bp+caller_ds]
    les    di,Dword ptr ds:[_sprite_scratch]
    push   es
    push   di
    push   bx
    push   si
    call   far ptr _resource_decode4    ; (source, target, size)
    add    sp,0ah
    lds    si,Dword ptr ds:[_sprite_scratch]
    pop    di
    pop    es

clip_top:
    ; Rows in front of the window. AX = the distance of the first row that
    ; is drawn from the edge it starts at: the top, or the bottom for a
    ; sprite that is upside down. Negative if rows lie outside.
    test   word ptr [bp+arg_draw_flags],DRAW_UPSIDE_DOWN
    jne    clip_top_flipped
    mov    ax,word ptr [bp+arg_draw_y]
    sub    ax,word ptr [bp+window_top]
    jmp    short clip_top_check

clip_top_flipped:
    mov    ax,word ptr [bp+window_bottom]
    sub    ax,word ptr [bp+arg_draw_y]
    sub    ax,word ptr [bp+draw_height]

clip_top_check:
    jns    clip_bottom
    add    word ptr [bp+draw_height],ax
    jg     skip_rows
    jmp    near ptr draw_exit

skip_rows:
    ; Read over source rows until that many screen rows are used up.
    neg    ax
    mov    word ptr [bp+saved_count],ax

skip_next_row:
    mov    word ptr [bp+x_fraction],00h
    mov    word ptr [bp+source_off],si
    mov    word ptr [bp+source_seg],ds
    mov    cx,word ptr [bp+source_width]
    mov    word ptr [bp+row_left],cx
    xor    dx,dx
    call   word ptr [bp+rest_routine]

    ; After the addition the high byte of y_accum is the number of screen
    ; rows this source row makes; at 0 the row is scaled away.
    mov    ax,word ptr [bp+scale_y]
    add    word ptr [bp+y_accum],ax
    test   word ptr [bp+y_accum],0ff00h
    je     skip_next_row
    xor    ax,ax
    xchg   byte ptr [bp+y_whole],al
    sub    word ptr [bp+saved_count],ax
    jg     skip_next_row
    jns    skip_done

    ; This source row reaches into the window: go back to its start, and
    ; keep in y_whole how many of its screen rows are left.
    lds    si,Dword ptr [bp+source_off]
    xor    al,al
    neg    word ptr [bp+saved_count]
    mov    ah,byte ptr [bp+saved_count]
    add    word ptr [bp+y_accum],ax

skip_done:
    test   word ptr [bp+arg_draw_flags],DRAW_UPSIDE_DOWN
    jne    clip_bottom
    mov    ax,word ptr [bp+window_top]
    mov    word ptr [bp+arg_draw_y],ax

clip_bottom:
    ; Rows behind the window. AX = the rows from the first visible one to
    ; the edge at the other end.
    test   word ptr [bp+arg_draw_flags],DRAW_UPSIDE_DOWN
    jne    clip_bottom_flipped
    mov    ax,word ptr [bp+window_bottom]
    sub    ax,word ptr [bp+arg_draw_y]
    jmp    short clip_bottom_check

clip_bottom_flipped:
    mov    ax,word ptr [bp+arg_draw_y]
    add    ax,word ptr [bp+draw_height]
    sub    ax,word ptr [bp+window_top]

clip_bottom_check:
    js     clipped_out
    je     clipped_out
    cmp    ax,word ptr [bp+draw_height]
    jae    clip_left
    mov    word ptr [bp+draw_height],ax
    test   word ptr [bp+arg_draw_flags],DRAW_UPSIDE_DOWN
    je     clip_left

    ; Upside down, the last row to be drawn is the top one.
    mov    ax,word ptr [bp+window_top]
    mov    word ptr [bp+arg_draw_y],ax

clip_left:
    ; Columns left of the window.
    mov    word ptr [bp+skip_left],00h
    mov    ax,word ptr [bp+arg_draw_x]
    or     ax,ax
    jns    clip_right
    add    word ptr [bp+draw_width],ax
    neg    ax
    mov    word ptr [bp+skip_left],ax
    cmp    ax,word ptr [bp+full_width]
    jae    clipped_out
    xor    ax,ax
    mov    word ptr [bp+arg_draw_x],ax

clip_right:
    ; Columns right of the window.
    mov    word ptr [bp+skip_right],00h
    mov    ax,word ptr [bp+window_right]
    sub    ax,word ptr [bp+arg_draw_x]
    js     clipped_out
    je     clipped_out
    cmp    ax,word ptr [bp+draw_width]
    jae    find_screen_row
    mov    word ptr [bp+draw_width],ax
    mov    ax,word ptr [bp+full_width]
    sub    ax,word ptr [bp+skip_left]
    sub    ax,word ptr [bp+draw_width]
    mov    word ptr [bp+skip_right],ax
    jmp    short find_screen_row

clipped_out:
    jmp    near ptr draw_exit

find_screen_row:
    ; DI = where the first row starts: at the top going down, or at the
    ; bottom going up.
    mov    word ptr [bp+line_step],SCREEN_WIDTH
    push   si
    push   ds
    mov    ds,word ptr [bp+caller_ds]
    mov    bx,word ptr [bp+arg_draw_y]
    test   word ptr [bp+arg_draw_flags],DRAW_UPSIDE_DOWN
    je     screen_row
    neg    word ptr [bp+line_step]
    add    bx,word ptr [bp+draw_height]
    dec    bx

screen_row:
    shl    bx,1
    lds    si,Dword ptr ds:[_page_row_offsets]
    mov    ax,word ptr [bx+si]
    pop    ds
    pop    si
    add    ax,word ptr [bp+arg_draw_x]
    add    di,ax
    mov    word ptr [bp+row_start],di

    ; Mirrored, a row starts at its right end and what is cut off changes
    ; sides.
    test   word ptr [bp+arg_draw_flags],DRAW_MIRROR
    je     scale_skip
    mov    ax,word ptr [bp+skip_left]
    xchg   word ptr [bp+skip_right],ax
    mov    word ptr [bp+skip_left],ax
    mov    ax,word ptr [bp+draw_width]
    dec    ax
    add    di,ax
    add    word ptr [bp+row_start],ax

scale_skip:
    test   word ptr [bp+arg_draw_flags],DRAW_SCALED
    je     first_row

    ; The rest routine leaves out the rest of a scaled row by itself.
    ; Turn skip_left into source pixels: DX:AX = skip_left * 256,
    ; divided by the scale. The remainder is the part of the first source
    ; pixel that lies outside.
    ; v1.07: the row starts with minus the remainder; v1.0 added it.
    mov    word ptr [bp+skip_right],00h
    xor    dx,dx
    mov    ax,word ptr [bp+skip_left]
    mov    word ptr [bp+skip_screen],ax
    xchg   dl,ah
    xchg   ah,al
    div    word ptr [bp+scale_x]
    mov    word ptr [bp+skip_left],ax
    neg    dx
    mov    word ptr [bp+x_fraction],dx

first_row:
    ; Part of a source row may be left from the clipping at the top.
    test   word ptr [bp+y_accum],0ff00h
    je     next_source_row
    jmp    short draw_row

next_source_row:
    ; Go on until a source row makes at least one screen row.
    xor    dx,dx
    mov    ax,word ptr [bp+scale_y]
    add    word ptr [bp+y_accum],ax
    test   word ptr [bp+y_accum],0ff00h
    jne    save_source
    mov    cx,word ptr [bp+source_width]
    mov    word ptr [bp+row_left],cx
    call   word ptr [bp+rest_routine]   ; scaled away: read over it
    jmp    short next_source_row

save_source:
    ; A row may have to be drawn again.
    mov    word ptr [bp+source_off],si
    mov    word ptr [bp+source_seg],ds

draw_row:
    ; One screen row. The skip and paint routines take a count in CX and
    ; return 0, or minus the pixels they went too far within a clear run.
    mov    ax,word ptr [bp+source_width]
    mov    word ptr [bp+row_left],ax
    xor    dx,dx
    xor    ax,ax
    ; v1.07: also called with 0, as it gives a scaled row its start.
    mov    cx,word ptr [bp+skip_left]
    call   word ptr [bp+skip_routine]
    cmp    word ptr [bp+row_left],00h
    je     row_done
    add    cx,word ptr [bp+draw_width]
    jle    draw_rest
    call   word ptr [bp+draw_routine]

draw_rest:
    add    cx,word ptr [bp+skip_right]
    jcxz   row_done
    call   word ptr [bp+rest_routine]

row_done:
    ; Next screen row; the same source row again while y_whole says so.
    mov    ax,word ptr [bp+line_step]
    add    word ptr [bp+row_start],ax
    mov    di,word ptr [bp+row_start]
    dec    word ptr [bp+draw_height]
    je     draw_exit
    dec    byte ptr [bp+y_whole]
    je     next_source_row
    lds    si,Dword ptr [bp+source_off]
    jmp    short draw_row

draw_exit:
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

; The row routines. All take CX = a number of pixels, DS:SI = the source
; bytes, ES:DI = the screen, BP = the frame of raster_draw, and leave SI
; behind what they read. AX and BX are lost.
;
; [2738:04D8] Pass over CX source pixels. DI stays, but a clear run that
; goes on behind them moves it by the rest. Returns CX = 0, or minus that
; rest.
skip_forward:
    push   es
    mov    bx,ds
    mov    es,bx
    xchg   si,di
    jcxz   skip_forward_done            ; v1.07: 0 pixels are allowed

skip_forward_scan:
    ; Look for the next 0, each byte before it is one pixel.
    xor    ax,ax
    repne  scasb
    je     skip_forward_run
    jcxz   skip_forward_done

skip_forward_run:
    ; The byte behind the 0 is the length of the run; the 0 itself is not a
    ; pixel, so its count is given back.
    mov    al,byte ptr es:[di]
    inc    di
    inc    cx
    sub    cx,ax
    jg     skip_forward_scan

skip_forward_done:
    mov    ds,bx
    xchg   si,di
    pop    es
    sub    di,cx
    ret

; [2738:04F8] Paint CX pixels to the right. AH must be 0. Returns CX = 0,
; or minus the pixels of a clear run that lie behind them.
draw_forward:
    lodsb
    or     al,al
    je     draw_forward_run
    call   word ptr [bp+pixel_routine]
    inc    di
    loop   draw_forward
    jmp    short draw_forward_done

draw_forward_run:
    lodsb
    add    di,ax
    sub    cx,ax
    jg     draw_forward

draw_forward_done:
    ret

; [2738:050D] skip_forward for a mirrored sprite: DI moves to the left.
skip_mirrored:
    push   es
    mov    ax,ds
    mov    es,ax
    xchg   si,di
    jcxz   skip_mirrored_done           ; v1.07: 0 pixels are allowed

skip_mirrored_scan:
    xor    ax,ax
    repne  scasb
    je     skip_mirrored_run
    jcxz   skip_mirrored_done

skip_mirrored_run:
    mov    al,byte ptr es:[di]
    inc    di
    inc    cx
    sub    cx,ax
    jg     skip_mirrored_scan

skip_mirrored_done:
    mov    ax,es
    mov    ds,ax
    xchg   si,di
    pop    es
    add    di,cx
    ret

; [2738:052F] draw_forward for a mirrored sprite: it paints to the left.
draw_mirrored:
    xor    ah,ah

draw_mirrored_loop:
    lodsb
    or     al,al
    je     draw_mirrored_run
    call   word ptr [bp+pixel_routine]
    dec    di
    loop   draw_mirrored_loop
    jmp    short draw_mirrored_done

draw_mirrored_run:
    lodsb
    sub    di,ax
    sub    cx,ax
    jg     draw_mirrored_loop

draw_mirrored_done:
    ret

; The pixel routines. All take AL = a colour of the sprite, not 0,
; ES:DI = the place on the screen and BP = the frame of raster_draw, and
; keep every register except AL and BX.
; Those with a priority use the byte at DI in the priority page and in the
; cover page.
;
; [2738:0546] Write the colour as it is.
pixel_plain:
    mov    byte ptr es:[di],al
    ret

; [2738:054A] Send the colour through the remap table, remap_count times.
pixel_remap:
    push   ds
    mov    word ptr [bp+saved_count],cx
    lds    bx,Dword ptr [bp+remap_ptr]
    mov    cx,word ptr [bp+remap_count]

pixel_remap_loop:
    xlat
    loop   pixel_remap_loop
    mov    byte ptr es:[di],al
    mov    cx,word ptr [bp+saved_count]
    pop    ds
    ret

; [2738:055F] Write the colour, or copy the screen pixel wobble_distance
; to the right when the fraction reaches 256.
pixel_wobble:
    mov    bx,word ptr cs:[raster_dither_fraction]
    add    bx,word ptr cs:[raster_dither_step]
    or     bh,bh
    jne    pixel_wobble_shift
    mov    word ptr cs:[raster_dither_fraction],bx
    mov    byte ptr es:[di],al
    ret

pixel_wobble_shift:
    xor    bh,bh
    mov    word ptr cs:[raster_dither_fraction],bx
    add    di,word ptr cs:[wobble_distance]
    mov    al,byte ptr es:[di]
    sub    di,word ptr cs:[wobble_distance]
    mov    byte ptr es:[di],al
    ret

; [2738:058E] Send the colour that is on the screen through the remap
; table. The colour of the sprite is not used.
pixel_remap_under:
    push   ds
    mov    word ptr [bp+saved_count],cx
    lds    bx,Dword ptr [bp+remap_ptr]
    mov    cx,word ptr [bp+remap_count]
    mov    al,byte ptr es:[di]

pixel_remap_under_loop:
    xlat
    loop   pixel_remap_under_loop
    mov    byte ptr es:[di],al
    mov    cx,word ptr [bp+saved_count]
    pop    ds
    ret

; [2738:05A6] Take the colour from the palette.
pixel_palette:
    push   ds
    lds    bx,Dword ptr [bp+palette_ptr]
    xlat
    mov    byte ptr es:[di],al
    pop    ds
    ret

; [2738:05B0] pixel_wobble with the colour taken from the palette.
pixel_palette_wobble:
    mov    bx,word ptr cs:[raster_dither_fraction]
    add    bx,word ptr cs:[raster_dither_step]
    or     bh,bh
    jne    pixel_palette_wobble_shift
    mov    word ptr cs:[raster_dither_fraction],bx
    push   ds
    lds    bx,Dword ptr [bp+palette_ptr]
    xlat
    mov    byte ptr es:[di],al
    pop    ds
    ret

pixel_palette_wobble_shift:
    xor    bh,bh
    mov    word ptr cs:[raster_dither_fraction],bx
    add    di,word ptr cs:[wobble_distance]
    mov    al,byte ptr es:[di]
    sub    di,word ptr cs:[wobble_distance]
    mov    byte ptr es:[di],al
    ret

; [2738:05E5] Take the colour from the palette, then remap it.
pixel_palette_remap:
    push   ds
    push   cx
    lds    bx,Dword ptr [bp+palette_ptr]
    xlat
    lds    bx,Dword ptr [bp+remap_ptr]
    mov    cx,word ptr [bp+remap_count]

pixel_palette_remap_loop:
    xlat
    loop   pixel_palette_remap_loop
    mov    byte ptr es:[di],al
    pop    cx
    pop    ds
    ret

; [2738:05FA] Write the colour, or the pixel of the cover page where the
; priority of the sprite is below the number on the priority page.
pixel_priority:
    push   ds
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_priority_store
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]

pixel_priority_store:
    mov    byte ptr es:[di],al
    pop    ds
    ret

; [2738:0616] pixel_remap with priority. A pixel of the cover page is not
; remapped.
pixel_priority_remap:
    push   ds
    mov    word ptr [bp+saved_count],cx
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_priority_remap_front
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]
    jmp    short pixel_priority_remap_store

pixel_priority_remap_front:
    lds    bx,Dword ptr [bp+remap_ptr]
    mov    cx,word ptr [bp+remap_count]

pixel_priority_remap_loop:
    xlat
    loop   pixel_priority_remap_loop

pixel_priority_remap_store:
    mov    byte ptr es:[di],al
    mov    cx,word ptr [bp+saved_count]
    pop    ds
    ret

; [2738:0643] pixel_wobble with priority.
;
; DEFECT: for a pixel that is covered BX goes to the fraction although it
; was not loaded from there; its low byte is the number from the priority
; page (original-defects-notes.txt).
pixel_priority_wobble:
    push   ds
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_priority_wobble_front
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]
    jmp    short pixel_priority_wobble_store

pixel_priority_wobble_front:
    mov    bx,word ptr cs:[raster_dither_fraction]
    add    bx,word ptr cs:[raster_dither_step]
    or     bh,bh
    je     pixel_priority_wobble_store
    xor    bh,bh
    add    di,word ptr cs:[wobble_distance]
    mov    al,byte ptr es:[di]
    sub    di,word ptr cs:[wobble_distance]

pixel_priority_wobble_store:
    mov    word ptr cs:[raster_dither_fraction],bx
    mov    byte ptr es:[di],al
    pop    ds
    ret

; [2738:0683] pixel_remap_under with priority.
pixel_priority_under:
    push   ds
    mov    word ptr [bp+saved_count],cx
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_priority_under_front
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]
    jmp    short pixel_priority_under_store

pixel_priority_under_front:
    lds    bx,Dword ptr [bp+remap_ptr]
    mov    cx,word ptr [bp+remap_count]
    mov    al,byte ptr es:[di]

pixel_priority_under_loop:
    xlat
    loop   pixel_priority_under_loop

pixel_priority_under_store:
    mov    byte ptr es:[di],al
    mov    cx,word ptr [bp+saved_count]
    pop    ds
    ret

; [2738:06B3] pixel_palette with priority. A pixel of the cover page does
; not go through the palette.
pixel_priority_palette:
    push   ds
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_priority_palette_front
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]
    jmp    short pixel_priority_palette_store

pixel_priority_palette_front:
    lds    bx,Dword ptr [bp+palette_ptr]
    xlat

pixel_priority_palette_store:
    mov    byte ptr es:[di],al
    pop    ds
    ret

; [2738:06D5] pixel_palette_wobble with priority.
;
; DEFECT: for a pixel that is covered BX goes to the fraction although it
; was not loaded from there, as in pixel_priority_wobble
; (original-defects-notes.txt).
pixel_priority_palette_wobble:
    push   ds
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_pri_palette_wobble_front
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]
    mov    word ptr cs:[raster_dither_fraction],bx
    mov    byte ptr es:[di],al
    pop    ds
    ret

pixel_pri_palette_wobble_front:
    mov    bx,word ptr cs:[raster_dither_fraction]
    add    bx,word ptr cs:[raster_dither_step]
    or     bh,bh
    je     pixel_pri_palette_wobble_still
    xor    bh,bh
    add    di,word ptr cs:[wobble_distance]
    mov    al,byte ptr es:[di]
    sub    di,word ptr cs:[wobble_distance]
    mov    word ptr cs:[raster_dither_fraction],bx
    mov    byte ptr es:[di],al
    pop    ds
    ret

pixel_pri_palette_wobble_still:
    mov    word ptr cs:[raster_dither_fraction],bx
    lds    bx,Dword ptr [bp+palette_ptr]
    xlat
    mov    byte ptr es:[di],al
    pop    ds
    ret

; [2738:072B] pixel_palette_remap with priority.
pixel_priority_palette_remap:
    push   ds
    mov    ds,word ptr cs:[priority_page_segment]
    mov    bl,byte ptr [di]
    and    bl,PRIORITY_MASK
    and    bl,LAYER_MASK
    cmp    byte ptr [bp+priority],bl
    jge    pixel_pri_palette_remap_front
    mov    ds,word ptr cs:[cover_page_segment]
    mov    al,byte ptr [di]
    jmp    short pixel_pri_palette_remap_store

pixel_pri_palette_remap_front:
    push   cx
    lds    bx,Dword ptr [bp+palette_ptr]
    xlat
    lds    bx,Dword ptr [bp+remap_ptr]
    mov    cx,word ptr [bp+remap_count]

pixel_pri_palette_remap_loop:
    xlat
    loop   pixel_pri_palette_remap_loop
    pop    cx

pixel_pri_palette_remap_store:
    mov    byte ptr es:[di],al
    pop    ds
    ret

; The row routines for a scaled sprite. DX is 256 times the screen pixels
; that the source pixels read so far make and that are not painted yet: DH
; is whole pixels, DL the fraction. row_left counts the source pixels that
; are left in the row.
;
; [2738:0758] Pass over CX source pixels in front of the window. DI moves
; only by what a clear run goes on behind them, in screen pixels. Returns
; CX = 0, or minus those screen pixels, and in DX what the row starts with.
; v1.07: the rest of the row has a routine of its own, rest_scaled.
;
; DEFECT: when a clear run that begins outside the window ends exactly at
; its other edge and the source row is not at its end, CX is 0 in
; raster_draw, the rest is not passed over and the next source row starts
; at a wrong place. v1.07: a run that goes on behind that edge is passed
; over rightly now; in v1.0 it had a wrong count.
skip_scaled:
    sub    word ptr [bp+row_left],cx
    push   es
    mov    bx,ds
    mov    es,bx
    xchg   si,di
    jcxz   skip_scaled_start            ; v1.07: 0 pixels are allowed

skip_scaled_scan:
    xor    ax,ax
    repne  scasb
    je     skip_scaled_run

skip_scaled_start:
    mov    dx,word ptr [bp+x_fraction]
    jmp    short skip_scaled_restore

skip_scaled_run:
    mov    al,byte ptr es:[di]
    inc    di
    inc    cx
    sub    cx,ax
    jg     skip_scaled_scan
    je     skip_scaled_start

    ; The run goes on behind the CX pixels: -CX source pixels. DX:AX = the
    ; screen pixels from the start of the row to its end, times 256.
    ; v1.07: worked out from the start of the row and not from the edge of
    ; the window, and skip_screen is taken off below.
    add    word ptr [bp+row_left],cx
    xor    dx,dx
    mov    ax,cx
    neg    ax
    add    ax,word ptr [bp+skip_left]
    mul    word ptr [bp+scale_x]

    ; AX = the whole screen pixels, DL = the fraction. SI and DI are still
    ; exchanged, so SI is the place on the screen.
    xchg   dl,al
    xchg   al,ah
    sub    ax,word ptr [bp+skip_screen]
    add    si,ax
    xor    dh,dh
    mov    cx,ax
    neg    cx

skip_scaled_restore:
    mov    ds,bx
    xchg   si,di
    pop    es
    ret

; v1.07: new. Pass over the row_left source pixels that are left of a
; scaled row. DI stays. AX, BX and CX are lost.
rest_scaled:
    mov    cx,word ptr [bp+row_left]
    or     cx,cx
    je     rest_scaled_done
    push   es
    mov    bx,ds
    mov    es,bx
    xchg   si,di

rest_scaled_scan:
    xor    ax,ax
    repne  scasb
    je     rest_scaled_run
    jmp    short rest_scaled_restore

rest_scaled_run:
    mov    al,byte ptr es:[di]
    inc    di
    inc    cx
    sub    cx,ax
    jg     rest_scaled_scan

rest_scaled_restore:
    mov    ds,bx
    xchg   si,di
    pop    es

rest_scaled_done:
    ret

; [2738:07A4] Paint CX screen pixels to the right, reading source pixels
; as they are needed. Returns CX = ROW_REST, so that the rest routine
; passes over the rest of the source row.
draw_scaled:
    xor    ah,ah

draw_scaled_loop:
    ; Paint the current colour while whole pixels are due, else read the
    ; next source pixel. v1.07: DX can be negative at the start of a row.
    or     dh,dh
    js     draw_scaled_read
    jne    draw_scaled_emit

draw_scaled_read:
    lodsb
    dec    word ptr [bp+row_left]
    or     al,al
    je     draw_scaled_run
    add    dx,word ptr [bp+scale_x]
    jmp    short draw_scaled_loop

draw_scaled_emit:
    push   ax
    call   word ptr [bp+pixel_routine]
    pop    ax
    inc    di
    dec    dh
    loop   draw_scaled_loop
    jmp    short draw_scaled_done

draw_scaled_run:
    ; A clear run of AX source pixels: move DI by its width on the screen.
    ; The 0 was counted in row_left and is given back.
    ; v1.07: no carry is added to DX behind the addition of BX, which can be
    ; negative now.
    xor    ah,ah
    lodsb
    inc    word ptr [bp+row_left]
    sub    word ptr [bp+row_left],ax
    mov    bx,dx
    mul    word ptr [bp+scale_x]
    add    ax,bx
    xchg   dl,al
    xchg   al,ah
    add    di,ax
    sub    cx,ax
    xor    ax,ax
    xor    dh,dh
    or     cx,cx
    jg     draw_scaled_loop

draw_scaled_done:
    mov    cx,ROW_REST
    ret

; [2738:07EA] skip_scaled for a mirrored sprite: DI moves to the left.
skip_scaled_mirrored:
    sub    word ptr [bp+row_left],cx
    push   es
    mov    bx,ds
    mov    es,bx
    xchg   si,di
    jcxz   skip_scaled_mirrored_start   ; v1.07: 0 pixels are allowed

skip_scaled_mirrored_scan:
    xor    ax,ax
    repne  scasb
    je     skip_scaled_mirrored_run

skip_scaled_mirrored_start:
    mov    dx,word ptr [bp+x_fraction]
    jmp    short skip_scaled_mirrored_restore

skip_scaled_mirrored_run:
    mov    al,byte ptr es:[di]
    inc    di
    inc    cx
    sub    cx,ax
    jg     skip_scaled_mirrored_scan
    je     skip_scaled_mirrored_start
    add    word ptr [bp+row_left],cx
    xor    dx,dx
    mov    ax,cx
    neg    ax
    add    ax,word ptr [bp+skip_left]
    mul    word ptr [bp+scale_x]
    xchg   dl,al
    xchg   al,ah
    sub    ax,word ptr [bp+skip_screen]
    sub    si,ax
    xor    dh,dh
    mov    cx,ax
    neg    cx

skip_scaled_mirrored_restore:
    mov    ds,bx
    xchg   si,di
    pop    es
    ret

; v1.07: new, the same as rest_scaled. Nothing uses the DX it sets.
rest_scaled_mirrored:
    mov    cx,word ptr [bp+row_left]
    or     cx,cx
    je     rest_scaled_mirrored_done
    push   es
    mov    bx,ds
    mov    es,bx
    xchg   si,di

rest_scaled_mirrored_scan:
    xor    ax,ax
    repne  scasb
    je     rest_scaled_mirrored_run
    mov    dx,word ptr [bp+x_fraction]
    jmp    short rest_scaled_mirrored_restore

rest_scaled_mirrored_run:
    mov    al,byte ptr es:[di]
    inc    di
    inc    cx
    sub    cx,ax
    jg     rest_scaled_mirrored_scan

rest_scaled_mirrored_restore:
    mov    ds,bx
    xchg   si,di
    pop    es

rest_scaled_mirrored_done:
    ret

; [2738:0836] draw_scaled for a mirrored sprite: it paints to the left.
draw_scaled_mirrored:
    xor    ah,ah

draw_scaled_mirrored_loop:
    or     dh,dh
    js     draw_scaled_mirrored_read
    jne    draw_scaled_mirrored_emit

draw_scaled_mirrored_read:
    lodsb
    dec    word ptr [bp+row_left]
    or     al,al
    je     draw_scaled_mirrored_run
    add    dx,word ptr [bp+scale_x]
    jmp    short draw_scaled_mirrored_loop

draw_scaled_mirrored_emit:
    push   ax
    call   word ptr [bp+pixel_routine]
    pop    ax
    dec    di
    dec    dh
    loop   draw_scaled_mirrored_loop
    jmp    short draw_scaled_mirrored_done

draw_scaled_mirrored_run:
    xor    ah,ah
    lodsb
    inc    word ptr [bp+row_left]
    sub    word ptr [bp+row_left],ax
    mov    bx,dx
    mul    word ptr [bp+scale_x]
    add    ax,bx
    xchg   dl,al
    xchg   al,ah
    sub    di,ax
    sub    cx,ax
    xor    ax,ax
    xor    dh,dh
    or     cx,cx
    jg     draw_scaled_mirrored_loop

draw_scaled_mirrored_done:
    mov    cx,ROW_REST
    ret

; Arguments of sprite_scratch_set.
arg_scratch_buffer     equ 06h
arg_scratch_buffer_seg equ 08h
arg_scratch_capacity   equ 0ah

; [2738:087C] Set the work area packed sprites are unpacked to.
;   void far sprite_scratch_set(unsigned char far *buffer,
;       unsigned capacity);
; It must hold the largest sprite: raster_draw does not test the capacity.
_sprite_scratch_set:
    push   bp
    mov    bp,sp
    push   ax
    mov    ax,word ptr [bp+arg_scratch_capacity]
    mov    word ptr ds:[_sprite_scratch_capacity],ax
    mov    ax,word ptr [bp+arg_scratch_buffer]
    mov    word ptr ds:[_sprite_scratch],ax
    mov    ax,word ptr [bp+arg_scratch_buffer_seg]
    mov    word ptr ds:[_sprite_scratch_segment],ax
    pop    ax
    pop    bp
    retf
RASTER_TEXT ends
end
