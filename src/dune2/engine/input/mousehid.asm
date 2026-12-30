; Hiding the mouse pointer and showing it again.
;
; Segment 2999, directory row 91, 0000..02C3 of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical.
;
; Main data: the hide depth _mouse_hide_depth, the saved background
; (_mouse_backing, _mouse_saved_rect), the area that hides the pointer
; (_mouse_hide_area_state and the four words behind it, DS:6790) and
; the lock _mouse_lock.
;
; How the routines relate: _mouse_hide_unlocked and
; _mouse_show_unlocked do the work; the four others take the lock,
; call them between page_window_restore and page_window_save of the
; graphics driver.
; ORIGINAL: the lock is tested and then counted up, not in one step.
.8086
_DATA segment word public 'DATA'
_DATA ends
DGROUP group _DATA

extrn _mouse_lock:word
extrn _mouse_x:word
extrn _mouse_y:word
extrn _mouse_hide_depth:word
extrn _mouse_height:word
extrn _mouse_width_columns:word
extrn _mouse_hot_x:word
extrn _mouse_hot_y:word
extrn _mouse_hide_area_state:word
extrn _mouse_hide_area_left:word
extrn _mouse_hide_area_top:word
extrn _mouse_hide_area_right:word
extrn _mouse_hide_area_bottom:word
extrn _mouse_backing:word
extrn _backing_segment:word
extrn _mouse_sprite:word
extrn _mouse_sprite_segment:word
extrn _mouse_saved_rect:word
extrn _saved_top:word
extrn _saved_width:word
extrn _saved_height:word
extrn _mouse_record:word
extrn _mouse_record_segment:word
extrn _mouse_disabled:byte
; Far pointers to routines of the graphics driver.
extrn _rectangle_to_page:dword
extrn _rectangle_from_page:dword
extrn _page_window_save:dword
extrn _page_window_restore:dword
extrn _raster_draw:far

SCREEN_X_MAX     equ 013fh              ; 319
SCREEN_Y_MAX     equ 00c7h              ; 199
SCREEN_COLUMNS   equ 28h                ; 40 columns of 8 pixels (gui.h)
SCREEN_ROWS      equ 0c8h               ; 200

; Bits of _mouse_hide_area_state; its low byte counts the nesting.
HIDE_AREA_HIDDEN equ 04000h             ; the area has hidden the pointer
HIDE_AREA_ACTIVE equ 08000h             ; an area is set

ROW091_TEXT segment word public 'CODE'
assume cs:ROW091_TEXT, ds:DGROUP
public _mouse_hide_unlocked
public _mouse_show_unlocked
public _mouse_hide
public _mouse_show
public _mouse_hide_in_area
public _mouse_show_from_area

; [2999:0000] far: mouse_hide_unlocked(), for callers that hold the
; lock or need none. When the pointer is on the screen, puts the saved
; background back; then counts the hide depth up. The depth does not
; wrap to 0. AX, BX, CX, DX, DI, DS and ES are kept; DS is loaded here.
; Nothing is done when the services are off.
_mouse_hide_unlocked proc far
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    push   ds
    mov    ax,seg _mouse_hide_depth
    mov    ds,ax
    cmp    byte ptr _mouse_disabled,0
    jne    hide_return
    ; hidden already: only count
    cmp    word ptr _mouse_hide_depth,0
    jne    hide_count
    ; AX,BX = column and row of the saved rectangle, CX,DX = its size
    mov    ax,_mouse_saved_rect
    mov    bx,_saved_top
    mov    cx,_saved_width
    mov    dx,_saved_height
    cmp    cx,0
    je     hide_count
    cmp    word ptr _backing_segment,0
    je     hide_restored
    push   word ptr _backing_segment
    push   word ptr _mouse_backing
    push   dx
    push   cx
    push   bx
    push   ax
    call   dword ptr _rectangle_to_page
    add    sp,0ch
hide_restored:
    mov    word ptr _saved_width,0
    ; add, then add the carry: 0FFFFh becomes 1
hide_count:
    add    word ptr _mouse_hide_depth,1
    adc    word ptr _mouse_hide_depth,0
hide_return:
    pop    ds
    pop    di
    pop    es
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    retf
_mouse_hide_unlocked endp

; [2999:0060] far: mouse_show_unlocked(). Counts the hide depth down;
; when it reaches 0, saves the screen under the pointer and draws the
; shape on the screen page. AX, BX, CX, DX, DI, DS and ES are kept; DS
; is loaded here. Nothing is done when the services are off or the
; pointer is shown.
local_x          equ -2                 ; left edge of the shape
local_y          equ -4                 ; top edge of the shape

