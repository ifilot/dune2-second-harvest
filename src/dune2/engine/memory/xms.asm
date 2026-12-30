; The calls of the XMS driver (extended memory), one far routine for
; each service; the pool manager (xmspool.c) is their user.
; Resident, segment 2A1E (directory row 101), 0002..025E. One original
; source file, hand-written assembly; the names are assigned, not
; historical. The names of the services are those of the XMS
; specification.
;
; Main data (all defined in xmspool.c)
;   _xms_entry           far address of the driver
;   _pool_move           the move descriptor of service 0Bh
;   _pool_handle_info    what service 0Eh gave: lock count, free
;                        handles, size in KB
;   _xms_umb_address,    segment and size of the upper memory block
;   _xms_umb_paragraphs  asked for last
;
; The driver is found with _xms_driver_find, which the others need to
; have been called. A service that answers AX = 0 is mostly reported
; through _pool_error_report with the error code of BL.
_DATA segment word public 'DATA'
extrn _xms_entry:DWORD                  ; DS:654E, XMS driver entry, far
extrn _xms_umb_address:WORD             ; DS:6552, BX of service 10h
extrn _xms_umb_paragraphs:WORD          ; DS:6554, DX of service 10h
extrn _pool_move:BYTE                   ; DS:9180, move descriptor
_DATA ends
_BSS segment word public 'BSS'
extrn _pool_handle_info:BYTE            ; DS:917C
_BSS ends
DGROUP group _DATA,_BSS
extrn _pool_error_report:FAR

XMS_SERVICES segment word public 'CODE'
assume cs:XMS_SERVICES,ds:DGROUP
public _xms_driver_find,_xms_version,_xms_free_query,_xms_allocate
public _xms_move,_xms_release,_xms_hma_request,_xms_hma_release
public _xms_a20_global_enable,_xms_a20_global_disable
public _xms_a20_local_enable,_xms_a20_local_disable
public _xms_a20_query,_xms_lock,_xms_unlock,_xms_handle_info
public _xms_resize,_xms_umb_request,_xms_umb_release

; Interrupt and functions that find the driver.
multiplex_interrupt equ 2Fh
xms_install_check equ 4300h
xms_get_entry     equ 4310h
xms_installed     equ 80h

; Services of the driver (AH).
fn_version        equ 00h
fn_hma_request    equ 01h
fn_hma_release    equ 02h
fn_a20_global_enable equ 03h
fn_a20_global_disable equ 04h
fn_a20_local_enable equ 05h
fn_a20_local_disable equ 06h
fn_a20_query      equ 07h
fn_free_query     equ 08h
fn_allocate       equ 09h
fn_release        equ 0Ah
fn_move           equ 0Bh
fn_lock           equ 0Ch
fn_unlock         equ 0Dh
fn_handle_info    equ 0Eh
fn_resize         equ 0Fh
fn_umb_request    equ 10h
fn_umb_release    equ 11h

; [2A1E:0002] void far *xms_driver_find(void)
; Asks interrupt 2Fh for the driver, stores its far address in
; _xms_entry and returns it; 0 when there is no driver.
_xms_driver_find:
    push   bx
    push   es
    mov    ax,xms_install_check
    int    multiplex_interrupt
    cmp    al,xms_installed
    jne    xms_find_absent
    mov    ax,xms_get_entry
    int    multiplex_interrupt
    mov    ax,bx
    mov    dx,es
    jmp    short xms_find_store
xms_find_absent:
    xor    ax,ax
    xor    dx,dx
xms_find_store:
    mov    word ptr _xms_entry,ax
    mov    word ptr _xms_entry+2,dx
    pop    es
    pop    bx
    retf

; [2A1E:0026] unsigned far xms_version(void)
; Returns the version number of the XMS specification that the driver
; follows, 0 after a failure. Nothing in the program calls it.
_xms_version:
    push   bx
    push   dx
    mov    ax,fn_version
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_version_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_version_done:
    pop    dx
    pop    bx
    retf

arg_free_total    equ 06h

