; Drawing a picture on a page, clipped to a screen window: the last step
; of wsa_display (wsa.c) for an animation that keeps its picture in memory.
;
; Resident segment 271B (directory row 78), 000C..0179. One hand-written
; assembly source file; the names are assigned, not historical.
;
; wsa_frame_placement clips, and calls one of the four row routines for
; each row. Two of the four compare a number for each pixel with the
; priority page, which raster_lookup_slots (sprite.asm) chooses together
; with the cover page. Every call of wsa_display in the program asks for
; mode 0, the plain copy.
;
; Build: tasm.
.8086
extrn _resource_slot_even:far

SCREEN_WIDTH    equ 320                 ; bytes from one row to the next

; The flags argument: the mode, one of four.
FRAME_SKIP_ZERO equ 1                   ; colour 0 is clear
FRAME_PRIORITY  equ 2                   ; compare with the priority page
FRAME_MODES     equ 3                   ; the bits of the mode

; A window record, the type Window of gui.h.
window struc
window_rec_x        dw ?                ; in units of 8 pixels
window_rec_y        dw ?
window_rec_width    dw ?                ; in units of 8 pixels
window_rec_height   dw ?
window_other        dw 4 dup(?)         ; not used here
window ends

_DATA segment word public 'DATA'
extrn _page_selected:word               ; the page that is drawn on
extrn _screen_windows:window
extrn _page_row_offsets:dword           ; far pointer to a table: the
                                        ; offset of each row in a page
extrn _raster_lookup_a:word             ; segment of the priority page
extrn _raster_lookup_b:word             ; segment of the cover page
_DATA ends
DGROUP group _DATA

WSA_FRAME_PLACEMENT_TEXT segment word public 'CODE'
assume cs:WSA_FRAME_PLACEMENT_TEXT
public _wsa_frame_placement,_wsa_frame_placement_dispat
public _wsa_frame_copy_row,_wsa_frame_transparent_row
public _wsa_frame_threshold_row
public _wsa_frame_threshold_transp

; [271B:000C] The row routines, indexed by the mode.
_wsa_frame_placement_dispat label word
    dw     _wsa_frame_copy_row          ; 0
    dw     _wsa_frame_transparent_row   ; FRAME_SKIP_ZERO
    dw     _wsa_frame_threshold_row     ; FRAME_PRIORITY
    dw     _wsa_frame_threshold_transp  ; both

; [271B:0014] Draw a picture on the selected page, clipped to a screen
; window.
;   void far wsa_frame_placement(int x, int y, int wide, int high,
;       int window_number, int flags, unsigned char far *pixels,
;       int threshold);
;
;   x, y           the place of its top left corner on the screen; they do
;                  not count from the window
;   wide, high     the size of the picture in pixels
;   window_number  an index of screen_windows
;   flags          the mode, FRAME_ bits; the other bits are not used
;   pixels         the rows of the picture, one after the other
;   threshold      for FRAME_PRIORITY, the priority of the picture; only
;                  the low byte is used
;
; Every register is kept. The direction flag must be clear on entry.
;
; DEFECT: a picture that lies wholly to the left of the window is not
; refused, as it is on the other three sides. Its width becomes 0 or
; negative there. A width of 0 makes the modes other than 0 write 65536
; pixels for each row; with a negative one the test at the right edge,
; which is unsigned, makes the width that of the window.
_wsa_frame_placement proc c far uses ax bx cx dx ds si es di, \
        x:word, y:word, wide:word, high:word, window_number:word, \
        flags:word, pixels:dword, threshold:word
    local left:word, right:word, top:word, bottom:word, \
        skip_left:word, skip_right:word, target:word, draw_row:word, \
        priority_page:word, cover_page:word, limit:word
    assume ds:DGROUP
    ; draw_row = the routine of the mode.
    mov    bx,flags
    and    bx,FRAME_MODES
    shl    bx,1
    mov    ax,cs:_wsa_frame_placement_dispat[bx]
    mov    draw_row,ax

    ; The row routines of FRAME_PRIORITY find what they need in the frame.
    test   flags,FRAME_PRIORITY
    jz     threshold_ready
    mov    ax,_raster_lookup_b
    mov    cover_page,ax
    mov    ax,_raster_lookup_a
    mov    priority_page,ax
    mov    ax,threshold
    mov    byte ptr limit,al
threshold_ready:
    ; ES = the page.
    call   _resource_slot_even c,_page_selected
    mov    es,dx

    ; The edges of the window in pixels; right and bottom are the first
    ; places outside.
    mov    si,offset DGROUP:_screen_windows
    mov    cl,4
    mov    ax,window_number
    shl    ax,cl
    add    si,ax
    mov    cl,3
    mov    ax,[si+window_rec_x]
    shl    ax,cl
    mov    left,ax
    mov    right,ax
    mov    ax,[si+window_rec_width]
    shl    ax,cl
    add    right,ax
    mov    ax,[si+window_rec_y]
    mov    top,ax
    add    ax,[si+window_rec_height]
    mov    bottom,ax

    ; Rows above the window: DS:SI moves behind them.
    lds    si,pixels
    assume ds:nothing
    mov    ax,y
    sub    ax,top
    jns    top_clipped
    add    ax,high
    jg     clip_top
