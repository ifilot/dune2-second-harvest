; The keyboard and the input queue: the interrupt that turns scan codes
; into key words, the queue of key and mouse button events, the routines
; that read it, the translation of a key into a character, moving the
; pointer with the keypad, and the recording and replay of input.
;
; Segment 2814, directory row 85, 0006..0F97 of the resident image; one
; original source file, written by hand. The names are assigned, not
; historical.
;
; THE KEY WORD. All events are one word: the key number in the low byte,
; what was held with it in the high byte.
;   00FFh  key number (below)
;   0100h  KEY_SHIFT      Shift; reversed by Caps Lock for a letter and
;                         by Num Lock for a digit of the keypad
;   0200h  KEY_CTRL       either Ctrl key
;   0400h  KEY_ALT        either Alt key
;   0800h  KEY_RELEASED   the key or button was let go
;   8000h                 never set here; input_translate gives 0 for a
;                         word that has it. The widget code (widget.c)
;                         marks its own results with it
; A mouse button follows the same form: 0041h is the left button going
; down, 0841h the same button going up.
;
; KEY NUMBERS name the place of a key on the keyboard, not a scan code
; and not a character. The left column is the number of the first key.
;   01h  ` 1 2 3 4 5 6 7 8 9 0 - =     0Fh  Backspace
;   10h  Tab q w e r t y u i o p [ ] \ (1Dh)
;   1Eh  Caps Lock, a s d f g h j k l ; ' (29h)      2Bh  Enter
;   2Ch  left Shift     2Eh  z x c v b n m , . / (37h)
;   39h  right Shift    3Ah  left Ctrl    3Ch  left Alt   3Dh  Space
;   3Eh  right Alt      40h  right Ctrl
;   4Bh  Insert     4Ch  Delete   4Fh  Left    50h  Home   51h  End
;   53h  Up         54h  Down     55h  Page Up 56h  Page Down
;   59h  Right
;   5Ah  Num Lock   keypad: 5Bh 7   5Ch 4   5Dh 1   5Fh /   60h 8
;        61h 5   62h 2   63h 0   64h *   65h 9   66h 6   67h 3   68h .
;        69h -   6Ah +   6Ch Enter
;   6Eh  Escape     70h..7Bh  F1..F12
;   7Ch  Print Screen   7Dh  Scroll Lock
; Numbers that are no key:
;   2Dh  KEY_NONE         no key, only a place of the pointer
;   41h  KEY_MOUSE_LEFT   the left mouse button
;   42h  KEY_MOUSE_RIGHT  the right mouse button
;   43h, 44h              read like buttons (with a position behind the
;                         word) by input_consume_record and the replay,
;                         where 43h is bit 2 of the held buttons; the
;                         program has no code that makes one
;   7Fh  KEY_UNKNOWN      a scan code without a key
;   80h  KEY_ACKNOWLEDGE  the byte FAh, with which the keyboard answers
; In the queue 41h and 42h are followed by two more words, the x and y of
; the pointer at the time of the event.
;
; WHERE KEYS ARE TRANSLATED
;   scan code to key number       _input_irq9, with input_scan_to_key,
;                                 or for a code behind E0h
;                                 input_extended_scans and
;                                 input_enhanced_numbers
;   cursor keys to keypad keys    _input_remap_helper, unless the option
;                                 INPUT_ENHANCED_KEYS is on: Up (53h)
;                                 becomes keypad 8 (60h) and so on
;   key word to character         input_translate_ax (C: input_translate)
;   character to key number       ui_shortcut_translate, keyxlat.asm
; A key without a character gets 256 minus the second byte the BIOS
; gives for it: F1 is C5h, Up B8h.
;
; THE OPTION BITS, _input_flags (input_flags_add, input_flags_remove)
;   0001h  INPUT_REPEATS         queue the repeats of a held key too
;   0002h  INPUT_ENHANCED_KEYS   leave the keys only an enhanced
;                                keyboard has as they are
;   0004h  INPUT_KEYS_TO_BIOS    give every key but Pause (0080h) to the
;                                BIOS as well
;   0800h  INPUT_RELEASES        queue keys let go too, not only keys
;                                pressed (buttons always do both)
;   1000h  INPUT_KEYPAD_MOUSE    the keypad moves the pointer, keypad 0
;                                and . are the buttons; mousedrv.asm
;                                then reports no buttons
;   2000h  INPUT_ENTER_CLICKS    with 1000h: Enter, Space and keypad
;                                Enter are the left button too
;   0200h  INPUT_KEYPAD_CURSOR   the keypad gives cursor codes whatever
;                                Num Lock says (but see 026E)
;   the others pass one group of keys to the BIOS:
;   0008h  Ctrl+S                0010h  Ctrl+Alt with - or +
;   0020h  Ctrl+C                0040h  Scroll Lock
;   0080h  Pause, Ctrl+Num Lock  0100h  no effect, see 0038
;   0400h  Alt+Tab, Alt+Escape, Ctrl+Escape
; The program starts with 0011h, initialize_game removes 0DEEh, main adds
; 3000h when there is no mouse, the text entry (textedit.c) turns 0002h
; on and 2000h off while it runs and leaves 2000h on afterwards, also
; when it was off. The help screen (menthelp.c) turns 0001h on, and off
; at its end; a recording has 0800h on (inputrec.c).
;
; Main data (all but the first line in the code segment, through CS)
;   _input_flags, recording_*   options, state of recording and replay
;   input_ring                  the queue, 128 words; two byte offsets
;                               read and write it, equal when empty
;   input_down_bits             one bit for each key number, held down
;   input_toggle_flags          Caps Lock and Num Lock
;
; How the routines relate
;   in      _input_irq9 and the mouse callback (mousedrv.asm) hand a key
;           word to _input_event_helper; that moves the pointer, or
;           queues the word with _input_enqueue_helper, keeps the down
;           bits and writes the recording.
;   out     look without waiting: _input_ascii_poll, _input_key_poll,
;           _input_ready. Take, waiting if need be: _input_key_read
;           (character), _input_event_read (character and modifiers),
;           _input_event_raw (key word as it is). _input_key_down asks for a
;           key held now.
;   replay  _input_replay_peek puts the key of the recording into the
;           queue when its time has come, _input_replay_advance reads
;           the next one.
;
; The direction flag is cleared before each string instruction, except
; in _input_remap_helper, which takes it clear from its caller.
.8086

; The option bits (input_flags); the names are those of gui.h.
INPUT_REPEATS    equ 0001h
INPUT_ENHANCED_KEYS equ 0002h
INPUT_KEYS_TO_BIOS equ 0004h
INPUT_PASS_CTRL_ALT equ 0010h           ; with - or +
INPUT_PASS_PAUSE equ 0080h
INPUT_KEYPAD_CURSOR equ 0200h
INPUT_RELEASES   equ 0800h
INPUT_KEYPAD_MOUSE equ 1000h
INPUT_ENTER_CLICKS equ 2000h

; The high byte of a key word, with the names of gui.h; AH_ is the same
; bit in a byte register.
KEY_SHIFT        equ 0100h
KEY_CTRL         equ 0200h
KEY_ALT          equ 0400h
KEY_RELEASED     equ 0800h
AH_SHIFT         equ KEY_SHIFT shr 8
AH_CTRL          equ KEY_CTRL shr 8
AH_ALT           equ KEY_ALT shr 8
AH_RELEASED      equ KEY_RELEASED shr 8

; Key numbers; those that gui.h has carry its names.
KEY_S            equ 20h
KEY_ENTER        equ 2Bh
KEY_NONE         equ 2Dh
KEY_M            equ 34h
KEY_SPACE        equ 3Dh
KEY_RIGHT_ALT    equ 3Eh
KEY_MOUSE_LEFT   equ 41h
KEY_MOUSE_RIGHT  equ 42h
KEY_BUTTON_LAST  equ 44h                ; 41h..44h bring a position
KEY_INSERT       equ 4Bh                ; first of 4Bh..6Dh, cursor keys
KEY_DELETE       equ 4Ch                ; and keypad
KEY_NUM_LOCK     equ 5Ah
KEY_PAD_7        equ 5Bh
KEY_PAD_1        equ 5Dh
KEY_PAD_8        equ 60h
KEY_PAD_5        equ 61h
KEY_PAD_2        equ 62h
KEY_PAD_0        equ 63h
KEY_PAD_9        equ 65h
KEY_PAD_3        equ 67h
KEY_PAD_DOT      equ 68h
KEY_PAD_ENTER    equ 6Ch
KEY_ESCAPE       equ 6Eh
KEY_F1           equ 70h
KEY_F10          equ 79h
KEY_F11          equ 7Ah                ; from here on no character
KEY_SCROLL_LOCK  equ 7Dh
KEY_UNKNOWN      equ 7Fh
KEY_ACKNOWLEDGE  equ 80h

; Bits of mouse_buttons.
HELD_LEFT        equ 01h
HELD_RIGHT       equ 02h

; Values of recording_mode, as in gui.h.
RECORDING_OFF    equ 00h
RECORDING_RECORD equ 01h
RECORDING_REPLAY equ 02h

; Bits of input_toggle_flags.
TOGGLE_CAPS      equ 01h
TOGGLE_NUM       equ 02h

; Bits of input_down_bits that are tested by name, each in the byte of
; its key number / 8.
DOWN_LEFT_SHIFT  equ 10h                ; key 2Ch, input_down_shift_bits
DOWN_RIGHT_SHIFT equ 02h                ; 39h, input_down_control_alt_bits
DOWN_LEFT_CTRL   equ 04h                ; 3Ah, same byte
DOWN_LEFT_ALT    equ 10h                ; 3Ch, same byte
DOWN_RIGHT_ALT   equ 40h                ; 3Eh, same byte
DOWN_ANY_ALT     equ DOWN_LEFT_ALT or DOWN_RIGHT_ALT
DOWN_RIGHT_CTRL  equ 01h                ; 40h, input_down_right_control_bits

; Sizes and limits.
RING_MASK        equ 0FFh               ; wraps a byte offset in the ring
ENHANCED_KEY_COUNT equ 10h              ; rows of the three tables at 0080
SPECIAL_KEY_BYTES equ 22h               ; 17 words, table at 0038
FILTERED_KEY_COUNT equ 0Bh              ; bytes, table at 0262
SCAN_HISTORY_MASK equ 0Fh
SCREEN_X_MAX     equ 013Fh              ; 319
SCREEN_Y_MAX     equ 0C7h               ; 199

; The BIOS data the keyboard keeps in segment 40h.
BIOS_DATA_SEGMENT equ 040h
BIOS_SHIFT_STATE equ 017h
BIOS_CAPS_ON     equ 40h
BIOS_NUM_ON      equ 20h
BIOS_LEFT_SHIFT  equ 02h
BIOS_RIGHT_SHIFT equ 01h
BIOS_KEYS_HELD   equ 018h               ; bit 0 left Ctrl, bit 1 left Alt
BIOS_KEYBOARD_STATE equ 096h
BIOS_ENHANCED    equ 10h                ; an enhanced keyboard is there
BIOS_RIGHT_ALT   equ 08h
BIOS_RIGHT_CTRL  equ 04h
BIOS_AFTER_E0    equ 02h                ; the last scan code was E0h
BIOS_AFTER_E1    equ 01h                ; the last scan code was E1h

; The hardware and DOS.
KEYBOARD_DATA_PORT equ 060h
KEYBOARD_CONTROL_PORT equ 061h          ; bit 7 pulsed: scan code taken
KEYBOARD_TAKEN   equ 080h
PIC_COMMAND      equ 020h
PIC_END_INTERRUPT equ 020h
SCAN_PREFIX_E0   equ 0E0h
SCAN_PREFIX_E1   equ 0E1h               ; Pause: E1 and two more bytes
SCAN_ACKNOWLEDGE equ 07Ah               ; FAh without bit 7
SCAN_RELEASED    equ 080h
DOS_INT          equ 021h
DOS_GET_KEYBOARD_VECTOR equ 03509h      ; interrupt 9
DOS_SET_KEYBOARD_VECTOR equ 02509h
DOS_GET_CTRL_C_VECTOR equ 03523h        ; interrupt 23h
DOS_SET_CTRL_C_VECTOR equ 02523h

_DATA segment word public 'DATA'
extrn _mouse_x:word,_mouse_y:word
public _effects_enabled,_music_enabled,_input_flags
public _recording_mode,_recording_file

; The initialized data of this file, DS:671A..672C. C knows the words
; from recording_key on as replay_key, replay_delay, replay_x, replay_y
; and replay_empty (end of the file).
_effects_enabled label word             ; [DS:671A] 0: no sound effects
effects_enabled  dw 1
_music_enabled label word               ; [DS:671C] 0: no music
music_enabled    dw 1
; [DS:671E] the option bits
_input_flags     dw INPUT_REPEATS or INPUT_PASS_CTRL_ALT
_recording_mode label byte              ; [DS:6720] RECORDING_
recording_mode   db RECORDING_OFF
_recording_file label word              ; [DS:6721] file handle, -1: none
recording_file   dw -1
recording_key    dw 0                   ; [DS:6723] last key word taken, or
                                        ; the next one of the replay
recording_delay  dw 0                   ; [DS:6725] its ticks after the one
                                        ; before
recording_x      dw 0                   ; [DS:6727] pointer of that event
recording_y      dw 0                   ; [DS:6729]
recording_failed dw 0                   ; [DS:672B] 1: the replay has ended
_DATA ends
DGROUP group _DATA

extrn _file_read:far,_file_write:far
extrn _recording_control:far,_mouse_refresh:far
extrn _mouse_hide_unlocked:far,_mouse_show_unlocked:far

; Variables of other files in DGROUP.
_DATA segment word public 'DATA'
extrn _mouse_lock:word                  ; [DS:676E] pointer services busy
extrn _mouse_click_x:word               ; [DS:6774]
extrn _mouse_click_y:word               ; [DS:6776] place of the last button
                                        ; event read
extrn _mouse_buttons:byte               ; [DS:67A9] held, bit 0 left, bit 1
                                        ; right
extrn _recording_ticks:word             ; [DS:6DB6] ticks since the last
                                        ; recorded event
extrn _file_activity:byte               ; [DS:8F46] a file call runs
_DATA ends

INPUT_TEXT segment word public 'CODE'
assume cs:INPUT_TEXT, ds:DGROUP
public _input_translate, _input_remap_helper
public _input_flags_add, _input_flags_remove
public _input_replay_peek, _input_replay_advance
public _input_ascii_poll, _input_key_poll, _input_ready
public _input_queue_reset, _input_consume_record
public _input_key_read, _input_event_read, _input_event_raw
public _input_key_down, _input_modifiers_ax
public _input_initialize, _input_enqueue_helper
public _input_event_helper, _input_irq9, _input_ctrl_c
public _input_shutdown

; [2814:0006] Pixels the pointer goes for one press of a keypad key, by
; direction -1, 0, 1: three bytes plain, three with Shift.
input_motion_scale:
    db     0ffh,000h,001h               ; -1, 0, 1
    db     0f0h,000h,010h               ; -16, 0, 16

; [2814:000C] Where Ctrl with a keypad key puts the pointer: x and y for
; each of the eight directions, clockwise from up, and the centre.
; initialize_game writes its own nine points over these.
public _input_jump_points
_input_jump_points label word
input_direction_x:
    db     0a0h,000h                    ; 0 up            160,   0
input_direction_y:
    db     000h,000h
    db     03fh,001h,000h,000h          ; 1 up right      319,   0
    db     03fh,001h,045h,000h          ; 2 right         319,  69
    db     03fh,001h,089h,000h          ; 3 down right    319, 137
    db     0a0h,000h,089h,000h          ; 4 down          160, 137
    db     000h,000h,089h,000h          ; 5 down left       0, 137
    db     000h,000h,045h,000h          ; 6 left            0,  69
    db     000h,000h,000h,000h          ; 7 up left         0,   0
    db     0a0h,000h,045h,000h          ; 8 centre        160,  69

; [2814:0030] Bit n of a byte.
input_bit_masks label byte
    db     001h,002h,004h,008h,010h,020h,040h,080h

; [2814:0038] 17 key words the interrupt passes to the BIOS as well when
; an option bit is set (low byte first), and the 17 option bits.
; DEFECT: the search takes a hit on the last word for no hit, so the
; bit 0100h of Print Screen has no effect; and key 00h, with 0100h too,
; is never made.
input_special_keys:
    db     020h,002h,020h,003h          ; Ctrl+S, with Shift
    db     00ch,006h,00dh,007h          ; Ctrl+Alt+-, Ctrl+Alt+Shift+=
    db     06ah,006h,069h,006h          ; Ctrl+Alt+keypad +, -
    db     030h,002h,030h,003h          ; Ctrl+C, with Shift
    db     07dh,000h,07dh,001h          ; Scroll Lock, with Shift
    db     05ah,002h,05ah,003h          ; Ctrl+Num Lock, with Shift
    db     000h,002h                    ; Ctrl+key 00h
    db     010h,004h                    ; Alt+Tab
    db     06eh,004h,06eh,002h          ; Alt+Escape, Ctrl+Escape
    db     07ch,000h                    ; Print Screen
; [2814:005A]
input_special_masks:
    db     008h,000h,008h,000h
    db     010h,000h,010h,000h
    db     010h,000h,010h,000h
    db     020h,000h,020h,000h
    db     040h,000h,040h,000h
    db     080h,000h,080h,000h
    db     000h,001h
    db     000h,004h
    db     000h,004h,000h,004h
    db     000h,001h

; [2814:007C] Far pointer to a routine the interrupt calls for Escape,
; pressed or let go; none while the segment is 0. No code of the program
; sets it.
input_escape_callback:
    dw     0
input_escape_segment:
    dw     0

; [2814:0080] The keys only an enhanced keyboard has, three tables side
; by side: the scan code behind E0h, the key number, and the key of the
; older keyboard in the same role.
; DEFECT: a hit on the last column counts as no hit; it is
; Ctrl+Break, whose code E0h 46h is swallowed for that reason.
;   columns: right Alt, right Ctrl, Insert, Delete, Left, Home, End, Up;
;            Down, Page Up, Page Down, Right, keypad /, keypad Enter,
;            Print Screen, Ctrl+Break
input_extended_scans:
    db     038h,01dh,052h,053h,04bh,047h,04fh,048h
    db     050h,049h,051h,04dh,035h,01ch,037h,046h
input_enhanced_numbers:
    db     03eh,040h,04bh,04ch,04fh,050h,051h,053h
    db     054h,055h,056h,059h,05fh,06ch,07ch,000h
input_original_numbers:
    db     03ch,03ah,063h,068h,05ch,05bh,05dh,060h
    db     062h,065h,067h,066h,037h,02bh,07ch,000h

; [2814:00B0] 1: the BIOS reports an enhanced keyboard. It must follow
; the table: _input_remap_helper counts back from here.
input_enhanced_keyboard:
    db     0

; [2814:00B1] The queue: 128 words, then the byte offsets at which the
; next word is read and written. One word always stays free.
input_ring:
    dw     128 dup (0)
input_read_index:
    dw     0
input_write_index:
    dw     0

; [2814:01B5] A copy of _input_flags, taken when a routine starts; the
; lock state, brought up to date by the interrupt; the copy of it that
; the translation uses, taken by the routines that poll or read a
; character.
input_cached_flags:
    dw     0
input_toggle_flags:
    dw     0
input_cached_toggles:
    dw     0

; [2814:01BB] Scan code 00h..58h to key number. ORIGINAL: a higher code
; is not refused; it reads the tables behind.
input_scan_to_key:
    db     07fh,06eh,002h,003h,004h,005h,006h,007h ; 00: -, Escape, 1..6
    db     008h,009h,00ah,00bh,00ch,00dh,00fh,010h ; 08: 7..0 - = Bksp Tab
    db     011h,012h,013h,014h,015h,016h,017h,018h ; 10: q..i
    db     019h,01ah,01bh,01ch,02bh,03ah,01fh,020h ; 18: o p [ ] Enter Ctrl a s
    db     021h,022h,023h,024h,025h,026h,027h,028h ; 20: d..l ;
    db     029h,001h,02ch,01dh,02eh,02fh,030h,031h ; 28: ' ` Shift \ z..v
    db     032h,033h,034h,035h,036h,037h,039h,064h ; 30: b..m , . / Shift pad *
    db     03ch,03dh,01eh,070h,071h,072h,073h,074h ; 38: Alt Space Caps F1..F5
    db     075h,076h,077h,078h,079h,05ah,07dh,05bh ; 40: F6..F10 Num Scroll 7
    db     060h,065h,069h,05ch,061h,066h,06ah,05dh ; 48: keypad 8 9 - 4 5 6 + 1
    db     062h,067h,063h,068h,07fh,07fh,07fh,07ah ; 50: keypad 2 3 0 . F11
    db     07bh                                    ; 58: F12

