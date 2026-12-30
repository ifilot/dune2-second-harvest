; The block of pointers that is handed to the graphics driver at its start:
; what a driver needs from the program. A file of data only.
;
; Directory row 83, data [DS:6632] to DS:6719, one original source file; the
; names are assigned, not historical.
;
; Main data: graphics_driver_state.
; How it is used: the start of the graphics (gfxinit.c) passes its address
; to graphics_driver_start (gfxstart.c), which ignores it.
; Build: TASM. The code segment is empty; being word aligned it gives the
; one filler byte at 2806:0003.
.8086
ROW083_TEXT segment word public 'CODE'
ROW083_TEXT ends
extrn _memory_allocate:far,_memory_release:far
extrn _mouse_record_get:far,_mouse_record_set:far

; The number of entries in the table of driver entry pointers at DS:5D0E
; (graphics.asm).
DRIVER_ENTRIES equ 51

_DATA segment word public 'DATA'
extrn _font_current:dword
extrn _page_segments:word
extrn _page_selected:word
public _graphics_driver_state

; [DS:6632] Seven far pointers. The built-in driver (graphics.asm) keeps the
; same seven at 200A:0011.
_graphics_driver_state label dword
    dd     _font_current                ; 6632
    dd     _page_segments               ; 6636, page buffer segments
    dd     _page_selected               ; 663A, drawing page
    dd     _memory_allocate             ; 663E
    dd     _memory_release              ; 6642
    dd     _mouse_record_get            ; 6646, get mouse cursor record
    dd     _mouse_record_set            ; 664A, set mouse cursor record

; [DS:664E] 204 zero bytes, the size of the table of driver entry pointers.
; No code that reads or writes them by address is known.
; GUESS: room for the entry pointers of a loaded driver.
unused_entries dd DRIVER_ENTRIES dup (0)
_DATA ends
DGROUP group _DATA
end
