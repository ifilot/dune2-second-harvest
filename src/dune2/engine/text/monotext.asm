; Text console on a monochrome display adapter: 80 by 25 characters with its
; buffer at B000:0000 and its cursor set through ports 3B4h and 3B5h.
;
; Directory row 88, [294A:000A] to 294A:0240 and data DS:672E to DS:6768,
; one original source file; the names are assigned, not historical.
;
; Main data: the column, row and buffer offset of the cursor, in the code
; segment; the box characters and the path of a box, in DGROUP.
; How the routines relate: console_box and console_print_at write their
; characters with mono_character, which moves the cursor with mono_cursor;
; console_print_at scrolls with mono_scroll; console_print calls
; console_print_at with the cursor position; console_clear homes the cursor.
; Build: TASM, without a processor directive.
; EXACT: in 8086 mode "push constant" assembles to push ax, push bp,
; mov bp,sp, mov [bp+2],constant, pop bp, which the original has.
DGROUP group _DATA

MONO_SEGMENT equ 0B000h
CRTC_INDEX equ 03B4h                    ; the data port follows it
CRTC_CURSOR_HIGH equ 0Eh
CRTC_CURSOR_LOW equ 0Fh
TEXT_COLUMNS equ 0050h
TEXT_ROWS equ 0019h
ROW_BYTES equ 00A0h
PAGE_WORDS equ 07D0h                    ; all 25 rows
SCROLL_WORDS equ 0780h                  ; 24 rows
ASCII_CR equ 0Dh
CONSOLE_ATTRIBUTE equ 2                 ; used by console_print
; Kind of a record of the path of a box.
BOX_CORNER equ 0                        ; one cell
BOX_HORIZONTAL equ 1                    ; width - 2 cells
BOX_VERTICAL equ 2                      ; height - 2 cells
BOX_END equ 0FFh

; Arguments in the stack frame. mono_cursor takes a column and a row.
arg_column equ 6
arg_row equ 8
; mono_scroll
arg_lines equ 6
; mono_character
arg_character equ 6
arg_attribute equ 8
; console_box, after the column and the row
arg_width equ 0Ah
arg_height equ 0Ch
arg_box_attribute equ 0Eh
arg_style equ 10h
; console_print_at and console_print: the far text, then the rest
arg_text equ 6
arg_text_column equ 0Ah
arg_text_row equ 0Ch
arg_text_attribute equ 0Eh

MONO_CONSOLE_TEXT segment byte public 'CODE'
assume cs:MONO_CONSOLE_TEXT

; [294A:000A] Cursor: column, row, and its byte offset in video memory.
mono_column dw 0
mono_row dw 0
mono_offset dw 0

; [294A:0010] mono_cursor(column, row)
; Sets the cursor of the adapter and the three words above. All registers it
; uses are kept.
mono_cursor proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   dx

    ; BX = row * 80 + column, the cell of the cursor.
    mov    ax,word ptr [bp+arg_row]
    mov    ah,TEXT_COLUMNS
    imul   ah
    add    ax,word ptr [bp+arg_column]
    mov    bx,ax

    ; Write its two bytes to the cursor registers.
    mov    dx,CRTC_INDEX
    mov    al,CRTC_CURSOR_HIGH
    out    dx,al
    inc    dx
    mov    al,bh
    out    dx,al
    dec    dx
    mov    al,CRTC_CURSOR_LOW
    out    dx,al
    inc    dx
    mov    al,bl
    out    dx,al

    add    bx,bx                        ; 2 bytes for each cell
    mov    word ptr cs:[mono_offset],bx
    mov    ax,word ptr [bp+arg_column]
    mov    word ptr cs:[mono_column],ax
    mov    ax,word ptr [bp+arg_row]
    mov    word ptr cs:[mono_row],ax
    pop    dx
    pop    bx
    pop    ax
    pop    bp
    retf
mono_cursor endp

; [294A:004E] void far console_clear(void)
; Fills the screen with zero words (character 0, attribute 0) and puts the
; cursor at column 0, row 0. The direction flag is the caller's. Nothing
; in the program calls it.
public _console_clear
_console_clear proc far
    push   ax
    push   cx
    push   es
    push   di
    mov    ax,MONO_SEGMENT
    mov    es,ax
    mov    di,0
    xor    ax,ax
    mov    cx,PAGE_WORDS
    rep stosw

    ; mono_cursor(0, 0)
    push   ax
    push   ax
    push   cs
    call   near ptr mono_cursor
    add    sp,4
    pop    di
    pop    es
    pop    cx
    pop    ax
    retf