_mouse_show_unlocked proc far
    push   bp
    mov    bp,sp
    sub    sp,4
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    push   ds
    mov    ax,seg _mouse_hide_depth
    mov    ds,ax
    cmp    byte ptr _mouse_disabled,0
    jne    show_nothing
    cmp    word ptr _mouse_hide_depth,0
    je     show_nothing
    dec    word ptr _mouse_hide_depth
    cmp    word ptr _mouse_hide_depth,0
    je     show_last_level
show_nothing:
    jmp    show_return
    ; the rectangle to save: from the shape's left top corner, cut to
    ; the screen, in columns of 8 pixels
    ; ORIGINAL: the width is not reduced for columns left of 0.
show_last_level:
    mov    cx,_mouse_width_columns
    mov    dx,_mouse_height
    mov    ax,_mouse_x
    sub    ax,_mouse_hot_x
    mov    word ptr [bp+local_x],ax
    jns    show_left_done
    mov    ax,0
show_left_done:
    mov    bx,_mouse_y
    sub    bx,_mouse_hot_y
    mov    word ptr [bp+local_y],bx
    jns    show_top_done
    add    dx,bx
    mov    bx,0
show_top_done:
    ; AX = the column; CX and DX = width and height, less what lies
    ; beyond the right and the lower edge
    shr    ax,1
    shr    ax,1
    shr    ax,1
    mov    _mouse_saved_rect,ax
    mov    _saved_top,bx
    add    ax,cx
    sub    ax,SCREEN_COLUMNS
    js     show_width_done
    sub    cx,ax
show_width_done:
    add    bx,dx
    sub    bx,SCREEN_ROWS
    js     show_height_done
    sub    dx,bx
show_height_done:
    ; save the background, if there is a buffer for it
    mov    _saved_width,cx
    mov    _saved_height,dx
    cmp    word ptr _backing_segment,0
    je     show_draw
    push   word ptr _backing_segment
    push   word ptr _mouse_backing
    push   dx
    push   cx
    push   word ptr _saved_top
    push   word ptr _mouse_saved_rect
    call   dword ptr _rectangle_from_page
    add    sp,0ch
    ; raster_draw(page 0, shape, x, y, window 0, flags 0), with x and
    ; y not cut
show_draw:
    mov    ax,0
    push   ax
    push   ax
    push   word ptr [bp+local_y]
    push   word ptr [bp+local_x]
    push   word ptr _mouse_sprite_segment
    push   word ptr _mouse_sprite
    mov    ax,0
    push   ax
    call   far ptr _raster_draw
    add    sp,0eh
show_return:
    pop    ds
    pop    di
    pop    es
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    mov    sp,bp
    pop    bp
    retf
_mouse_show_unlocked endp

; [2999:0129] far: void mouse_hide(). Takes the lock and hides the
; pointer once, between the two page window calls. ES and DI are kept.
; With the services off only the lock is taken and released.
_mouse_hide proc far
    push   es
    push   di
hide_wait:
    cmp    word ptr _mouse_lock,0
    jne    hide_wait
    inc    word ptr _mouse_lock
    cmp    byte ptr _mouse_disabled,0
    jne    hide_unlock
    push   word ptr _mouse_record_segment
    push   word ptr _mouse_record
    call   dword ptr _page_window_restore
    add    sp,4
    call   _mouse_hide_unlocked
    call   dword ptr _page_window_save
hide_unlock:
    dec    word ptr _mouse_lock
    pop    di
    pop    es
    retf
_mouse_hide endp

; [2999:015B] far: void mouse_show(). The reverse of mouse_hide.
_mouse_show proc far
show_wait:
    cmp    word ptr _mouse_lock,0
    jne    show_wait
    inc    word ptr _mouse_lock
    cmp    byte ptr _mouse_disabled,0
    jne    show_unlock
    push   word ptr _mouse_record_segment
    push   word ptr _mouse_record
    call   dword ptr _page_window_restore
    add    sp,4
    call   _mouse_show_unlocked
    call   dword ptr _page_window_save
show_unlock:
    dec    word ptr _mouse_lock
    retf
_mouse_show endp

; [2999:0189] far: void mouse_hide_in_area(int x1, int y1, int x2,
; int y2). Says that the rectangle is about to be drawn on: hides the
; pointer if it is, or later moves (see mousedrv.asm), where its shape
; can touch the rectangle. Each call needs one mouse_show_from_area.
; The rectangle is first turned into the positions of the pointer at
; which the shape reaches it. AX, BX, CX, DX, DI and ES are kept.
; ORIGINAL: x1 and y1 are cut to 0 by their sign, x2 and y2 are cut to
; the screen as unsigned numbers, so a negative one becomes the edge.
; DEFECT: a nested call keeps the larger left and top and the smaller
; right and bottom, so the areas are intersected and not joined
; (original-defects-notes.txt).
arg_area_x1      equ 06h
arg_area_y1      equ 08h
arg_area_x2      equ 0Ah
arg_area_y2      equ 0Ch