outside:
    jmp    near ptr placement_done
clip_top:
    ; AX = the rows that are left; after the exchange, those cut off.
    xchg   high,ax
    sub    ax,high
    add    y,ax
    mul    wide
    add    si,ax
top_clipped:
    ; Rows below the window.
    mov    ax,bottom
    sub    ax,y
    js     outside
    jz     outside
    cmp    ax,high
    jae    bottom_clipped
    mov    high,ax
bottom_clipped:
    ; Columns left of the window.
    mov    skip_left,0
    mov    ax,x
    sub    ax,left
    jns    left_clipped
    neg    ax
    mov    skip_left,ax
    add    x,ax
    sub    wide,ax
left_clipped:
    ; Columns right of the window.
    mov    skip_right,0
    mov    ax,right
    sub    ax,x
    js     outside
    jz     outside
    cmp    ax,wide
    jae    right_clipped
    xchg   wide,ax
    sub    ax,wide
    mov    skip_right,ax
right_clipped:
    ; ES:DI = the place of the top left pixel that is left.
    push   si
    push   ds
    mov    ax,seg DGROUP
    mov    ds,ax
    assume ds:DGROUP
    mov    bx,y
    shl    bx,1
    lds    si,_page_row_offsets
    assume ds:nothing
    mov    di,[bx+si]
    pop    ds
    pop    si
    add    di,x
    mov    target,di
    mov    dx,high
next_row:
    add    si,skip_left
    mov    cx,wide
    call   draw_row
    add    si,skip_right
    add    target,SCREEN_WIDTH
    mov    di,target
    dec    dx
    jnz    next_row
placement_done:
    ret
_wsa_frame_placement endp

; The row routines. They take CX = the number of pixels, DS:SI = the
; picture and ES:DI = the screen, and leave SI and DI behind the row. AX
; and BX are lost.
; They use the frame of their caller. These are its locals limit,
; priority_page and cover_page.
limit_byte       equ byte ptr [bp-16h]
priority_segment equ word ptr [bp-12h]
cover_segment    equ word ptr [bp-14h]

; [271B:012D] Mode 0: copy the row, words first and then the odd pixel.
_wsa_frame_copy_row proc near
    shr    cx,1
    rep    movsw
    adc    cx,0
    rep    movsb
    ret
_wsa_frame_copy_row endp

; [271B:0137] FRAME_SKIP_ZERO: colour 0 leaves the screen as it is.
_wsa_frame_transparent_row proc near
    lodsb
    or     al,al
    jz     transparent_skip
    mov    es:[di],al
transparent_skip:
    inc    di
    loop   _wsa_frame_transparent_row
    ret
_wsa_frame_transparent_row endp

; [271B:0143] FRAME_PRIORITY: draw the pixel where the number on the
; priority page is not above the threshold, else the pixel of the cover
; page. The comparison is signed. v1.07: it uses the lowest three bits of
; the number, as raster_draw (sprite.asm) does; v1.0 uses all 8.
; ORIGINAL: each pixel is written twice, the second time by STOSB, which
; also advances DI.
_wsa_frame_threshold_row proc near
    lodsb
    push   ds
    mov    ds,priority_segment
    mov    bl,[di]
    and    bl,7fh                       ; v1.07: these two are new
    and    bl,87h
    cmp    limit_byte,bl
    jge    threshold_write
    mov    ds,cover_segment
    mov    al,[di]
threshold_write:
    pop    ds
    mov    es:[di],al
    stosb
    loop   _wsa_frame_threshold_row
    ret
_wsa_frame_threshold_row endp

; [271B:015C] FRAME_SKIP_ZERO with FRAME_PRIORITY: as FRAME_PRIORITY alone,
; and colour 0 always shows the cover page.
_wsa_frame_threshold_transp proc near
    lodsb
    push   ds
    or     al,al
    jz     show_cover
    mov    ds,priority_segment
    mov    bl,[di]
    and    bl,7fh                       ; v1.07: new, as above
    and    bl,87h
    cmp    limit_byte,bl
    jge    threshold_transparent_write
show_cover:
    mov    ds,cover_segment
    mov    al,[di]
threshold_transparent_write:
    pop    ds
    mov    es:[di],al
    stosb
    loop   _wsa_frame_threshold_transp
    ret
_wsa_frame_threshold_transp endp

WSA_FRAME_PLACEMENT_TEXT ends
end