_console_clear endp

; [294A:006F] mono_scroll(lines)
; Moves the screen up by that many rows, one at a time, clears the last row
; and takes the row and offset of the cursor up with it. The cursor of the
; adapter is not moved. The direction flag is the caller's.
mono_scroll proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   es
    push   di
    push   ds
    push   si
    mov    ax,MONO_SEGMENT
    mov    ds,ax
    mov    es,ax
    mov    ax,word ptr [bp+arg_lines]
    or     ax,ax
    je     mono_scroll_done
    mov    bx,ax
    xor    ax,ax
mono_scroll_next:
    ; Rows 1..24 to rows 0..23; DI is then at the last row.
    mov    cx,SCROLL_WORDS
    xor    di,di
    mov    si,ROW_BYTES
    rep movsw
    dec    word ptr cs:[mono_row]
    sub    word ptr cs:[mono_offset],ROW_BYTES
    mov    cx,TEXT_COLUMNS
    rep stosw
    dec    bx
    jne    mono_scroll_next
mono_scroll_done:
    pop    si
    pop    ds
    pop    di
    pop    es
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
mono_scroll endp

; [294A:00B2] mono_character(character, attribute)
; Writes one cell at the cursor and moves the cursor one column on, without
; a check for the end of the row. The direction flag is the caller's.
mono_character proc far
    push   bp
    mov    bp,sp
    push   ax
    push   es
    push   di
    mov    di,word ptr cs:[mono_offset]
    mov    ax,MONO_SEGMENT
    mov    es,ax
    mov    ax,word ptr [bp+arg_character]
    mov    ah,byte ptr [bp+arg_attribute]
    stosw

    ; mono_cursor(column + 1, row)
    push   word ptr cs:[mono_row]
    inc    word ptr cs:[mono_column]
    push   word ptr cs:[mono_column]
    push   cs
    call   near ptr mono_cursor
    add    sp,4
    pop    di
    pop    es
    pop    ax
    pop    bp
    retf
mono_character endp

; [294A:00E4] void far console_box(int column, int row, int width,
;                                  int height, int attribute, int style)
; Draws a frame with the line characters of one of four styles (bits 0 and 1
; of style). Nothing happens if width or height is below 2 (unsigned). The
; cursor is put back where it was. The direction flag is not used.
; Nothing in the program calls it.
public _console_box
_console_box proc far
    push   bp
    mov    bp,sp
    push   ax
    push   bx
    push   cx
    push   ds
    push   si
    push   di

    ; DS:SI = the path, DS:DI = the 8 characters of the style.
    mov    ax,seg console_box_path
    mov    ds,ax
    mov    si,offset DGROUP:console_box_path
    mov    di,offset DGROUP:console_box_characters
    mov    cl,3
    mov    ax,word ptr [bp+arg_style]
    and    ax,3
    shl    ax,cl
    add    di,ax

    cmp    word ptr [bp+arg_width],2
    jb     box_done
    cmp    word ptr [bp+arg_height],2
    jb     box_done
    sub    word ptr [bp+arg_width],2    ; cells between the corners
    sub    word ptr [bp+arg_height],2

    ; Save the cursor on the stack: these two words stay there until the
    ; last call of this routine takes them as its arguments. Then go to
    ; the top left corner.
    push   word ptr cs:[mono_row]
    push   word ptr cs:[mono_column]
    push   word ptr [bp+arg_row]
    push   word ptr [bp+arg_column]
    push   cs
    call   near ptr mono_cursor
    add    sp,4

    ; One record of the path for each of the 4 corners and 4 edges; CX =
    ; its number of cells.
box_step:
    mov    cx,word ptr [bp+arg_width]
    cmp    byte ptr [si+2],BOX_HORIZONTAL
    je     box_count
    mov    cx,word ptr [bp+arg_height]
    cmp    byte ptr [si+2],BOX_VERTICAL
    je     box_count
    mov    cx,1                         ; BOX_CORNER
box_count:
    jcxz   box_next
box_cell:
    push   word ptr [bp+arg_box_attribute]
    xor    ax,ax
    mov    al,byte ptr [di]
    push   ax
    push   cs
    call   near ptr mono_character
    add    sp,4

    ; Step from the cell just written. mono_character has moved one column
    ; on, hence the DEC.
    mov    al,byte ptr [si+1]           ; row step
    cbw
    add    ax,word ptr cs:[mono_row]
    push   ax
    mov    al,byte ptr [si]             ; column step
    cbw
    add    ax,word ptr cs:[mono_column]
    dec    ax
    push   ax
    push   cs
    call   near ptr mono_cursor
    add    sp,4
    loop   box_cell
