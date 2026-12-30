; Heading from one point to another in steps of one eighth of a turn, from
; a table of octants instead of an arc tangent.
;
; Directory row 5, [05B3:0008] to 05B3:005C, one original source file; the
; names are assigned, not historical.
;
; Main data: the table of 16 octants at the start of the code segment.
; How the routines relate: there is one routine; tile_heading (tile.c) calls
; it for two packed tiles.
; Build: TASM.
.8086
nosmart

; Arguments of coarse_heading in the stack frame.
arg_from_x equ 6
arg_from_y equ 8
arg_to_x equ 10
arg_to_y equ 12
; An octant number shifted left by this is a heading (256 to the turn).
HEADING_SHIFT equ 5

OCTANT_TEXT segment byte public 'CODE'
assume cs:OCTANT_TEXT
public _heading_table,_coarse_heading

; [05B3:0008] The octant (0 is north, 2 east, 4 south, 6 west) for each of
; the 16 cases of coarse_heading. The bits of the index, from 3 down to 0:
;   3  the target has the larger y (it lies to the south)
;   2  the target has the smaller x (it lies to the west)
;   1  the distance in y is larger than the distance in x
;   0  the smaller distance is below half of the larger one, rounded up:
;      the direction is near one of the four main ones
_heading_table db 1,2,1,0,7,6,7,0,3,2,3,4,5,6,5,4

; [05B3:0018] int far coarse_heading(int x, int y, int u, int v)
; The heading from the point (x, y) to the point (u, v), y growing to the
; south: 0, 32, 64 ... 224, where 0 is north and 64 is east.
; ORIGINAL: two equal points give 32, north-east.
_coarse_heading proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   dx

    ; DX = distance in y, BX = 1 if the target is to the south.
    xor    bx,bx
    mov    dx,[bp+arg_from_y]
    mov    cx,[bp+arg_to_y]
    sub    dx,cx
    jns    short north
    inc    bx
    neg    dx
north:

    ; CX = distance in x; the low bit of BX becomes 1 for the west.
    shl    bx,1
    mov    ax,[bp+arg_from_x]
    mov    cx,[bp+arg_to_x]
    sub    cx,ax
    jns    short east
    inc    bx
    neg    cx
east:

    ; Make DX the larger distance and CX the smaller one. The carry is
    ; set when y is the larger, and becomes the next bit of the index.
    cmp    cx,dx
    jb     short vertical
    xchg   cx,dx
vertical:
    rcl    bx,1

    ; The last bit: smaller distance below (larger + 1) / 2.
    mov    ax,dx
    inc    ax
    shr    ax,1
    cmp    cx,ax
    rcl    bx,1

    xor    ax,ax
    mov    al,cs:_heading_table[bx]
    mov    cl,HEADING_SHIFT
    shl    ax,cl
    pop    dx
    pop    cx
    pop    bx
    pop    bp
    retf
_coarse_heading endp
OCTANT_TEXT ends
end