; [2A1E:0042] unsigned far xms_free_query(int total)
; Returns the free extended memory in KB: the largest block for
; total = 0, else the sum of all.
; ORIGINAL: after a failure with total not 0, AX is still loaded from DX,
; so the result need not be 0.
_xms_free_query:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    ax,word ptr [bp+arg_free_total]
    mov    ah,fn_free_query
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_free_query_select
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_free_query_select:
    cmp    word ptr [bp+arg_free_total],00h
    je     xms_free_query_result
    mov    ax,dx
xms_free_query_result:
    pop    dx
    pop    bx
    pop    bp
    retf

arg_allocate_kb   equ 06h

; [2A1E:006C] unsigned far xms_allocate(unsigned kilobytes)
; Allocates a block of extended memory and returns its handle, 0 after a
; failure.
; DEFECT: the handle in DX is tested, not the status in AX, which is
; overwritten first. After a failure the result is what the driver left
; in DX.
_xms_allocate:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    dx,word ptr [bp+arg_allocate_kb]
    mov    ah,fn_allocate
    call   Dword ptr _xms_entry
    mov    ax,dx
    cmp    ax,00h
    jne    xms_allocate_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_allocate_done:
    pop    dx
    pop    bx
    pop    bp
    retf

; [2A1E:0090] int far xms_move(void)
; Copies a block as described by _pool_move (length, then handle and
; offset of the source and of the destination). Returns 1, or 0 after a
; failure.
_xms_move:
    push   bx
    push   dx
    push   ds
    push   si
    push   ds
    mov    ax,seg _pool_move
    mov    ds,ax
    mov    si,offset _pool_move
    mov    ah,fn_move
    call   Dword ptr _xms_entry
    pop    ds
    cmp    ax,00h
    jne    xms_move_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_move_done:
    pop    si
    pop    ds
    pop    dx
    pop    bx
    retf

arg_release_handle equ 06h

; [2A1E:00B9] int far xms_release(unsigned handle)
; Frees a block of extended memory. Returns 1, or 0 after a failure.
_xms_release:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    dx,word ptr [bp+arg_release_handle]
    mov    ah,fn_release
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_release_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_release_done:
    pop    dx
    pop    bx
    pop    bp
    retf

; The value of DX by which a program (not a resident one) asks for the
; high memory area.
hma_for_program   equ 0FFFFh

; [2A1E:00DB] int far xms_hma_request(void)
; Asks for the high memory area. Returns 1 when it was given, else 0; a
; refusal is not reported.
_xms_hma_request:
    push   bx
    push   dx
    mov    dx,hma_for_program
    mov    ah,fn_hma_request
    call   Dword ptr _xms_entry
    pop    dx
    pop    bx
    retf

; [2A1E:00E9] int far xms_hma_release(void)
; Gives the high memory area back. Returns 1, or 0 after a failure.
_xms_hma_release:
    push   bx
    push   dx
    mov    ah,fn_hma_release
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_hma_release_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_hma_release_done:
    pop    dx
    pop    bx
    retf

; [2A1E:0104] int far xms_a20_global_enable(void)
; Switches address line 20 on, for the whole system.
; Returns 1, or 0 after a failure.
_xms_a20_global_enable:
    push   bx
    push   dx
    mov    ah,fn_a20_global_enable
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_a20_global_enable_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_a20_global_enable_done:
    pop    dx
    pop    bx
    retf

; [2A1E:011F] int far xms_a20_global_disable(void)
; Takes back the global enable of address line 20.
; Returns 1, or 0 after a failure.
_xms_a20_global_disable:
    push   bx
    push   dx
    mov    ah,fn_a20_global_disable
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_a20_global_disable_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_a20_global_disable_done:
    pop    dx
    pop    bx
    retf

; [2A1E:013A] int far xms_a20_local_enable(void)
; Switches address line 20 on for this program. Returns 1, or 0 after a
; failure. Nothing in the program calls it.
_xms_a20_local_enable:
    push   bx
    push   dx
    mov    ah,fn_a20_local_enable
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_a20_local_enable_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_a20_local_enable_done:
    pop    dx
    pop    bx
    retf

; [2A1E:0155] int far xms_a20_local_disable(void)
; Takes back the local enable of address line 20. Returns 1, or 0 after
; a failure. Nothing in the program calls it.
_xms_a20_local_disable:
    push   bx
    push   dx
    mov    ah,fn_a20_local_disable
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_a20_local_disable_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_a20_local_disable_done:
    pop    dx
    pop    bx
    retf

