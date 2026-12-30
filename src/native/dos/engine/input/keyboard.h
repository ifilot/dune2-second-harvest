/* The keyboard and the input queue: keyboard.c, the replacement of
 * src/dune2/engine/input/keyboard.asm. Key words, key numbers and option
 * bits are explained at the head of that file. */
#ifndef DOS_INPUT_KEYBOARD_H
#define DOS_INPUT_KEYBOARD_H

#include <stdint.h>

/* The routines the program calls. */
uint16_t input_translate(uint16_t key);
int16_t input_flags_add(int16_t flags);
int16_t input_flags_remove(int16_t flags);
int16_t input_ascii_poll(void);
int16_t input_key_poll(void);
int16_t input_ready(void);
void input_queue_reset(void);
int16_t input_key_read(void);
int16_t input_event_read(void);
int16_t input_event_raw(void);
int16_t input_key_down(int16_t key);
uint16_t input_modifiers_ax(uint16_t key);
void input_initialize(void);
void input_event_helper(int16_t key);
void input_shutdown(void);

extern int16_t effects_enabled;
extern int16_t music_enabled;
extern uint16_t input_flags;
extern char recording_mode;
extern int16_t recording_file;
extern int16_t replay_key;
extern int16_t replay_delay;
extern int16_t replay_x;
extern int16_t replay_y;
extern int16_t replay_empty;
extern int16_t input_jump_points[18];

/* The machine layer calls this with each byte port 60h would have given.
 * What the BIOS did with the byte (the locks, 40:17h, 18h and 96h) the
 * machine layer does afterwards. */
void dos_keyboard_scancode(uint8_t code);

/* The variables the assembly module kept in its code segment. Public for
 * the checks only. */
typedef struct InputState {
    uint16_t ring[128];                 /* 2814:00B1 the queue */
    uint16_t read_index, write_index;   /* 01B1, 01B3 byte offsets */
    uint16_t cached_flags;              /* 01B5 copy of input_flags */
    uint16_t toggle_flags;              /* 01B7 the locks */
    uint16_t cached_toggles;            /* 01B9 the same for translation */
    uint8_t down_bits[32];              /* 0234 a bit for each key held; the
                                         * upper 16 bytes are the last scan
                                         * codes (0244), which a key number
                                         * of 80h and more reaches */
    uint16_t chain_count;               /* 0254 bytes given to the BIOS */
    uint16_t scan_history_index;        /* 0256 */
    uint8_t extended_prefix;            /* 0258 the byte before was E0h */
    uint8_t pause_prefix;               /* 0259 bytes of Pause to come */
    uint8_t enhanced_keyboard;          /* 00B0 */
    uint8_t last_modifiers;             /* 026D written only */
    uint8_t scan_failed;                /* 0F78 written only */
    uint8_t installed;                  /* the vector of interrupt 9 is ours */
    int16_t replay_record[4];           /* 063D key, ticks, x, y */
    int16_t record[4];                  /* 0A96 the same for recording */
    void (*escape_callback)(void);      /* 007C called for Escape; unset */
} InputState;
extern InputState input_state;

#endif