_mouse_hide_in_area proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    ; AX = x1 - 8 * (width in columns - 1) + hot x, at least 0
    mov    ax,_mouse_width_columns
    dec    ax
    shl    ax,1
    shl    ax,1
    shl    ax,1
    sub    ax,_mouse_hot_x
    neg    ax
    add    ax,word ptr [bp+arg_area_x1]
    jns    area_x1_done
    mov    ax,0
area_x1_done:
    ; BX = y1 - rows + hot y, at least 0
    mov    bx,_mouse_height
    sub    bx,_mouse_hot_y
    neg    bx
    add    bx,word ptr [bp+arg_area_y1]
    jns    area_y1_done
    mov    bx,0
area_y1_done:
    ; CX = x2 + hot x, DX = y2 + hot y, at most the screen's edge
    mov    cx,word ptr [bp+arg_area_x2]
    add    cx,_mouse_hot_x
    cmp    cx,SCREEN_X_MAX
    jb     area_x2_done
    mov    cx,SCREEN_X_MAX
area_x2_done:
    mov    dx,word ptr [bp+arg_area_y2]
    add    dx,_mouse_hot_y
    cmp    dx,SCREEN_Y_MAX
    jb     area_y2_done
    mov    dx,SCREEN_Y_MAX
area_y2_done:
area_wait:
    cmp    word ptr _mouse_lock,0
    jne    area_wait
    inc    word ptr _mouse_lock
    ; the first area is taken as it is; a later one narrows it
    cmp    word ptr _mouse_hide_area_state,0
    jne    area_narrow
    mov    _mouse_hide_area_left,ax
    mov    _mouse_hide_area_top,bx
    mov    _mouse_hide_area_right,cx
    mov    _mouse_hide_area_bottom,dx
area_narrow:
    cmp    ax,_mouse_hide_area_left
    jb     area_left_done
    mov    _mouse_hide_area_left,ax
area_left_done:
    cmp    bx,_mouse_hide_area_top
    jb     area_top_done
    mov    _mouse_hide_area_top,bx
area_top_done:
    cmp    cx,_mouse_hide_area_right
    ja     area_right_done
    mov    _mouse_hide_area_right,cx
area_right_done:
    cmp    dx,_mouse_hide_area_bottom
    ja     area_bottom_done
    mov    _mouse_hide_area_bottom,dx
area_bottom_done:
    ; hide now when the pointer is inside and not hidden by the area yet
    test   word ptr _mouse_hide_area_state,HIDE_AREA_HIDDEN
    jne    area_count
    mov    ax,_mouse_x
    mov    bx,_mouse_y
    cmp    ax,_mouse_hide_area_left
    jb     area_count
    cmp    ax,_mouse_hide_area_right
    ja     area_count
    cmp    bx,_mouse_hide_area_top
    jb     area_count
    cmp    bx,_mouse_hide_area_bottom
    ja     area_count
    push   word ptr _mouse_record_segment
    push   word ptr _mouse_record
    call   dword ptr _page_window_restore
    add    sp,4
    call   _mouse_hide_unlocked
    call   dword ptr _page_window_save
    or     word ptr _mouse_hide_area_state,HIDE_AREA_HIDDEN
    ; mark the area as set and count the level in the low byte
area_count:
    or     word ptr _mouse_hide_area_state,HIDE_AREA_ACTIVE
    add    byte ptr _mouse_hide_area_state,1
    adc    byte ptr _mouse_hide_area_state,0
    dec    word ptr _mouse_lock
    pop    di
    pop    es
    pop    dx
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_mouse_hide_in_area endp

; [2999:0284] far: void mouse_show_from_area(). Ends one level of
; mouse_hide_in_area; with the last one the area is cleared and, if it
; hid the pointer, the pointer is shown. AX is kept.
_mouse_show_from_area proc far
    push   ax
leave_wait:
    cmp    word ptr _mouse_lock,0
    jne    leave_wait
    inc    word ptr _mouse_lock
    ; AL = level; without one, or with more left, only store it
    mov    ax,_mouse_hide_area_state
    cmp    al,0
    je     leave_store
    dec    al
    jne    leave_store
    test   ax,HIDE_AREA_HIDDEN
    je     leave_clear
    push   word ptr _mouse_record_segment
    push   word ptr _mouse_record
    call   dword ptr _page_window_restore
    add    sp,4
    call   _mouse_show_unlocked
    call   dword ptr _page_window_save
leave_clear:
    mov    ax,0
leave_store:
    mov    _mouse_hide_area_state,ax
    dec    word ptr _mouse_lock
    pop    ax
    retf
_mouse_show_from_area endp

ROW091_TEXT ends
end