; [2814:0214] One bit for each key number: the 26 letters. Caps Lock
; reverses Shift for them, and Ctrl makes control codes of them.
input_letter_keys label byte
    db     000h,000h,0FEh,087h,0FFh,0C0h,01Fh,000h
    db     000h,000h,000h,000h,000h,000h,000h,000h

; [2814:0224] The same for the digits and the point of the keypad, for
; which Num Lock reverses Shift.
input_numlock_keys label byte
    db     000h,000h,000h,000h,000h,000h,000h,000h
    db     000h,000h,000h,038h,0EFh,001h,000h,000h

; [2814:0234] One bit for each key number, set while the key or button
; is held down. The bytes with names of their own hold the Shift, Ctrl
; and Alt keys.
input_down_bits:
    dw     0
input_down_from_10h:
    dw     0
input_down_from_20h:
    db     0
input_down_shift_bits:                  ; keys 28h..2Fh
    db     0
input_down_from_30h:
    db     0
input_down_control_alt_bits:            ; keys 38h..3Fh
    db     0
input_down_right_control_bits:          ; keys 40h..4Fh
    dw     0
input_down_from_50h:
    dw     0
input_down_from_60h:
    dw     0
input_down_from_70h:
    dw     0

; [2814:0244] The last 16 scan codes, the count of interrupts passed on,
; and the place of the next scan code. Written only, never read, but for
; the place itself.
input_scan_history:
    db     16 dup (0)
