; A new shape for the mouse pointer, and the variables of the pointer.
;
; Segment 2978, directory row 90, 0004..020F of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical.
;
; Main data: the block DS:676A..67B1 defined here, which all the files
; of the pointer use: position, movement limits, lock, hide depth, the
; area that hides the pointer, the saved background and the private
; copy of the shape. That this file, and not another of the mouse
; files, defined the block is a GUESS.
;
; How the routines relate: _mouse_sprite_update removes the old pointer
; and draws the new one with the services of mousehid.asm.
.8086
extrn _memory_allocate:far
extrn _memory_largest_free:far
extrn _memory_release:far
extrn _resource_decode4:far
extrn _mouse_hide_unlocked:far
extrn _mouse_show_unlocked:far

_DATA segment word public 'DATA'
public _mouse_backing_capacity,_mouse_sprite_capacity
public _mouse_lock,_mouse_x,_mouse_y
public _mouse_click_x,_mouse_click_y,_mouse_x_doubled
public _mouse_hide_depth,_mouse_left,_mouse_right
public _mouse_top,_mouse_bottom
public _mouse_height,_mouse_width_columns
public _mouse_hot_x,_mouse_hot_y
public _mouse_last_x,_mouse_last_y
public _mouse_hide_area_state,_mouse_hide_area_left,_mouse_hide_area_top
public _mouse_hide_area_right,_mouse_hide_area_bottom
public _mouse_backing,_mouse_sprite
public _mouse_record,_mouse_present,_mouse_disabled
public _mouse_events_enabled,_mouse_buttons
public _mouse_saved_rect

; [DS:676A] bytes the background buffer holds
_mouse_backing_capacity dw 0
; [DS:676C] bytes the shape buffer holds
_mouse_sprite_capacity dw 0
; [DS:676E] lock of the pointer services: 0 when free
_mouse_lock       dw 0
; [DS:6770] position of the pointer, x and y
_mouse_x          dw 0
_mouse_y          dw 0
; [DS:6774] position of the button event last read (keyboard.asm)
_mouse_click_x    dw 0
_mouse_click_y    dw 0
; [DS:6778] 1: the driver's x is twice the screen x
_mouse_x_doubled  dw 0
; [DS:677A] 0: the pointer is shown; else how many times it was hidden
_mouse_hide_depth dw 0
; [DS:677C] movement limits: left, right, top, bottom (mouse_limits)
_mouse_left       dw 0
_mouse_right      dw 0
_mouse_top        dw 0
_mouse_bottom     dw 0
; [DS:6784] shape: its rows, and its width in columns of 8 pixels as
; width / 8 + 2
_mouse_height     dw 0
_mouse_width_columns dw 0
; [DS:6788] the point of the shape that is at the pointer position
_mouse_hot_x      dw 0
_mouse_hot_y      dw 0
; [DS:678C] position last handled by the driver callback
_mouse_last_x     dw 0
_mouse_last_y     dw 0
; [DS:6790] area of mouse_hide_in_area: nesting count and flags, then
; left, top, right, bottom
_mouse_hide_area_state dw 0
_mouse_hide_area_left dw 0
_mouse_hide_area_top dw 0
_mouse_hide_area_right dw 0
_mouse_hide_area_bottom dw 0
; [DS:679A] buffer with the screen under the pointer
_mouse_backing    dd 0
; [DS:679E] private, uncompressed copy of the shape
_mouse_sprite     dd 0
; [DS:67A2] the pointer record (mouse_record_set, mousedrv.asm)
_mouse_record     dd 0
; [DS:67A6] 1: a mouse driver was found
_mouse_present    db 0
; [DS:67A7] nonzero: the pointer services are off
_mouse_disabled   db 0
; [DS:67A8] 0: the driver callback does nothing; no writer is known
_mouse_events_enabled db 1
; [DS:67A9] buttons held down: bit 0 left, bit 1 right
_mouse_buttons    db 0
; [DS:67AA] the screen rectangle saved in the background buffer: column
; (x / 8), y, width in columns, rows; width 0: nothing is saved
_mouse_saved_rect dw 0,0,0,0
_DATA ends
DGROUP group _DATA

; Far pointers to routines of the graphics driver, and the far pointer
; of the scratch buffer (DS:6628, sprite.asm).
extrn _page_window_save:dword
extrn _page_window_restore:dword
extrn _rectangle_size:dword
extrn _sprite_scratch:dword

ROW090_TEXT segment byte public 'CODE'
assume cs:ROW090_TEXT, ds:DGROUP
public _mouse_sprite_update

