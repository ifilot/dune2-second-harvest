; Drive services of DOS: which drive is current, which is the last one, and
; whether a drive letter is the one in use for its drive.
;
; Directory row 79, [2732:000A] to 2732:006B, one original source file; the
; names are assigned, not historical.
;
; Main data: file_current_drive and file_highest_drive, defined in file.c.
; How the routines relate: they do not call each other. The start-up code
; calls drive_initialize; the file search of file.c goes down from the
; highest drive and asks drive_is_active for each.
; Build: TASM.
.8086
_DATA segment word public 'DATA'
extrn _file_current_drive:byte          ; 0 is A:
extrn _file_highest_drive:byte          ; 0 is A:
_DATA ends
DGROUP group _DATA

DOS_INTERRUPT equ 21h
; DOS functions, the values of AH.
DOS_SELECT_DRIVE equ 0Eh                ; DL = drive; AL = drive letters
DOS_GET_DRIVE equ 19h                   ; AL = current drive, 0 is A:
; DOS function and subfunction, the value of AX.
DOS_DRIVE_MAP equ 440Eh                 ; BL = drive, 1 is A:
; DOS error codes.
DOS_INVALID_FUNCTION equ 1
DOS_INVALID_DRIVE equ 0Fh

DRIVES_TEXT segment word public 'CODE'
assume cs:DRIVES_TEXT,ds:DGROUP
public _drive_initialize,_drive_is_active

; [2732:000A] void far drive_initialize(void)
; Sets file_current_drive and file_highest_drive. The second is found by
; going down from the last drive letter that DOS reports until function
; 440Eh does not answer "invalid drive". No register is changed.
; ORIGINAL: the search has no lower limit.
_drive_initialize proc c far uses ax bx dx
    mov    ah,DOS_GET_DRIVE
    int    DOS_INTERRUPT
    mov    _file_current_drive,al

    ; Selecting the current drive again changes nothing and returns the
    ; number of drive letters. DX = index of the last one.
    mov    dl,al
    mov    ah,DOS_SELECT_DRIVE
    int    DOS_INTERRUPT
    dec    al
    xor    ah,ah
    mov    dx,ax

    ; Success and every error but "invalid drive" end the search.
try_drive:
    mov    bl,dl
    inc    bl
    mov    ax,DOS_DRIVE_MAP
    int    DOS_INTERRUPT
    jnc    drive_found
    cmp    al,DOS_INVALID_DRIVE
    jne    drive_found
    dec    dx
    jmp    short try_drive

drive_found:
    mov    ax,dx
    mov    _file_highest_drive,al
    ret
_drive_initialize endp

; [2732:003B] int far drive_is_active(int drive)
; drive counts from 0 (A:). Returns 1 if the drive letter is the one in use
; for its drive. For a drive with several letters, such as a single diskette
; drive used as A: and B:, function 440Eh returns the letter in use; for a
; drive with one letter it returns 0, which also gives 1. So does an
; "invalid function" error; other errors give 0.
_drive_is_active proc c far uses bx dx, drive:word
    mov    dx,drive
    push   bx
    mov    bl,dl
    inc    bl
    mov    ax,DOS_DRIVE_MAP
    int    DOS_INTERRUPT
    pop    bx
    jnc    have_letter
    cmp    al,DOS_INVALID_FUNCTION
    je     is_active
    jmp    short not_active

    ; AL is 0, or the letter in use counted from 1 (A:).
have_letter:
    cmp    al,0
    je     is_active
    dec    al
    cmp    al,dl
    je     is_active

not_active:
    mov    ax,0
    jmp    short active_done
is_active:
    mov    ax,1
active_done:
    ret
_drive_is_active endp

DRIVES_TEXT ends
end