input_irq_chain_count:
    dw     0
input_scan_history_index:
    dw     0

; [2814:0258] 1: the scan code before was E0h.
input_extended_prefix:
    db     0
; [2814:0259] Bytes of a Pause sequence (E1h) still to come.
input_pause_prefix:
    db     0

; [2814:025A] The vectors of interrupts 9 and 23h before the start.
input_old_irq9:
    dw     0
input_old_irq9_segment:
    dw     0
input_old_ctrl_c:
    dw     0
input_old_ctrl_c_segment:
    dw     0

; [2814:0262] Keys that are not events of their own: Caps Lock, left and
; right Shift, left Ctrl, left and right Alt, right Ctrl, Num Lock and
; the answer byte of the keyboard. The reading routines, all but
; _input_event_raw, pass over them, and the interrupt always gives them to
; the BIOS. The searches take a hit on the last byte for no hit; a search
; for 80h ends at the first.
input_filtered_keys:
    db     01eh,02ch,039h,03ah,03ch,03eh,040h,05ah
    db     080h,080h,080h

; [2814:026D] High byte of the last key word made. Written only.
input_last_modifiers:
    db     0

; [2814:026E] near; key word in AX, its character in AX.
; AL is the character, or for a key without one 256 minus the second
; byte the BIOS gives for it (Alt+F1..F10 98h down, Ctrl A2h down, Shift
; ACh down, plain C5h down); a key with neither gives its number with
; bit 7 set, the keys 41h..4Ah their number plus 85h, which is C6h for
; the left button. AH stays as it was. For a key let go, or a word with
; bit 8000h, AX is 0. Keeps the other registers.
;
; DEFECT: it reads the option bits through DS after it has loaded DS
; with CS, so it gets the word at 2814:671E, which is in a table of
; another file (0 in the program file), and not _input_flags;
; INPUT_KEYPAD_CURSOR is not seen here.
; DEFECT: with Num Lock on, a key 4Bh..59h (the cursor keys of an
; enhanced keyboard, when INPUT_ENHANCED_KEYS leaves them as they are)
; is looked up 0Fh..01h bytes in front of a table with an index that
; wraps at 256, so its character is a byte of the code further down.
input_translate_ax label near
    ; A key let go, or a word with bit 8000h, has no character.
    push   bx
    push   cx
    push   di
    push   ds
    test   ax,08000h
    jne    input_translate_zero
    test   ah,AH_RELEASED
    je     input_translate_begin

input_translate_zero:
    xor    ax,ax
    pop    ds
    pop    di
    pop    cx
    pop    bx
    ret

input_translate_begin:
    ; Copy the option bits, then sort by key number: Escape, the keys
    ; with a character table, the keypad and what lies above it.
    push   cs
    pop    ds
    push   ax
    mov    ax,word ptr ds:[_input_flags]  ; DS = CS, see above
    mov    word ptr cs:[input_cached_flags],ax
    pop    ax
    cmp    al,KEY_ESCAPE
    jne    input_translate_not_escape
    jmp    near ptr input_translate_escape

input_translate_not_escape:
    cmp    al,KEY_RIGHT_ALT
    jae    input_translate_keypad

    ; Keys 00h..3Dh: a character table. BX = key number.
    mov    bx,ax
    and    bx,03Fh
    test   ah,AH_SHIFT
    jne    input_translate_shifted
    mov    al,byte ptr cs:[bx+input_ascii_plain]
    jmp    short input_translate_control

    ; Never reached: the two tables for Caps Lock.
    mov    al,byte ptr cs:[bx+input_ascii_caps_shift]
    jmp    short input_translate_control
    mov    al,byte ptr cs:[bx+input_ascii_caps]
    jmp    short input_translate_control

input_translate_shifted:
    mov    al,byte ptr cs:[bx+input_ascii_shift]

input_translate_control:
    ; Ctrl with a letter: 1 for A up to 26 for Z.
    test   ah,AH_CTRL
    je     input_translate_done
    mov    di,bx
    and    di,07h
    mov    cl,byte ptr cs:[di+input_bit_masks]
    shr    bx,1
    shr    bx,1
    shr    bx,1
    test   byte ptr cs:[bx+input_letter_keys],cl
    je     input_translate_done
    and    al,01Fh

input_translate_done:
    jmp    short input_translate_return

input_translate_keypad:
    ; Keys 4Bh..6Dh: the cursor keys and the keypad.
    cmp    al,KEY_INSERT
    jb     input_translate_other
    cmp    al,KEY_ESCAPE
    jae    input_translate_function_key
    xor    bh,bh
    mov    bl,al
    sub    bl,KEY_INSERT
    test   word ptr cs:[input_cached_flags],INPUT_KEYPAD_CURSOR
    jne    input_translate_navigation
    test   word ptr cs:[input_cached_toggles],TOGGLE_NUM
    jne    input_translate_numeric

input_translate_navigation:
    mov    al,byte ptr cs:[bx+input_keypad_navigation]
    jmp    short input_translate_return

input_translate_numeric:
    ; BL counts from 4Bh; this table begins with key 5Ah.
    sub    bl,KEY_NUM_LOCK-KEY_INSERT
    mov    al,byte ptr cs:[bx+input_keypad_numeric]
    jmp    short input_translate_return

input_translate_function_key:
    cmp    al,KEY_F1
    jb     input_translate_high_key
    cmp    al,KEY_F10
    ja     input_translate_high_key

    ; F1 to F10: BH = the code of F1, which the modifiers decide, and
    ; the codes go down from there.
    mov    bl,al
    sub    bl,KEY_F1
    mov    bh,0C5h                      ; plain
    test   ah,AH_SHIFT or AH_CTRL or AH_ALT
    je     input_translate_function_result
    mov    bh,098h                      ; Alt
    test   ah,AH_ALT
    jne    input_translate_function_result
    mov    bh,0A2h                      ; Ctrl
    test   ah,AH_CTRL
    jne    input_translate_function_result
    mov    bh,0ACh                      ; Shift

input_translate_function_result:
    sub    bh,bl
    mov    al,bh
    jmp    short input_translate_return

input_translate_other:
    ; 41h..4Ah, the mouse buttons first: C6h and on.
    cmp    al,KEY_MOUSE_LEFT
    jb     input_translate_high_key
    add    al,085h
    jmp    short input_translate_return

input_translate_high_key:
    ; No character: the key number with bit 7 set.
    or     al,080h
    jmp    short input_translate_return

input_translate_escape:
    mov    al,01Bh

input_translate_return:
    pop    ds
    pop    di
    pop    cx
    pop    bx
    ret

; [2814:034C] Characters by key number 00h..3Dh. A row holds the keys
; 00h..0Fh, 10h..1Fh, 20h..2Fh and 30h..3Dh.
input_ascii_plain label byte
    db     000h,060h,031h,032h,033h,034h,035h,036h
    db     037h,038h,039h,030h,02Dh,03Dh,000h,008h
    db     009h,071h,077h,065h,072h,074h,079h,075h
    db     069h,06Fh,070h,05Bh,05Dh,05Ch,000h,061h
    db     073h,064h,066h,067h,068h,06Ah,06Bh,06Ch
    db     03Bh,027h,000h,00Dh,000h,02Dh,07Ah,078h
    db     063h,076h,062h,06Eh,06Dh,02Ch,02Eh,02Fh
    db     000h,000h,000h,000h,000h,020h

; [2814:038A] The same with Shift.
input_ascii_shift label byte
    db     000h,07Eh,021h,040h,023h,024h,025h,05Eh
    db     026h,02Ah,028h,029h,05Fh,02Bh,000h,008h
    db     009h,051h,057h,045h,052h,054h,059h,055h
    db     049h,04Fh,050h,07Bh,07Dh,07Ch,000h,041h
    db     053h,044h,046h,047h,048h,04Ah,04Bh,04Ch
    db     03Ah,022h,000h,00Dh,000h,02Dh,05Ah,058h
    db     043h,056h,042h,04Eh,04Dh,03Ch,03Eh,03Fh
    db     000h,000h,000h,000h,000h,020h

; [2814:03C8] For Caps Lock with Shift: input_ascii_shift with small
; letters. The instruction that reads it is never reached; the program
; turns AH_SHIFT round for the keys of input_letter_keys instead.
input_ascii_caps_shift label byte
    db     000h,07Eh,021h,040h,023h,024h,025h,05Eh
    db     026h,02Ah,028h,029h,05Fh,02Bh,000h,008h
    db     009h,071h,077h,065h,072h,074h,079h,075h
    db     069h,06Fh,070h,07Bh,07Dh,07Ch,000h,061h
    db     073h,064h,066h,067h,068h,06Ah,06Bh,06Ch
    db     03Ah,022h,000h,00Dh,000h,02Dh,07Ah,078h
    db     063h,076h,062h,06Eh,06Dh,03Ch,03Eh,03Fh
    db     000h,000h,000h,000h,000h,020h

; [2814:0406] For Caps Lock alone: input_ascii_plain with capital
; letters. Never reached either.
input_ascii_caps label byte
    db     000h,060h,031h,032h,033h,034h,035h,036h
    db     037h,038h,039h,030h,02Dh,03Dh,000h,008h
    db     009h,051h,057h,045h,052h,054h,059h,055h
    db     049h,04Fh,050h,05Bh,05Dh,05Ch,000h,041h
    db     053h,044h,046h,047h,048h,04Ah,04Bh,04Ch
    db     03Bh,027h,000h,00Dh,000h,02Dh,05Ah,058h
    db     043h,056h,042h,04Eh,04Dh,02Ch,02Eh,02Fh
    db     000h,000h,000h,000h,000h,020h

; [2814:0444] Keys 4Bh..6Dh as cursor keys: 256 minus the BIOS code, or
; the sign of the key.
input_keypad_navigation label byte
    db     0AEh,0ADh,000h,000h,0B5h,0B9h,0B1h,000h ; 4B: Insert, Delete, -, -,
                                                   ;     Left, Home, End, -
    db     0B8h,0B0h,0B7h,0AFh,000h,000h,0B3h,000h ; 53: Up, Down, Page Up,
                                                   ;     Page Down, -, -,
                                                   ;     Right, Num Lock
    db     0B9h,0B5h,0B1h,000h,02Fh,0B8h,0B4h,0B0h ; 5B: keypad 7 4 1 - / 8 5 2
    db     0AEh,02Ah,0B7h,0B3h,0AFh,0ADh,02Dh,02Bh ; 63: keypad 0 * 9 6 3 . - +
    db     000h,0Dh,000h                           ; 6B: -, keypad Enter, -