; Arguments and locals.
hot_x   equ word ptr [bp+6]
hot_y   equ word ptr [bp+8]
shape   equ dword ptr [bp+0ah]
shape_segment equ word ptr [bp+0ch]
size    equ word ptr [bp-6]             ; decoded size of the pixel data
saved_ds equ word ptr [bp-8]
flags   equ word ptr [bp-0ah]           ; flags word of the copy

; Header of a shape: a word of flags at 0, and these.
SHAPE_HEIGHT     equ 5                  ; byte: rows
SHAPE_WIDTH      equ 3                  ; word: pixels
SHAPE_STORED     equ 6                  ; word: bytes of the whole shape
SHAPE_DECODED    equ 8                  ; word: bytes of the pixel data
SHAPE_HEADER_BYTES equ 0ah
SHAPE_COLOUR_BYTES equ 10h              ; colour table after the header
; Bits of the flags word.
SHAPE_HAS_COLOURS equ 1                 ; a table of 16 colours follows
SHAPE_UNCOMPRESSED equ 2                ; the pixel data are not packed

; [2978:0004] far: void far *mouse_sprite_update(int hot_x, int hot_y,
; void far *shape). Makes shape the pointer: grows the two buffers when
; they are too small, copies the shape (unpacking it) and replaces the
; old pointer by the new one (not drawn while the pointer is hidden).
; DX:AX = the private copy. With a null segment of shape, or the
; services off, nothing changes. BX, CX, SI, DI, DS and ES are kept.
; ORIGINAL: the direction flag is not cleared before the copies.
; ORIGINAL: the capacities are compared as signed numbers.
; DEFECT: when an allocation fails the pointer stays hidden and the
; buffers already released stay released (original-defects-notes.txt).
_mouse_sprite_update proc far
    push   bp
    mov    bp,sp
    sub    sp,0ah
    push   bx
    push   cx
    push   ds
    push   si
    push   es
    push   di
    cmp    shape_segment,0
    je     keep_current
    cmp    _mouse_disabled,0
    je     wait_idle
    ; no shape, or services off: the present copy is returned
keep_current:
    les    ax,_mouse_sprite
    mov    dx,es
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    cx
    pop    bx
    mov    sp,bp
    pop    bp
    retf

    ; take the lock and the old pointer off the screen
wait_idle:
    cmp    _mouse_lock,0
    jne    wait_idle
    inc    _mouse_lock
    push   word ptr _mouse_record+2
    push   word ptr _mouse_record
    call   _page_window_restore
    add    sp,4
    call   _mouse_hide_unlocked
    call   _page_window_save
    ; bytes needed for the background: width / 8 + 2 columns, and the
    ; rows of the shape
    les    si,shape
    xor    ah,ah
    mov    al,es:[si+SHAPE_HEIGHT]
    push   ax
    mov    ax,es:[si+SHAPE_WIDTH]
    mov    cl,3
    shr    ax,cl
    add    ax,2
    push   ax
    call   _rectangle_size
    add    sp,4
    mov    bx,ax
    cmp    _mouse_backing_capacity,bx
    jge    backing_ready
    ; too small: release the old buffer and allocate a larger one
    cmp    word ptr _mouse_backing+2,0
    je     allocate_backing
    push   bx
    push   word ptr _mouse_backing+2
    push   word ptr _mouse_backing
    call   _memory_release
    add    sp,4
    pop    bx
    mov    word ptr _mouse_backing+2,0
    mov    word ptr _mouse_backing,0
    mov    _mouse_backing_capacity,0
allocate_backing:
    ; is there a free block of BX bytes? If so, take it
    push   bx
    call   _memory_largest_free
    pop    bx
    or     dx,dx
    jne    backing_fits
    cmp    ax,bx
    jae    backing_fits
    jmp    near ptr failed
backing_fits:
    push   bx
    mov    ax,0
    push   ax
    xor    ax,ax
    push   ax
    push   bx
    call   _memory_allocate
    add    sp,6
    pop    bx
    cmp    dx,0
    jne    backing_allocated
    jmp    near ptr failed
backing_allocated:
    mov    word ptr _mouse_backing,ax
    mov    word ptr _mouse_backing+2,dx
    mov    _mouse_backing_capacity,bx

    ; bytes needed for the copy: header, colour table, pixel data
