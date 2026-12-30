; The key number that goes with a character: the shortcut key of a button
; from the first letter of its text.
;
; Segment 2806, directory row 84, 0004..00E5 of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical. The segment begins here with the table; the bytes
; 2806:0000..0003 come before it and belong to row 82 and to the
; alignment.
;
; Key numbers are explained at the head of keyboard.asm. This is the way
; back from input_translate there: from a character, or from the code
; 80h..FFh that a key without a character gets, to the key.
UI_SHORTCUT_TEXT segment byte public 'CODE'
assume cs:UI_SHORTCUT_TEXT
public _ui_shortcut_keys, _ui_shortcut_translate

; [2806:0004] Character 00h..CDh to key number; 0: no key. Both letters
; of a key give the same number, so do the signs with and without Shift.
; Of the signs that are on the keypad too, '*', '+' and '/' give the
; keypad key, '-' and '.' the other one.
; DEFECT: '?' gives 65, the left mouse button, and not 55, its key.
_ui_shortcut_keys label byte
    ; 00: control codes: 08h Backspace, 09h Tab, 0Dh Enter
    db     0,0,0,0,0,0,0,0,15,16,0,0,0,43,0,0
    ; 10: 1Bh Escape
    db     0,0,0,0,0,0,0,0,0,0,0,110,0,0,0,0
    ; 20: space ! " # $ % & ' ( ) * + , - . /
    db     61,2,41,4,5,6,8,41,10,11,100,106,53,12,54,95
    ; 30: 0 1 2 3 4 5 6 7 8 9 : ; < = > ?
    db     11,2,3,4,5,6,7,8,9,10,40,40,53,13,54,65
    ; 40: @ A..O
    db     3,31,50,48,33,19,34,35,36,24,37,38,39,52,51,25
    ; 50: P..Z [ \ ] ^ _
    db     26,17,20,32,21,23,49,18,47,22,46,27,29,28,7,12
    ; 60: ` a..o
    db     1,31,50,48,33,19,34,35,36,24,37,38,39,52,51,25
    ; 70: p..z { | } ~, no key
    db     26,17,20,32,21,23,49,18,47,22,46,27,29,28,1,0
    ; 80: 8Fh is Alt+F10
    db     0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,121
    ; 90: Alt+F9..F1, Ctrl+F10..F4
    db     120,119,118,117,116,115,114,113,112,121,120,119,118,117,116,115
    ; A0: Ctrl+F3..F1, Shift+F10..F1, Delete, Insert, Page Down
    db     114,113,112,121,120,119,118,117,116,115,114,113,112,76,75,86
    ; B0: Down, End, -, Right, keypad 5, Left, -, Page Up, Up, Home, -,
    ;     -, F10..F7
    db     84,81,0,89,97,79,0,85,83,80,0,0,121,120,119,118
    ; C0: F6..F1, then the keys 41h..48h, of which 41h and 42h are the
    ;     mouse buttons
    db     117,116,115,114,113,112,65,66,67,68,69,70,71,72

; [2806:00D2] int far ui_shortcut_translate(int character)
; The key number for a character; the high byte of the argument comes
; back as it was. Keeps BX.
; ORIGINAL: the character is not checked against the end of the table:
; CEh..E0h read the bytes of this routine and E1h..FFh those behind it.
arg_character    equ 06h

_ui_shortcut_translate proc far
    push   bp
    mov    bp,sp
    push   bx
    mov    bx,[bp+arg_character]
    mov    ah,bh
    xor    bh,bh
    mov    al,cs:[bx+_ui_shortcut_keys]
    pop    bx
    pop    bp
    retf
_ui_shortcut_translate endp
UI_SHORTCUT_TEXT ends
end