box_next:
    add    si,3                         ; next record and its character
    inc    di
    cmp    byte ptr [si+2],BOX_END
    jne    box_step

    ; mono_cursor with the saved column and row.
    push   cs
    call   near ptr mono_cursor
    add    sp,4
box_done:
    pop    di
    pop    si
    pop    ds
    pop    cx
    pop    bx
    pop    ax
    pop    bp
    retf
_console_box endp

; [294A:018B] void far console_print_at(char far *text, int column, int row,
;                                       int attribute)
; Writes a text that ends with a 0 byte. A carriage return goes to the next
; row at the starting column; a text that reaches the right edge goes on at
; column 0 of the next row; below the last row the screen scrolls. A pointer
; with a zero segment is ignored. The direction flag is the caller's.
; The argument row is used to count the rows.
public _console_print_at
_console_print_at proc far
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
    cmp    word ptr [bp+arg_text+2],0
    je     mono_string_done

    ; mono_cursor(column, row)
    push   word ptr [bp+arg_text_row]
    push   word ptr [bp+arg_text_column]
    push   cs
    call   near ptr mono_cursor
    add    sp,4

    lds    si,dword ptr [bp+arg_text]
mono_string_next:
    lodsb
    or     al,al
    je     mono_string_done
    cmp    al,ASCII_CR
    je     mono_string_newline

    ; mono_character(character, attribute)
    xor    ah,ah
    push   word ptr [bp+arg_text_attribute]
    push   ax
    push   cs
    call   near ptr mono_character
    add    sp,4

    ; At the right edge: column 0 of the next row.
    cmp    word ptr cs:[mono_column],TEXT_COLUMNS
    jb     mono_string_scroll_check
    inc    word ptr [bp+arg_text_row]
    push   word ptr [bp+arg_text_row]
    push   0
    push   cs
    call   near ptr mono_cursor
    add    sp,4
    jmp    short mono_string_scroll_check

    ; A carriage return: the starting column of the next row.
mono_string_newline:
    inc    word ptr [bp+arg_text_row]
    push   word ptr [bp+arg_text_row]
    push   word ptr [bp+arg_text_column]
    push   cs
    call   near ptr mono_cursor
    add    sp,4

    ; Below the last row: scroll by one, and count the row back.
mono_string_scroll_check:
    cmp    word ptr cs:[mono_row],TEXT_ROWS
    jb     mono_string_continue
    push   1
    push   cs
    call   near ptr mono_scroll
    add    sp,2
    dec    word ptr [bp+arg_text_row]
mono_string_continue:
    jmp    short mono_string_next

mono_string_done:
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
_console_print_at endp

; [294A:021B] void far console_print(char far *text)
; console_print_at at the cursor position, with attribute 2.
public _console_print
_console_print proc far
    push   bp
    mov    bp,sp
    push   CONSOLE_ATTRIBUTE
    push   word ptr cs:[mono_row]
    push   word ptr cs:[mono_column]
    push   word ptr [bp+arg_text+2]
    push   word ptr [bp+arg_text]
    push   cs
    call   near ptr _console_print_at
    add    sp,0Ah
    pop    bp
    retf
_console_print endp
MONO_CONSOLE_TEXT ends

_DATA segment word public 'DATA'
; [DS:672E] The characters of the four styles of a box, 8 each, in the
; order of the path: top left, top, top right, right, bottom right, bottom,
; bottom left, left. The styles: single lines; double top and bottom; double
; sides; double lines.
console_box_characters label byte
    db     0DAh,0C4h,0BFh,0B3h,0D9h,0C4h,0C0h,0B3h
    db     0D5h,0CDh,0B8h,0B3h,0BEh,0CDh,0D4h,0B3h
    db     0D6h,0C4h,0B7h,0BAh,0BDh,0C4h,0D3h,0BAh
    db     0C9h,0CDh,0BBh,0BAh,0BCh,0CDh,0C8h,0BAh
; [DS:674E] The path of a box, clockwise from the top left corner: column
; step, row step, kind.
console_box_path label byte
    db     1,0,BOX_CORNER
    db     1,0,BOX_HORIZONTAL
    db     0,1,BOX_CORNER
    db     0,1,BOX_VERTICAL
    db     -1,0,BOX_CORNER
    db     -1,0,BOX_HORIZONTAL
    db     0,-1,BOX_CORNER
    db     0,-1,BOX_VERTICAL
    db     0,0,BOX_END
_DATA ends
end