backing_ready:
    les    si,shape
    mov    bx,es:[si+SHAPE_DECODED]
    add    bx,SHAPE_HEADER_BYTES
    test   word ptr es:[si],SHAPE_HAS_COLOURS
    je     size_known
    add    bx,SHAPE_COLOUR_BYTES
size_known:
    ; if the old copy is too small, release it and allocate a larger one
    cmp    _mouse_sprite_capacity,bx
    jge    copy_shape
    cmp    word ptr _mouse_sprite+2,0
    je     allocate_shape
    push   bx
    push   word ptr _mouse_sprite+2
    push   word ptr _mouse_sprite
    call   _memory_release
    add    sp,4
    mov    word ptr _mouse_sprite+2,0
    mov    word ptr _mouse_sprite,0
    mov    _mouse_sprite_capacity,0
    pop    bx
allocate_shape:
    ; is there a free block of BX bytes? If so, take it
    push   bx
    call   _memory_largest_free
    pop    bx
    or     dx,dx
    jne    shape_fits
    cmp    ax,bx
    jae    shape_fits
    jmp    near ptr failed
shape_fits:
    push   bx
    mov    ax,0
    push   ax
    xor    ax,ax
    push   ax
    push   bx
    call   _memory_allocate
    add    sp,6
    pop    bx
    cmp    dx,0
    jne    shape_allocated
    jmp    near ptr failed
shape_allocated:
    mov    word ptr _mouse_sprite+2,dx
    mov    word ptr _mouse_sprite,ax
    mov    _mouse_sprite_capacity,bx

    ; copy the shape; one that is not packed is copied as it is
copy_shape:
    les    di,_mouse_sprite
    mov    saved_ds,ds
    lds    si,shape
    mov    ax,[si]
    test   ax,SHAPE_UNCOMPRESSED
    je     expand
    mov    cx,[si+SHAPE_STORED]
    rep    movsb
    jmp    short copied
    ; the rest of the header, then the colour table; the copy is marked
    ; as not packed
expand:
    lodsw
    or     ax,SHAPE_UNCOMPRESSED
    mov    flags,ax
    stosw
    mov    cx,3
    rep    movsw
    lodsw
    mov    size,ax
    stosw
    test   flags,SHAPE_HAS_COLOURS
    je     decode
    mov    cx,SHAPE_COLOUR_BYTES/2
    rep    movsw
    ; unpack the pixels into the scratch buffer, then copy them
decode:
    mov    bx,ds
    mov    ds,saved_ds
    push   es
    push   di
    les    di,_sprite_scratch
    push   size
    push   es
    push   di
    push   bx
    push   si
    call   _resource_decode4            ; source, target, limit
    add    sp,0ah
    lds    si,_sprite_scratch
    pop    di
    pop    es
    mov    cx,size
    rep    movsb
    ; keep the hot spot and the size, and draw the new pointer
copied:
    mov    ds,saved_ds
    mov    ax,hot_x
    mov    _mouse_hot_x,ax
    mov    ax,hot_y
    mov    _mouse_hot_y,ax
    les    di,_mouse_sprite
    xor    bh,bh
    mov    bl,es:[di+SHAPE_HEIGHT]
    mov    _mouse_height,bx
    mov    bx,es:[di+SHAPE_WIDTH]
    mov    cx,3
    shr    bx,cl
    add    bx,2
    mov    _mouse_width_columns,bx
    ; draw it, and return the copy in DX:AX
    push   word ptr _mouse_record+2
    push   word ptr _mouse_record
    call   _page_window_restore
    add    sp,4
    call   _mouse_show_unlocked
    call   _page_window_save
    les    ax,_mouse_sprite
    mov    dx,es
    jmp    short unlock
    ; an allocation failed (see DEFECT above)
failed:
    les    ax,_mouse_sprite
    mov    dx,es
unlock:
    dec    _mouse_lock
    pop    di
    pop    es
    pop    si
    pop    ds
    pop    cx
    pop    bx
    mov    sp,bp
    pop    bp
    retf
_mouse_sprite_update endp
ROW090_TEXT ends

; Names for words inside the variables above, used by mousehid.asm and
; mousedrv.asm.
public _backing_segment
_backing_segment = _mouse_backing + 2
public _mouse_sprite_segment
_mouse_sprite_segment = _mouse_sprite + 2
public _mouse_record_segment
_mouse_record_segment = _mouse_record + 2
public _saved_top
_saved_top = _mouse_saved_rect + 2
public _saved_width
_saved_width = _mouse_saved_rect + 4
public _saved_height
_saved_height = _mouse_saved_rect + 6
end