; [2A1E:0170] int far xms_a20_query(void)
; Returns 1 when address line 20 is on, else 0.
_xms_a20_query:
    push   bx
    push   dx
    mov    ah,fn_a20_query
    call   Dword ptr _xms_entry
    pop    dx
    pop    bx
    retf

arg_lock_handle   equ 06h

; [2A1E:017B] unsigned long far xms_lock(unsigned handle)
; Locks a block and gives its linear address: the service sets DX:BX,
; the routine copies BX to AX and leaves DX as the service set it.
; Nothing in the program calls it.
; DEFECT: after a failure AX is cleared and then loaded from BX all the
; same, so the low word is the error code and not 0
; (original-defects-notes.txt).
_xms_lock:
    push   bp
    mov    bp,sp
    push   bx
    mov    dx,word ptr [bp+arg_lock_handle]
    mov    ah,fn_lock
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_lock_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_lock_done:
    mov    ax,bx
    pop    bx
    pop    bp
    retf

arg_unlock_handle equ 06h

; [2A1E:019D] int far xms_unlock(unsigned handle)
; Unlocks a block. Returns 1, or 0 after a failure. Nothing in the
; program calls it.
_xms_unlock:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    dx,word ptr [bp+arg_unlock_handle]
    mov    ah,fn_unlock
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_unlock_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_unlock_done:
    pop    dx
    pop    bx
    pop    bp
    retf

arg_info_handle   equ 06h

; [2A1E:01BF] int far xms_handle_info(unsigned handle)
; Stores lock count, number of free handles and size in KB of a block in
; _pool_handle_info. Returns 1, or 0 after a failure. Nothing in the
; program calls it.
; ORIGINAL: the three values are stored after a failure too.
_xms_handle_info:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    dx,word ptr [bp+arg_info_handle]
    mov    ah,fn_handle_info
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_handle_info_store
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_handle_info_store:
    mov    byte ptr _pool_handle_info,bh
    mov    byte ptr _pool_handle_info+1,bl
    mov    word ptr _pool_handle_info+2,dx
    pop    dx
    pop    bx
    pop    bp
    retf

arg_resize_kb     equ 06h
arg_resize_handle equ 08h

; [2A1E:01ED] int far xms_resize(unsigned kilobytes, unsigned handle)
; Changes the size of a block. Returns 1, or 0 after a failure. Nothing
; in the program calls it.
_xms_resize:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    bx,word ptr [bp+arg_resize_kb]
    mov    dx,word ptr [bp+arg_resize_handle]
    mov    ah,fn_resize
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_resize_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_resize_done:
    pop    dx
    pop    bx
    pop    bp
    retf

arg_umb_paragraphs equ 06h

; [2A1E:0212] int far xms_umb_request(unsigned paragraphs)
; Asks for a block of upper memory and stores what the driver gives:
; the segment (BX) in _xms_umb_address and the size (DX) in
; _xms_umb_paragraphs, after a failure as well. Returns 1, or 0 after a
; failure. Nothing in the program calls it.
_xms_umb_request:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    dx,word ptr [bp+arg_umb_paragraphs]
    mov    ah,fn_umb_request
    call   Dword ptr _xms_entry
    mov    word ptr _xms_umb_paragraphs,dx
    mov    word ptr _xms_umb_address,bx
    cmp    ax,00h
    jne    xms_umb_request_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_umb_request_done:
    pop    dx
    pop    bx
    pop    bp
    retf

arg_umb_segment   equ 06h

; [2A1E:023C] int far xms_umb_release(unsigned segment)
; Frees a block of upper memory. Returns 1, or 0 after a failure.
; Nothing in the program calls it.
_xms_umb_release:
    push   bp
    mov    bp,sp
    push   bx
    push   dx
    mov    dx,word ptr [bp+arg_umb_segment]
    mov    ah,fn_umb_release
    call   Dword ptr _xms_entry
    cmp    ax,00h
    jne    xms_umb_release_done
    xor    bh,bh
    push   bx
    call   far ptr _pool_error_report
    pop    bx
    xor    ax,ax
xms_umb_release_done:
    pop    dx
    pop    bx
    pop    bp
    retf
XMS_SERVICES ends
end