; [2814:0467] Keys 5Ah..6Dh with Num Lock on.
input_keypad_numeric label byte
    db     000h,037h,034h,031h,000h,02Fh,038h,035h ; 5A: -, 7 4 1 - / 8 5
    db     032h,030h,02Ah,039h,036h,033h,02Eh,02Dh ; 62: 2 0 * 9 6 3 . -
    db     02Bh,000h,0Dh,000h                      ; 6A: +, -, Enter, -

; [2814:047B] unsigned far input_translate(unsigned key)
; The character of a key word, see input_translate_ax.
arg_translate_key equ 06h

_input_translate proc far
    push   bp
    mov    bp,sp
    mov    ax,word ptr [bp+arg_translate_key]
    call   near ptr input_translate_ax
    pop    bp
    retf
_input_translate endp

; [2814:0486] far, called with a key word on the stack, also from inside
; this file with push cs and a near call; DS = DGROUP.
; Returns in AX the key word with a key only an enhanced keyboard has
; replaced by the key of the older keyboard in the same role (table at
; 0080): the cursor keys become keypad keys, right Ctrl and Alt the left
; ones. With INPUT_ENHANCED_KEYS the word comes back as it was.
arg_remap_key    equ 06h

_input_remap_helper label near
    push   bp
    mov    bp,sp
    push   cx
    push   es
    push   di
    mov    ax,word ptr [bp+arg_remap_key]
    test   word ptr ds:[_input_flags],INPUT_ENHANCED_KEYS
    jne    input_remap_done
    mov    cx,ENHANCED_KEY_COUNT
    push   cs
    pop    es
    mov    di,offset input_enhanced_numbers

    ; CX = the rows behind the hit. The byte after the third table less
    ; CX and 1 is the same row of that table.
    repne scasb
    jcxz   input_remap_done
    mov    di,offset input_enhanced_keyboard
    dec    di
    sub    di,cx
    mov    al,byte ptr es:[di]

input_remap_done:
    pop    di
    pop    es
    pop    cx
    pop    bp
    retf

; [2814:04B1] int far input_flags_add(int flags)
; Turns option bits on and returns all of them. When INPUT_RELEASES is
; on afterwards, whoever asked for it, all keys count as up.
arg_add_flags    equ 06h

_input_flags_add proc far
    push   bp
    mov    bp,sp
    mov    ax,[bp+arg_add_flags]
    or     word ptr _input_flags,ax
    mov    ax,_input_flags
    test   ax,INPUT_RELEASES
    jz     flags_add_return

    ; All keys up. (DS = CS is not used.)
    push   ax
    push   ds
    push   cs
    pop    ds
    xor    ax,ax
    mov    word ptr cs:[input_down_bits],ax
    mov    word ptr cs:[input_down_bits+2],ax
    mov    word ptr cs:[input_down_bits+4],ax
    mov    word ptr cs:[input_down_bits+6],ax
    mov    word ptr cs:[input_down_bits+8],ax
    mov    word ptr cs:[input_down_bits+10],ax
    mov    word ptr cs:[input_down_bits+12],ax
    mov    word ptr cs:[input_down_bits+14],ax
    pop    ds
    pop    ax

flags_add_return:
    pop    bp
    retf
_input_flags_add endp

; [2814:04ED] int far input_flags_remove(int flags)
; Turns option bits off and returns the others.
arg_remove_flags equ 06h

_input_flags_remove proc far
    push   bp
    mov    bp,sp
    mov    ax,[bp+arg_remove_flags]
    not    ax
    and    word ptr _input_flags,ax
    mov    ax,_input_flags
    pop    bp
    retf
_input_flags_remove endp

; [2814:04FE] near, DS = DGROUP. In a replay: put the next recorded key
; word at the place the queue is read, or 0 while its time has not come
; or when the recording has ended, and return the same in AX. A recorded
; KEY_NONE is not given out: when its time has come the next record is
; read and the result is 0. (The pointer was moved when the KEY_NONE
; itself was read.)
; Outside a replay it does nothing and AX stays as it was.
_input_replay_peek proc near
    cmp    byte ptr ds:[recording_mode],RECORDING_OFF
    je     replay_peek_return
    cmp    byte ptr ds:[recording_mode],RECORDING_RECORD
    je     replay_peek_return
    cmp    word ptr ds:[recording_failed],00h
    jne    replay_peek_zero
    mov    ax,word ptr ds:[recording_delay]
    cmp    word ptr _recording_ticks,ax
    jb     replay_peek_zero
    mov    ax,word ptr ds:[recording_key]
    cmp    al,KEY_NONE
    jne    replay_peek_store
    call   near ptr _input_replay_advance

replay_peek_zero:
    mov    ax,0000h

replay_peek_store:
    push   di
    mov    di,word ptr cs:[input_read_index]
    mov    word ptr cs:[di+input_ring],ax
    pop    di

replay_peek_return:
    ret
_input_replay_peek endp

; [2814:0536] near, DS = DGROUP; keeps the registers it uses. In a
; replay: read the next record into recording_key and recording_delay
; and carry out its side effects: the down bit of the key, for a button
; the held buttons, and for a button or KEY_NONE the place of the
; pointer. When the recording is at its end, or cannot be read, the
; replay is stopped.
_input_replay_advance proc near
    push   ax
    push   bx
    push   cx
    push   di
    cmp    byte ptr ds:[recording_mode],RECORDING_OFF
    jne    replay_mode_nonzero
    jmp    replay_advance_return

replay_mode_nonzero:
    mov    ax,word ptr ds:[recording_key]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     replay_read_command
    jmp    replay_advance_return

replay_read_command:
    ; The first half of the record: key word and ticks.
    push   word ptr cs:[input_replay_size_high]
    push   word ptr cs:[input_replay_size]
    push   cs
    mov    ax,offset input_replay_record
    push   ax
    push   word ptr ds:[recording_file]
    call   far ptr _file_read
    add    sp,0Ah
    or     ax,ax
    jne    replay_record_loaded
    jmp    replay_read_failure

replay_record_loaded:
    mov    ax,word ptr cs:[input_replay_delay]
    mov    word ptr ds:[recording_delay],ax
    mov    ax,word ptr cs:[input_replay_key]
    mov    word ptr ds:[recording_key],ax
    cmp    al,KEY_NONE
    je     replay_after_key_record

    ; Set or clear the down bit: BL = the bit of a key pressed, 0 for
    ; one let go; BH = what clears it; DI = its byte. (The two
    ; instructions with CL before the AND have no effect.)
    mov    bx,0101h
    test   ah,AH_RELEASED
    je     replay_bit_ready
    xor    bl,bl

replay_bit_ready:
    push   ax
    xor    ah,ah
    mov    di,ax
    shr    di,1
    shr    di,1
    shr    di,1
    mov    cl,al
    and    cl,07h
    shl    bx,cl
    not    bh
    mov    cl,byte ptr cs:[di+input_down_bits]
    and    cl,bl
    and    byte ptr cs:[di+input_down_bits],bh
    or     byte ptr cs:[di+input_down_bits],bl
    pop    ax

    ; 41h..43h also change the held buttons, bit 0 to 2.
    cmp    al,KEY_MOUSE_LEFT
    jb     replay_reset
    cmp    al,KEY_BUTTON_LAST
    ja     replay_reset
    sub    al,KEY_MOUSE_LEFT
    cmp    al,02h
    ja     replay_after_key_record
    and    ah,AH_RELEASED
    mov    cl,03h
    shr    ah,cl
    xor    ah,01h
    mov    cl,al
    mov    al,01h
    shl    ah,cl
    shl    al,cl
    not    al
    and    byte ptr _mouse_buttons,al
    or     byte ptr _mouse_buttons,ah

replay_after_key_record:
    ; The second half: the place of the pointer.
    push   word ptr cs:[input_replay_size_high]
    push   word ptr cs:[input_replay_size]
    push   cs
    mov    ax,offset input_replay_record
    add    ax,04h
    push   ax
    push   word ptr ds:[recording_file]
    call   far ptr _file_read
    add    sp,0Ah
    or     ax,ax
    je     replay_read_failure
    mov    ax,word ptr cs:[input_replay_mouse_x]
    mov    word ptr ds:[recording_x],ax
    mov    word ptr ds:[_mouse_x],ax
    mov    ax,word ptr cs:[input_replay_mouse_y]
    mov    word ptr ds:[recording_y],ax
    mov    word ptr ds:[_mouse_y],ax
    call   far ptr _mouse_refresh

replay_after_mouse_update:
replay_reset:
    mov    word ptr _recording_ticks,0000h
    jmp    short replay_advance_return

replay_read_failure:
    mov    word ptr ds:[recording_failed],0001h

    ; Stop. The routine takes a file name too, not used for this.
    mov    ax,0000h
    push   ax
    call   far ptr _recording_control
    add    sp,02h

replay_advance_return:
    pop    di
    pop    cx
    pop    bx
    pop    ax
    ret
_input_replay_advance endp

; [2814:0639] The length of half a record, 4, as a long; then room for
; one record: key word, ticks since the last one, and for KEY_NONE and
; the buttons x and y.
input_replay_size label word
    dw     0004h
input_replay_size_high label word
    dw     0000h
input_replay_record label word
input_replay_key label word
    dw     0000h
input_replay_delay label word
    dw     0000h
input_replay_mouse_x label word
    dw     0000h
input_replay_mouse_y label word
    dw     0000h

; [2814:0645] int far input_ascii_poll(void)
; The character of the next event, which stays in the queue, or 0; it
; does not wait. Events without a character are taken out on the way:
; Shift, Ctrl, Alt and the lock keys, everything let go, and the keys
; from F11 on. A mouse button going down counts (C6h or C7h).
; DEFECT: in a replay an event that is taken out here moves the read
; offset only; the replay does not go on to its next key. The loop then
; looks at whatever old word is next in the ring. input_key_poll does the
; same.
_input_ascii_poll proc far
    push   cx
    push   es
    push   di
    push   si
    pushf
    call   near ptr _input_replay_peek
    cld
    mov    ax,cs
    mov    es,ax

input_ascii_poll_loop:
    ; Is there an event? In a replay always: the peek put one there.
    cli
    mov    ax,word ptr cs:[input_read_index]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     input_ascii_poll_have_item
    cmp    ax,word ptr cs:[input_write_index]
    je     input_ascii_poll_empty

