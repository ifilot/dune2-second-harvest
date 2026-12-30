; Text output through DOS.
;
; Directory row 77, [2719:000C] to 2719:002B, one original source file; the
; name is assigned, not historical. The file is one routine.
; Build: TASM.
.8086

DOS_INTERRUPT equ 21h
DOS_CONSOLE_IO equ 06h                  ; DL = character to write

CONSOLE_MESSAGE_TEXT segment word public 'CODE'
assume cs:CONSOLE_MESSAGE_TEXT
public _dos_print

; [2719:000C] void far dos_print(const char far *message)
; Writes a text that ends with a 0 byte, character by character, with DOS
; function 06h, which does not check for Ctrl-C. No register is changed;
; the direction flag is left clear.
; ORIGINAL: for the character FFh that function reads the keyboard instead
; of writing.
_dos_print proc c far uses ax di ds dx si, message:dword
    cld
    lds    si,message
next_character:
    lodsb
    or     al,al
    jz     message_done
    mov    dl,al
    mov    ah,DOS_CONSOLE_IO
    int    DOS_INTERRUPT
    jmp    short next_character
message_done:
    ret
_dos_print endp

CONSOLE_MESSAGE_TEXT ends
end