input_ascii_poll_have_item:
    ; AX = the key word; 0 in a replay: its time has not come.
    mov    si,ax
    mov    ax,word ptr cs:[si+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_ascii_poll_filter
    or     ax,ax
    je     input_ascii_poll_ready

input_ascii_poll_filter:
    ; CX is 0 when the key is not in the list.
    mov    di,offset input_filtered_keys
    mov    cx,FILTERED_KEY_COUNT
    repne scasb
    or     cx,cx
    jne    input_ascii_poll_accept
    test   ah,AH_RELEASED
    jne    input_ascii_poll_accept
    cmp    al,KEY_F11
    jb     input_ascii_poll_ready

input_ascii_poll_accept:
    ; Out with it; a button has x and y behind it.
    cmp    al,KEY_MOUSE_LEFT
    jb     input_ascii_poll_advance
    cmp    al,KEY_BUTTON_LAST
    ja     input_ascii_poll_advance
    add    si,0004h

input_ascii_poll_advance:
    add    si,0002h
    and    si,RING_MASK
    mov    word ptr cs:[input_read_index],si
    sti
    jmp    short input_ascii_poll_loop

input_ascii_poll_empty:
    xor    ax,ax

input_ascii_poll_ready:
    ; The lock state the translation goes by.
    mov    cx,word ptr cs:[input_toggle_flags]
    mov    word ptr cs:[input_cached_toggles],cx
    sti
    or     ax,ax
    je     input_ascii_poll_done
    call   near ptr input_translate_ax
    xor    ah,ah

input_ascii_poll_done:
    popf
    pop    si
    pop    di
    pop    es
    pop    cx
    retf
_input_ascii_poll endp

; [2814:06C2] int far input_key_poll(void)
; Like input_ascii_poll, but AH keeps the modifiers of the key word, and
; a key or button let go is not taken out: it stays the next event and
; gives 0. Does not wait. DEFECT in a replay: see input_ascii_poll.
_input_key_poll proc far
    push   cx
    push   es
    push   di
    push   si
    pushf
    call   near ptr _input_replay_peek
    cld
    mov    ax,cs
    mov    es,ax

input_key_poll_loop:
    ; Is there an event? In a replay always: the peek put one there.
    cli
    mov    ax,word ptr cs:[input_read_index]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     input_key_poll_have_item
    cmp    ax,word ptr cs:[input_write_index]
    je     input_key_poll_empty

input_key_poll_have_item:
    ; AX = the key word; 0 in a replay: its time has not come.
    mov    si,ax
    mov    ax,word ptr cs:[si+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_key_poll_filter
    or     ax,ax
    je     input_key_poll_ready

input_key_poll_filter:
    ; Leave it in the queue, unless it is in the list or F11 or higher.
    ; CX is 0 when the key is not in the list.
    mov    di,offset input_filtered_keys
    mov    cx,FILTERED_KEY_COUNT
    repne scasb
    or     cx,cx
    jne    input_key_poll_accept
    or     al,al
    je     input_key_poll_accept
    cmp    al,KEY_F11
    jb     input_key_poll_ready

input_key_poll_accept:
    ; Out with it. No button gets here: 41h is not in the list.
    add    si,0002h
    and    si,RING_MASK
    mov    word ptr cs:[input_read_index],si
    sti
    jmp    short input_key_poll_loop

input_key_poll_empty:
    xor    ax,ax

input_key_poll_ready:
    ; The lock state the translation goes by.
    mov    cx,word ptr cs:[input_toggle_flags]
    mov    word ptr cs:[input_cached_toggles],cx
    sti
    or     ax,ax
    je     input_key_poll_done
    call   near ptr input_translate_ax

input_key_poll_done:
    popf
    pop    si
    pop    di
    pop    es
    pop    cx
    retf
_input_key_poll endp

; [2814:0731] int far input_ready(void)
; Nonzero when the queue holds an event; in a replay the next key word if
; its time has come. Takes nothing out.
_input_ready proc far
    pushf
    cli
    mov    ax,word ptr cs:[input_read_index]
    xor    ax,word ptr cs:[input_write_index]
    popf
    call   near ptr _input_replay_peek
    retf
_input_ready endp

; [2814:0741] void far input_queue_reset(void)
; Empties the queue. The down bits stay.
_input_queue_reset proc far
    push   ax
    pushf
    cli
    mov    ax,word ptr cs:[input_read_index]
    mov    word ptr cs:[input_write_index],ax
    popf
    pop    ax
    retf
_input_queue_reset endp

; [2814:074F] near; AX = the byte offset at which the queue is read,
; interrupts off. Takes one event out of the queue and returns its key
; word in AX, in a replay that of the recording instead (the queue is
; left alone). The key word is kept in recording_key; the position that
; comes with a button goes to recording_x and _y and for the left and
; right button to mouse_click_x and _y too.
_input_consume_record proc near
    push   ds
    push   di

    ; DI follows the queue; it becomes the new read offset at the end.
    mov    di,ax
    mov    ax,seg _DATA
    mov    ds,ax
    ; The key word, from the queue or from the recording.
    mov    ax,word ptr cs:[di+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_consume_store_command
    mov    ax,word ptr ds:[recording_key]

input_consume_store_command:
    mov    word ptr ds:[recording_key],ax
    add    di,0002h
    and    di,RING_MASK

    ; The left and the right button: x and y follow.
    cmp    al,KEY_MOUSE_LEFT
    jb     input_consume_advance
    cmp    al,KEY_MOUSE_RIGHT
    ja     input_consume_other_button
    push   ax
    mov    ax,word ptr cs:[di+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_consume_x
    mov    ax,word ptr ds:[recording_x]

input_consume_x:
    mov    word ptr ds:[recording_x],ax
    add    di,0002h
    and    di,RING_MASK
    mov    word ptr _mouse_click_x,ax
    mov    ax,word ptr cs:[di+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_consume_y
    mov    ax,word ptr ds:[recording_y]

input_consume_y:
    mov    word ptr ds:[recording_y],ax
    add    di,0002h
    and    di,RING_MASK
    mov    word ptr _mouse_click_y,ax
    pop    ax
    jmp    short input_consume_advance

input_consume_other_button:
    ; 43h and 44h: the same, but not a click.
    cmp    al,KEY_BUTTON_LAST
    ja     input_consume_advance
    push   ax
    mov    ax,word ptr cs:[di+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_consume_x_second
    mov    ax,word ptr ds:[recording_x]

input_consume_x_second:
    mov    word ptr ds:[recording_x],ax
    add    di,0002h
    and    di,RING_MASK
    mov    ax,word ptr cs:[di+input_ring]
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    jne    input_consume_y_second
    mov    ax,word ptr ds:[recording_y]

input_consume_y_second:
    mov    word ptr ds:[recording_y],ax
    add    di,0002h
    and    di,RING_MASK
    pop    ax

input_consume_advance:
    ; A replay does not use up the queue.
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     input_consume_return
    mov    word ptr cs:[input_read_index],di

input_consume_return:
    pop    di
    pop    ds
    ret
_input_consume_record endp

; [2814:07FC] int far input_key_read(void)
; Waits for a key and takes it out of the queue: its character in AL, AH
; is 0. Passes over what input_ascii_poll passes over; a mouse button
; going down ends the wait as well.
; DEFECT: in a replay the wait does not read on, so a recorded key it
; passes over would come back for ever.
_input_key_read proc far
    push   bx
    push   cx
    push   es
    push   di
    push   ds
    cld
    mov    ax,cs
    mov    es,ax

input_key_read_wait:
    cli
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     input_key_read_have_item
    mov    ax,word ptr cs:[input_read_index]
    cmp    ax,word ptr cs:[input_write_index]
    jne    input_key_read_have_item
    sti
    jmp    short input_key_read_wait

input_key_read_have_item:
    call   near ptr _input_consume_record
    mov    cx,word ptr cs:[input_toggle_flags]
    mov    word ptr cs:[input_cached_toggles],cx
    sti

    ; Neither a key of the list, nor one let go, nor F11 and higher.
    mov    di,offset input_filtered_keys
    mov    cx,FILTERED_KEY_COUNT
    repne scasb
    or     cx,cx
    jne    input_key_read_wait
    test   ah,AH_RELEASED
    jne    input_key_read_wait
    cmp    al,KEY_F11
    jae    input_key_read_wait
    call   near ptr input_translate_ax
    call   near ptr _input_replay_advance
    xor    ah,ah
    pop    ds
    pop    di
    pop    es
    pop    cx
    pop    bx
    retf
_input_key_read endp

; [2814:084D] int far input_event_read(void)
; Like input_key_read, but AH keeps the modifiers, and a key or button
; let go ends the wait with 0.
; DEFECT: DS is loaded with CS, but the recording variables are in
; DGROUP: the byte at 2814:6720, in a table of another file (0 in the
; program file), is tested in place of recording_mode, here and in
; _input_replay_advance. So neither the wait nor the step to the next
; record takes notice of a replay.
_input_event_read proc far
    push   bx
    push   cx
    push   es
    push   di
    push   ds
    cld
    mov    ax,cs
    mov    es,ax
    mov    ds,ax                        ; see DEFECT above

input_event_read_wait:
    cli
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     input_event_read_have_item
    mov    ax,word ptr cs:[input_read_index]
    cmp    ax,word ptr cs:[input_write_index]
    jne    input_event_read_have_item
    sti
    jmp    short input_event_read_wait

input_event_read_have_item:
    call   near ptr _input_consume_record
    mov    cx,word ptr cs:[input_toggle_flags]
    mov    word ptr cs:[input_cached_toggles],cx
    sti

    ; Neither a key of the list nor F11 and higher.
    mov    di,offset input_filtered_keys
    mov    cx,FILTERED_KEY_COUNT
    repne scasb
    or     cx,cx
    jne    input_event_read_wait
    cmp    al,KEY_F11
    jae    input_event_read_wait
    call   near ptr input_translate_ax
    call   near ptr _input_replay_advance
    pop    ds
    pop    di
    pop    es
    pop    cx
    pop    bx
    retf
_input_event_read endp

; [2814:0899] int far input_event_raw(void)
; Waits for an event of any kind and takes it out of the queue; returns
; the key word as it is.
_input_event_raw proc far
input_event_raw_wait:
    cli
    cmp    byte ptr ds:[recording_mode],RECORDING_REPLAY
    je     input_event_raw_have
    mov    ax,word ptr cs:[input_read_index]
    cmp    ax,word ptr cs:[input_write_index]
    jne    input_event_raw_have
    sti
    jmp    short input_event_raw_wait

input_event_raw_have:
    call   near ptr _input_consume_record
    sti
    call   near ptr _input_replay_advance
    retf
_input_event_raw endp

; [2814:08B7] int far input_key_down(int key)
; Nonzero (one bit) while the key or mouse button of that number is held
; down. A key of the enhanced keyboard is asked for as the older key in
; its role, unless INPUT_ENHANCED_KEYS is on. Modifiers in the high byte
; of the argument are ignored.
arg_down_key     equ 06h

_input_key_down proc far
    push   bp
    mov    bp,sp
    push   bx
    push   cx
    push   di
    push   ds
    call   near ptr _input_replay_peek

    ; The bit AL of the byte DI, by the number of the key.
    push   word ptr [bp+arg_down_key]
    push   cs
    call   near ptr _input_remap_helper
    add    sp,02h
    xor    ah,ah
    mov    di,ax
    mov    cl,03h
    shr    di,cl
    mov    cl,al
    and    cl,07h
    mov    al,01h
    shl    al,cl
    and    al,byte ptr cs:[di+input_down_bits]
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    bp
    retf
_input_key_down endp

; [2814:08E7] far; AX = key word. Nothing in the program calls it.
; Whether the key is held down with just the Shift, Ctrl and Alt keys of
; the key word: AH = these bits and AL = FFh if so, AX = 0 if not. The
; locks reverse Shift as in the interrupt.
_input_modifiers_ax proc far
    push   bx
    push   cx
    push   di
    mov    bx,ax
    push   ax
    push   cs
    call   near ptr _input_key_down
    add    sp,02h
    cmp    ax,0000h
    je     modifiers_return

    ; DI and CH = byte and bit of the key, for the tables of the keys
    ; the locks act on; AH collects the modifiers held.
    mov    ax,bx
    xor    ah,ah
    mov    di,ax
    shr    di,1
    shr    di,1
    shr    di,1
    mov    ch,01h
    mov    cl,al
    and    cl,07h
    shl    ch,cl

    ; Ctrl, Alt and Shift, on either side of the keyboard.
    test   byte ptr cs:[input_down_control_alt_bits],DOWN_LEFT_CTRL
    jne    modifiers_control
    test   byte ptr cs:[input_down_bits+8],DOWN_RIGHT_CTRL
    je     modifiers_no_control

modifiers_control:
    or     ah,AH_CTRL

modifiers_no_control:
    test   byte ptr cs:[input_down_control_alt_bits],DOWN_ANY_ALT
    je     modifiers_no_alt
    or     ah,AH_ALT

modifiers_no_alt:
    test   byte ptr cs:[input_down_shift_bits],DOWN_LEFT_SHIFT
    jne    modifiers_shift
    test   byte ptr cs:[input_down_control_alt_bits],DOWN_RIGHT_SHIFT
    je     modifiers_no_shift

modifiers_shift:
    or     ah,AH_SHIFT

modifiers_no_shift:
    ; Caps Lock reverses Shift for a letter, Num Lock for a digit of the
    ; keypad.
    test   word ptr cs:[input_toggle_flags],TOGGLE_CAPS
    je     modifiers_no_caps
    test   byte ptr cs:[di+input_letter_keys],ch
    je     modifiers_no_caps
    xor    ah,AH_SHIFT

modifiers_no_caps:
    test   word ptr cs:[input_toggle_flags],TOGGLE_NUM
    je     modifiers_no_numlock
    test   byte ptr cs:[di+input_numlock_keys],ch
    je     modifiers_no_numlock
    xor    ah,AH_SHIFT

modifiers_no_numlock:
    ; BH = the modifiers asked for.
    mov    al,0FFh
    cmp    ah,bh
    je     modifiers_return
    xor    ax,ax

modifiers_return:
    or     ax,ax
    pop    di
    pop    cx
    pop    bx
    retf
_input_modifiers_ax endp

; [2814:0973] void far input_initialize(void)
; Takes the state of the locks and of Shift, Ctrl and Alt from the BIOS
; and puts the handlers of this file on interrupts 9 and 23h. Keeps all
; registers.
; DEFECT: a left Alt key already held sets the down bit of key 3Bh,
; which no key has, not that of 3Ch, so it is not noticed.
_input_initialize proc far
    push   ax
    push   bx
    push   dx
    push   ds
    push   es
    mov    ax,BIOS_DATA_SEGMENT
    mov    es,ax
    mov    al,es:BIOS_SHIFT_STATE

    ; The locks.
    test   al,BIOS_CAPS_ON
    je     input_initialize_no_caps
    or     word ptr cs:[input_toggle_flags],TOGGLE_CAPS

input_initialize_no_caps:
    test   al,BIOS_NUM_ON
    je     input_initialize_no_numlock
    or     word ptr cs:[input_toggle_flags],TOGGLE_NUM

input_initialize_no_numlock:
    ; The keys held: AH = the byte of the keys 38h..3Fh, from right
    ; Shift (bit 1), left Ctrl (bit 2) and left Alt (bit 3).
    test   al,BIOS_LEFT_SHIFT
    je     input_initialize_no_left_shift
    or     byte ptr cs:[input_down_shift_bits],DOWN_LEFT_SHIFT

input_initialize_no_left_shift:
    and    al,BIOS_RIGHT_SHIFT
    shl    al,1
    mov    ah,al
    mov    al,es:BIOS_KEYS_HELD
    shl    al,1
    shl    al,1
    and    al,0Ch
    or     ah,al

    ; The keys only an enhanced keyboard has, and a scan code of more
    ; than one byte that has just begun.
    mov    al,es:BIOS_KEYBOARD_STATE
    test   al,BIOS_RIGHT_ALT
    je     input_initialize_no_right_alt
    or     ah,DOWN_RIGHT_ALT

input_initialize_no_right_alt:
    mov    byte ptr cs:[input_down_control_alt_bits],ah
    test   al,BIOS_RIGHT_CTRL
    je     input_initialize_no_right_ctrl
    or     byte ptr cs:[input_down_right_control_bits],DOWN_RIGHT_CTRL

input_initialize_no_right_ctrl:
    test   al,BIOS_AFTER_E0
    je     input_initialize_no_e0
    mov    byte ptr cs:[input_extended_prefix],01h

input_initialize_no_e0:
    test   al,BIOS_AFTER_E1
    je     input_initialize_no_e1
    mov    byte ptr cs:[input_pause_prefix],02h

input_initialize_no_e1:
    ; Keep the two vectors and set ours.
    mov    ax,DOS_GET_KEYBOARD_VECTOR
    int    DOS_INT
    mov    word ptr cs:[input_old_irq9],bx
    mov    word ptr cs:[input_old_irq9_segment],es
    mov    bx,cs
    mov    ds,bx
    mov    dx,offset _input_irq9
    mov    ax,DOS_SET_KEYBOARD_VECTOR
    int    DOS_INT
    mov    ax,DOS_GET_CTRL_C_VECTOR
    int    DOS_INT
    mov    word ptr cs:[input_old_ctrl_c],bx
    mov    word ptr cs:[input_old_ctrl_c_segment],es
    mov    bx,cs
    mov    ds,bx
    mov    dx,offset _input_ctrl_c
    mov    ax,DOS_SET_CTRL_C_VECTOR
    int    DOS_INT
    pop    es
    pop    ds
    pop    dx
    pop    bx
    pop    ax
    retf
_input_initialize endp

; [2814:0A1B] far, called with push cs and a near call; one word on the
; stack. Appends it to the queue; AX is 0, or 1 when the queue is full
; and the word was not taken. The caller has turned the interrupts off.
arg_enqueue_word equ 06h

_input_enqueue_helper label near
    push   bp
    mov    bp,sp
    push   si
    push   bx
    mov    ax,word ptr cs:[input_write_index]
    mov    si,ax
    add    ax,02h
    and    ax,RING_MASK
    cmp    word ptr cs:[input_read_index],ax
    je     input_enqueue_full
    mov    bx,word ptr [bp+arg_enqueue_word]
    mov    word ptr cs:[si+input_ring],bx
    mov    word ptr cs:[input_write_index],ax
    xor    ax,ax
    pop    bx
    pop    si
    pop    bp
    retf

input_enqueue_full:
    mov    ax,01h
    pop    bx
    pop    si
    pop    bp
    retf

; [2814:0A4C] void far input_event_helper(int key)
; Take note of an event: a key word from the interrupt, one from the
; mouse callback, or one the program makes up. In turn:
;   - with INPUT_KEYPAD_MOUSE, keypad keys (and with INPUT_ENTER_CLICKS
;     Enter and Space) become buttons and moves of the pointer; not
;     with Alt;
;   - the word is queued, a button with the place of the pointer;
;     KEY_NONE and KEY_UNKNOWN never stay in the queue, a key let go
;     only with INPUT_RELEASES, a repeat only with INPUT_REPEATS. If the
;     queue has no room for all words, none is kept and all that follows
;     is skipped;
;   - the down bit of the key is set or cleared;
;   - during a recording the event is written to the file, also one that
;     did not stay in the queue; Scroll Lock is not written.
; While recording, all events during a file call are dropped. Keeps all
; registers and the flags; the 1 or 0 put into AX at the end is lost.
arg_event_key    equ 06h
event_start      equ -02h               ; write offset before this event
event_record_size equ -04h              ; bytes to record: 4 or 8

_input_event_helper label near
    push   bp
    mov    bp,sp
    sub    sp,04h
    push   ax
    push   bx
    push   cx
    push   dx
    push   es
    push   di
    push   ds
    push   si
    pushf
    cli

    ; Copies of the option bits and of the place of the pointer.
    mov    ax,seg _input_flags
    mov    ds,ax
    mov    ax,word ptr ds:[_input_flags]
    mov    word ptr cs:[input_cached_flags],ax
    mov    ax,word ptr ds:[_mouse_x]
    mov    word ptr cs:[input_mouse_x],ax
    mov    ax,word ptr ds:[_mouse_y]
    mov    word ptr cs:[input_mouse_y],ax
    cmp    byte ptr ds:[recording_mode],RECORDING_RECORD
    jne    event_have_key
    mov    word ptr [bp+event_record_size],04h
    cmp    byte ptr _file_activity,00h
    je     event_have_key
    jmp    near ptr event_return

event_have_key:
    mov    ax,word ptr [bp+arg_event_key]
    or     ax,ax
    jne    event_key
    jmp    near ptr event_return

; [2814:0A96] The record written to the recording: key word, ticks, and
; the pointer. The pointer is worked on here in any case.
input_record_key:
    dw     0
input_record_ticks:
    dw     0
input_mouse_x:
    dw     0
input_mouse_y:
    dw     0

; [2814:0A9E] Direction (x, y) of the keys 5Bh..67h, two signed bytes
; each.
input_motion_deltas:
    db     0ffh,0ffh,0ffh,000h,0ffh,001h ; 5B: keypad 7, 4, 1
    db     000h,000h                    ; 5E: no key
    db     000h,000h                    ; 5F: keypad /, not used
    db     000h,0ffh,000h,000h,000h,001h ; 60: keypad 8, 5, 2
    db     000h,000h,000h,000h          ; 63: keypad 0, *, not used
    db     001h,0ffh,001h,000h,001h,001h ; 65: keypad 9, 6, 3

; [2814:0AB8] Index into the points at 000C by (y and 3) * 4 + (x and 3),
; so -1 stands in the last column and row. Words; the columns are x 0, 1,
; 2 (does not occur) and -1.
input_motion_directions:
    db     008h,000h,002h,000h,008h,000h,006h,000h ; y  0
    db     004h,000h,003h,000h,008h,000h,005h,000h ; y  1
    db     008h,000h,008h,000h,008h,000h,008h,000h ; y  2, does not occur
    db     000h,000h,001h,000h,008h,000h,007h,000h ; y -1

event_key:
    push   ds
    pop    es
    push   cs
    pop    ds

    ; From here ES = DGROUP and DS = CS.
    ; Without INPUT_KEYPAD_MOUSE, or with Alt held, a key is just queued.
    test   word ptr cs:[input_cached_flags],INPUT_KEYPAD_MOUSE
    jne    event_check_alt
    jmp    near ptr event_enqueue

event_check_alt:
    test   ah,AH_ALT
    je     event_select_left
    jmp    near ptr event_enqueue

event_select_left:
    ; The keys that are the left button: keypad 0, and with
    ; INPUT_ENTER_CLICKS Enter, Space and keypad Enter.
    test   word ptr cs:[input_cached_flags],INPUT_ENTER_CLICKS
    je     event_left_key
    cmp    al,KEY_ENTER
    je     event_left_button
    cmp    al,KEY_SPACE
    je     event_left_button
    cmp    al,KEY_PAD_ENTER
    je     event_left_button

event_left_key:
    cmp    al,KEY_PAD_0
    jne    event_right_key

event_left_button:
    ; Queue it as the button, pressed or let go.
    mov    al,KEY_MOUSE_LEFT
    or     byte ptr es:_mouse_buttons,HELD_LEFT
    test   ah,AH_RELEASED
    jne    event_left_release
    jmp    near ptr event_store_key

event_left_release:
    and    byte ptr es:_mouse_buttons,not HELD_LEFT
    jmp    near ptr event_store_key

event_right_key:
    ; Keypad . is the right button.
    cmp    al,KEY_PAD_DOT
    jne    event_direction_key
    mov    al,KEY_MOUSE_RIGHT
    or     byte ptr es:_mouse_buttons,HELD_RIGHT
    test   ah,AH_RELEASED
    jne    event_right_release
    jmp    near ptr event_store_key

event_right_release:
    and    byte ptr es:_mouse_buttons,not HELD_RIGHT
    jmp    near ptr event_store_key

event_direction_key:
    ; A direction moves the pointer when pressed, not when let go.
    test   ah,AH_RELEASED
    je     event_direction_range
    jmp    near ptr event_enqueue

event_direction_range:
    ; The keys left are 7 4 1, 8 5 2, 9 6 3 of the keypad.
    cmp    al,KEY_PAD_5
    je     event_move_pointer
    cmp    al,KEY_PAD_7
    jae    event_direction_upper
    jmp    near ptr event_enqueue

event_direction_upper:
    cmp    al,KEY_PAD_3
    jbe    event_direction_gaps
    jmp    near ptr event_enqueue

event_direction_gaps:
    cmp    al,KEY_PAD_1
    jbe    event_move_pointer
    cmp    al,KEY_PAD_9
    jae    event_move_pointer
    cmp    al,KEY_PAD_8
    je     event_move_pointer
    cmp    al,KEY_PAD_2
    je     event_move_pointer
    jmp    near ptr event_enqueue

event_move_pointer:
    ; CH = modifiers, AX = x and BX = y of the direction, -1..1.
    mov    ch,ah
    xor    ah,ah
    sub    al,KEY_PAD_7
    mov    bx,ax
    shl    bx,1
    add    bx,offset input_motion_deltas
    mov    ax,word ptr [bx]
    mov    bl,ah
    cbw
    xchg   bx,ax
    cbw
    xchg   bx,ax
    test   ch,AH_CTRL
    jne    event_jump

    ; DX = the middle of the row of steps: plain, or with Shift.
    mov    dx,01h
    test   ch,AH_SHIFT
    je     event_step
    add    dx,03h

event_step:
    ; AX and BX = the steps in x and y.
    add    bx,dx
    mov    bl,byte ptr cs:[bx+input_motion_scale]
    xchg   bx,ax
    cbw
    xchg   bx,ax
    xchg   bx,dx                        ; DX = step in y
    add    bx,ax
    mov    al,byte ptr cs:[bx+input_motion_scale]
    cbw
    xchg   bx,dx
    jmp    short event_add_step

event_jump:
    ; Ctrl: go to one of the nine points.
    and    bx,03h
    and    ax,03h
    shl    bx,1
    shl    bx,1
    or     bx,ax
    shl    bx,1
    mov    bx,word ptr cs:[bx+input_motion_directions]
    shl    bx,1
    shl    bx,1
    mov    ax,word ptr cs:[bx+input_direction_x]
    mov    bx,word ptr cs:[bx+input_direction_y]
    mov    word ptr cs:[input_mouse_x],ax
    mov    word ptr cs:[input_mouse_y],bx
    mov    ax,word ptr cs:[input_mouse_x]
    mov    bx,word ptr cs:[input_mouse_y]
    jmp    short event_store_pointer

event_add_step:
    ; Add the step and keep the pointer on the screen: 0 at the left and
    ; the top, then the limits at the right and the bottom.
    add    word ptr cs:[input_mouse_x],ax
    jns    event_add_y
    xor    ax,ax
    mov    word ptr cs:[input_mouse_x],ax

event_add_y:
    add    word ptr cs:[input_mouse_y],bx
    jns    event_clip
    xor    bx,bx
    mov    word ptr cs:[input_mouse_y],bx

event_clip:
    mov    ax,word ptr cs:[input_mouse_x]
    mov    bx,word ptr cs:[input_mouse_y]
    cmp    ax,SCREEN_X_MAX
    jle    event_clip_y
    mov    ax,SCREEN_X_MAX

event_clip_y:
    cmp    bx,SCREEN_Y_MAX
    jle    event_store_pointer
    mov    bx,SCREEN_Y_MAX

event_store_pointer:
    ; Move the pointer, and draw it anew unless its services are busy.
    mov    word ptr cs:[input_mouse_x],ax
    mov    word ptr cs:[input_mouse_y],bx
    mov    cx,seg _input_flags
    mov    ds,cx
    mov    word ptr ds:[_mouse_x],ax
    mov    word ptr ds:[_mouse_y],bx
    cmp    word ptr _mouse_lock,00h
    jne    event_moved
    call   far ptr _mouse_hide_unlocked
    call   far ptr _mouse_show_unlocked

event_moved:
    ; The key has become a move: what is left is KEY_NONE.
    mov    ax,KEY_NONE

event_store_key:
    ; Buttons arrive here too, with AL changed and AH as it was.
    push   cs
    pop    ds
    mov    word ptr [bp+arg_event_key],ax

event_enqueue:
    ; SI = where this event starts in the queue, to take it back.
    mov    si,word ptr cs:[input_write_index]
    mov    word ptr [bp+event_start],si
    mov    di,word ptr cs:[input_read_index]
    push   ax
    push   cs
    call   near ptr _input_enqueue_helper
    add    sp,02h
    or     ax,ax
    jne    event_full_near
    mov    ax,word ptr [bp+arg_event_key]
    cmp    al,KEY_NONE
    je     event_enqueue_position
    cmp    al,KEY_MOUSE_LEFT
    je     event_enqueue_position
    cmp    al,KEY_MOUSE_RIGHT
    je     event_enqueue_position
    jmp    short event_update_state

event_full_near:
    jmp    near ptr event_full

event_enqueue_position:
    ; Two more words, x and y, in the queue and in the record.
    push   word ptr cs:[input_mouse_x]
    push   cs
    call   near ptr _input_enqueue_helper
    add    sp,02h
    or     ax,ax
    jne    event_full_near
    add    word ptr [bp+event_record_size],02h
    push   word ptr cs:[input_mouse_y]
    push   cs
    call   near ptr _input_enqueue_helper
    add    sp,02h
    or     ax,ax
    jne    event_full_near
    add    word ptr [bp+event_record_size],02h

event_update_state:
    ; BL = the bit to set, 0 for a key let go; BH = what clears it.
    mov    bx,0101h
    mov    ax,word ptr [bp+arg_event_key]
    cmp    al,KEY_NONE
    je     event_discard
    cmp    al,KEY_UNKNOWN
    je     event_discard
    test   ah,AH_RELEASED
    je     event_key_bit
    xor    bl,bl
    test   word ptr cs:[input_cached_flags],INPUT_RELEASES
    jne    event_key_bit
    cmp    al,KEY_MOUSE_LEFT
    je     event_key_bit
    cmp    al,KEY_MOUSE_RIGHT
    je     event_key_bit

event_discard:
    mov    word ptr cs:[input_write_index],si

event_key_bit:
    ; DI = byte, CL = bit of the key.
    mov    di,ax
    and    di,07fh
    mov    cl,03h
    shr    di,cl
    mov    cl,al
    and    cl,07h
    shl    bx,cl
    not    bh

    ; Pressed and already down: a repeat.
    test   byte ptr cs:[di+input_down_bits],bl
    je     event_set_bit
    test   word ptr cs:[input_cached_flags],INPUT_REPEATS
    jne    event_set_bit
    mov    word ptr cs:[input_write_index],si

event_set_bit:
    and    byte ptr cs:[di+input_down_bits],bh
    or     byte ptr cs:[di+input_down_bits],bl

    ; Recording: write key word, ticks and perhaps the position.
    mov    ax,seg _input_flags
    mov    ds,ax
    cmp    byte ptr ds:[recording_mode],RECORDING_RECORD
    jne    event_done
    mov    ax,word ptr [bp+arg_event_key]
    cmp    al,KEY_SCROLL_LOCK
    je     event_done
    mov    word ptr cs:[input_record_key],ax
    mov    ax,word ptr _recording_ticks
    mov    word ptr cs:[input_record_ticks],ax
    xor    cx,cx
    push   cx
    push   word ptr [bp+event_record_size]
    push   cs
    mov    bx,offset input_record_key
    push   bx
    push   word ptr ds:[recording_file]
    call   far ptr _file_write
    add    sp,0ah
    mov    word ptr _recording_ticks,00h

event_done:
    mov    ax,01h
    jmp    short event_return

event_full:
    ; No room in the queue: take back what was written of this event,
    ; AX = 0.
    mov    ax,word ptr [bp+event_start]
    mov    word ptr cs:[input_write_index],ax
    xor    ax,ax

event_return:
    popf
    pop    si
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

; [2814:0D49] Interrupt 9: a scan code has come from the keyboard.
; Makes the key word, hands it to _input_event_helper, and ends either in
; the old handler (irq_chain: the BIOS sees the key) or by itself
; (irq_swallow). The BIOS gets the keys of input_filtered_keys, those of
; input_special_keys whose option bit is on, Ctrl+Alt+Delete, and with
; INPUT_KEYS_TO_BIOS the others too. Pause goes by its own option bit in
; any case, and a code behind E0h that is not in the table is dropped. DX
; holds the option bits throughout.
; DEFECT: with Num Lock on, Ctrl+Alt+Delete does not get to the BIOS.
; Delete has become the point of the keypad (unless INPUT_ENHANCED_KEYS
; is on), Num Lock adds the Shift bit to it, and the comparison at
; irq_hotkeys fails; the key is then swallowed. With Shift held as well
; it works.
_input_irq9 proc far
    push   ax
    push   bx
    push   cx
    push   di
    push   ds
    push   dx
    push   es
    push   si
    cld

    ; The locks as the BIOS has them.
    and    word ptr cs:[input_toggle_flags],0fffch
    mov    ax,BIOS_DATA_SEGMENT
    mov    es,ax
    test   byte ptr es:BIOS_SHIFT_STATE,BIOS_CAPS_ON
    je     irq_num_lock
    or     word ptr cs:[input_toggle_flags],TOGGLE_CAPS

irq_num_lock:
    test   byte ptr es:BIOS_SHIFT_STATE,BIOS_NUM_ON
    je     irq_keyboard_type
    or     word ptr cs:[input_toggle_flags],TOGGLE_NUM

irq_keyboard_type:
    ; Which keyboard the BIOS has found.
    mov    byte ptr cs:[input_enhanced_keyboard],01h
    test   byte ptr es:BIOS_KEYBOARD_STATE,BIOS_ENHANCED
    jne    irq_read_scan
    mov    byte ptr cs:[input_enhanced_keyboard],00h

irq_read_scan:
    ; DX = the option bits; DS = ES = CS from here on.
    mov    ax,seg _input_flags
    mov    ds,ax
    mov    dx,word ptr ds:[_input_flags]
    mov    word ptr cs:[input_cached_flags],dx
    mov    ax,cs
    mov    ds,ax
    mov    es,ax
    cld
    xor    ah,ah
    mov    bx,0101h

    ; Read the scan code and note it in the history.
    in     al,KEYBOARD_DATA_PORT
    mov    bx,word ptr cs:[input_scan_history_index]
    mov    byte ptr cs:[bx+input_scan_history],al
    inc    bx
    and    bx,SCAN_HISTORY_MASK
    mov    word ptr cs:[input_scan_history_index],bx
    mov    bx,0101h

    ; Pause sends E1 1D 45, and E1 9D C5: all six bytes go one way.
    cmp    al,SCAN_PREFIX_E1
    jne    irq_pause_byte
    mov    byte ptr cs:[input_pause_prefix],03h

irq_pause_byte:
    cmp    byte ptr cs:[input_pause_prefix],00h
    je     irq_extended
    dec    byte ptr cs:[input_pause_prefix]
    test   dx,INPUT_PASS_PAUSE
    je     irq_pause_ack
    jmp    near ptr irq_chain

irq_pause_ack:
    jmp    near ptr irq_swallow

irq_extended:
    ; E0h: remember it for the code that follows.
    cmp    al,SCAN_PREFIX_E0
    jne    irq_release
    mov    byte ptr cs:[input_extended_prefix],01h
    jmp    near ptr irq_chain

irq_release:
    ; AH collects the high byte of the key word.
    test   al,SCAN_RELEASED
    je     irq_prefixed
    xor    bl,bl
    and    al,07fh
    or     ah,AH_RELEASED

irq_prefixed:
    ; Behind E0h: search the table. A code that is not there, such as
    ; the Shift codes the keyboard adds by itself, is dropped.
    cmp    byte ptr cs:[input_extended_prefix],00h
    je     irq_plain
    mov    byte ptr cs:[input_extended_prefix],00h
    mov    byte ptr cs:[input_scan_failed],01h
    mov    di,offset input_extended_scans
    mov    cx,ENHANCED_KEY_COUNT
    repne scasb
    jcxz   irq_unknown
    jmp    short irq_remapped

irq_unknown:
    jmp    near ptr irq_swallow

irq_remapped:
    mov    al,byte ptr [di+ENHANCED_KEY_COUNT-1]
    mov    byte ptr cs:[input_scan_failed],00h
    jmp    short irq_modifiers

irq_plain:
    ; Any other code: the table by scan code gives the key number.
    cmp    al,SCAN_ACKNOWLEDGE
    jne    irq_lookup
    mov    al,KEY_ACKNOWLEDGE
    jmp    short irq_modifiers

irq_lookup:
    mov    di,ax
    and    di,07fh
    mov    al,byte ptr cs:[di+input_scan_to_key]

irq_modifiers:
    ; Ctrl. With Num Lock, on the older keyboard, it is the Pause key.
    test   byte ptr cs:[input_down_right_control_bits],DOWN_RIGHT_CTRL
    jne    irq_ctrl
    test   byte ptr cs:[input_down_control_alt_bits],DOWN_LEFT_CTRL
    je     irq_alt
    cmp    al,KEY_NUM_LOCK
    jne    irq_ctrl
    cmp    byte ptr cs:[input_enhanced_keyboard],01h
    je     irq_ctrl
    test   dx,INPUT_PASS_PAUSE
    jne    irq_ctrl
    jmp    near ptr irq_swallow

irq_ctrl:
    or     ah,AH_CTRL

irq_alt:
    ; Alt.
    test   byte ptr cs:[input_down_control_alt_bits],DOWN_ANY_ALT
    je     irq_remap
    or     ah,AH_ALT

irq_remap:
    ; The keys of an enhanced keyboard become those of the older one
    ; (_input_remap_helper), then Shift.
    push   ax
    mov    ax,seg _input_flags
    mov    ds,ax
    push   cs
    call   near ptr _input_remap_helper
    add    sp,02h
    push   cs
    pop    ds
    test   byte ptr cs:[input_down_shift_bits],DOWN_LEFT_SHIFT
    jne    irq_shift
    test   byte ptr cs:[input_down_control_alt_bits],DOWN_RIGHT_SHIFT
    je     irq_caps

irq_shift:
    or     ah,AH_SHIFT

irq_caps:
    ; DI and CH = byte and bit of the key: do the locks act on it?
    mov    di,ax
    and    di,07fh
    shr    di,1
    shr    di,1
    shr    di,1
    mov    bx,ax
    and    bx,07fh
    and    bl,07h
    mov    ch,byte ptr cs:[bx+input_bit_masks]
    test   word ptr cs:[input_toggle_flags],TOGGLE_CAPS
    je     irq_num_keys
    test   byte ptr cs:[di+input_letter_keys],ch
    je     irq_num_keys
    xor    ah,AH_SHIFT

irq_num_keys:
    test   word ptr cs:[input_toggle_flags],TOGGLE_NUM
    je     irq_hotkeys
    test   byte ptr cs:[di+input_numlock_keys],ch
    je     irq_hotkeys
    xor    ah,AH_SHIFT

irq_hotkeys:
    mov    byte ptr cs:[input_last_modifiers],ah

    ; Ctrl+Alt+Delete belongs to the BIOS; it is no event.
    cmp    ax,KEY_CTRL or KEY_ALT or KEY_PAD_DOT
    je     irq_chain
    cmp    ax,KEY_CTRL or KEY_ALT or KEY_DELETE
    je     irq_chain

    ; ORIGINAL: Alt+S and Alt+M compute the reverse of the sound and
    ; the music switch and drop it. (DS = CS, so it would be the wrong
    ; word as well.)
    cmp    ax,KEY_ALT or KEY_S
    jne    irq_music_key
    push   ax
    mov    ax,word ptr ds:[effects_enabled]
    xor    ax,01h
    push   ax
    add    sp,02h
    pop    ax

irq_music_key:
    cmp    ax,KEY_ALT or KEY_M
    jne    irq_event
    push   ax
    mov    ax,word ptr ds:[music_enabled]
    xor    ax,01h
    push   ax
    add    sp,02h
    pop    ax

irq_event:
    ; Queue the key word, or move the pointer with it.
    push   ax
    push   cs
    call   near ptr _input_event_helper
    pop    ax

    ; Escape: call the routine that was registered, if any.
    cmp    al,KEY_ESCAPE
    jne    irq_filter
    cmp    word ptr cs:[input_escape_segment],00h
    je     irq_filter
    push   ax
    call   Dword ptr cs:[input_escape_callback]
    pop    ax

irq_filter:
    ; Does the BIOS get the key?
    mov    di,offset input_filtered_keys
    mov    cx,FILTERED_KEY_COUNT-1
    repne scasb
    or     cx,cx
    jne    irq_chain

    ; A hit at DI-2; its option bit stands one table further on.
    mov    di,offset input_special_keys
    mov    cx,SPECIAL_KEY_BYTES
    shr    cx,1
    repne scasw
    jcxz   irq_bios_check
    mov    bx,word ptr [di+SPECIAL_KEY_BYTES-2]
    and    bx,dx
    je     irq_bios_check
    jmp    short irq_chain

irq_bios_check:
    test   dx,INPUT_KEYS_TO_BIOS
    je     irq_swallow

irq_chain:
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    ax
    inc    word ptr cs:[input_irq_chain_count]
    jmp    Dword ptr cs:[input_old_irq9]

irq_swallow:
    ; Tell the keyboard that its byte was taken.
    in     al,KEYBOARD_CONTROL_PORT
    mov    ah,al
    or     al,KEYBOARD_TAKEN
    out    KEYBOARD_CONTROL_PORT,al
    xchg   ah,al
    out    KEYBOARD_CONTROL_PORT,al

    ; The BIOS does not see this key: clear its mark of E0h.
    mov    ax,BIOS_DATA_SEGMENT
    mov    es,ax
    mov    al,es:BIOS_KEYBOARD_STATE
    and    al,not BIOS_AFTER_E0
    mov    es:BIOS_KEYBOARD_STATE,al
    mov    al,PIC_END_INTERRUPT
    out    PIC_COMMAND,al
    pop    si
    pop    es
    pop    dx
    pop    ds
    pop    di
    pop    cx
    pop    bx
    pop    ax
    iret
_input_irq9 endp

; [2814:0F78] 1 while the interrupt looks up a scan code behind E0h, and
; afterwards if it is not in the table. Never read. Two bytes unused.
input_scan_failed label byte
    db     0,0,0

; [2814:0F7B] Interrupt 23h, which DOS calls for Ctrl+C: go on.
_input_ctrl_c proc far
    iret
_input_ctrl_c endp

; [2814:0F7C] void far input_shutdown(void)
; Puts back the two vectors that _input_initialize replaced.
_input_shutdown proc far
    push   ax
    push   dx
    push   ds
    lds    dx,dword ptr cs:[input_old_ctrl_c]
    mov    ax,DOS_SET_CTRL_C_VECTOR
    int    DOS_INT
    lds    dx,dword ptr cs:[input_old_irq9]
    mov    ax,DOS_SET_KEYBOARD_VECTOR
    int    DOS_INT
    pop    ds
    pop    dx
    pop    ax
    retf
_input_shutdown endp

INPUT_TEXT ends

; The names other files use for the variables of the recording.
public _replay_key
_replay_key = _recording_file + 2
public _replay_delay
_replay_delay = _recording_file + 4
public _replay_x
_replay_x = _recording_file + 6
public _replay_y
_replay_y = _recording_file + 8
public _replay_empty
_replay_empty = _recording_file + 10
end
