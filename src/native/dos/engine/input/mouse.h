/* The mouse pointer: the replacements of mousedrv.asm, mousehid.asm,
 * mousespr.asm, mousemov.asm and mouselim.asm (src/dune2/engine/input), and
 * what the six files of this directory share. */
#ifndef DOS_INPUT_MOUSE_H
#define DOS_INPUT_MOUSE_H

#include <stdint.h>

#include "../../dos.h"
#include "../../machine/machine.h"      /* machine_mouse_position, _limits */
#include "../video/graphics.h"          /* page_window_save, rectangle_size, ... */

/* mousedrv.c */
int16_t mouse_initialize(void);
void mouse_shutdown(void);
int16_t mouse_in_rect(int16_t left, int16_t top, int16_t right, int16_t bottom);
void mouse_refresh(void);
void mouse_record_set(void *record);
void *mouse_record_get(void);

/* mousespr.c */
void *mouse_sprite_update(int16_t hot_x, int16_t hot_y, void *shape);

/* mousehid.c */
void mouse_hide_unlocked(void);
void mouse_show_unlocked(void);
void mouse_hide(void);
void mouse_show(void);
void mouse_hide_in_area(int16_t x1, int16_t y1, int16_t x2, int16_t y2);
void mouse_show_from_area(void);

/* mousemov.c */
void mouse_absolute(int16_t x, int16_t y);
void mouse_relative(int16_t dx, int16_t dy);

/* mouselim.c */
void mouse_limits(int16_t x1, int16_t y1, int16_t x2, int16_t y2);

/* The variables of the pointer, DS:676A..67B1; mousespr.c explains them. */
extern int16_t mouse_backing_capacity, mouse_sprite_capacity;
extern uint16_t mouse_lock;
extern int16_t mouse_x, mouse_y;
extern int16_t mouse_click_x, mouse_click_y;
extern uint16_t mouse_x_doubled;
extern int16_t mouse_hide_depth;
extern int16_t mouse_left, mouse_right, mouse_top, mouse_bottom;
extern int16_t mouse_height, mouse_width_columns;
extern int16_t mouse_hot_x, mouse_hot_y;
extern int16_t mouse_last_x, mouse_last_y;
extern uint16_t mouse_hide_area_state;
extern uint16_t mouse_hide_area_left, mouse_hide_area_top;
extern uint16_t mouse_hide_area_right, mouse_hide_area_bottom;
extern uint8_t *mouse_backing, *mouse_sprite;
extern void *mouse_record;
extern uint8_t mouse_present, mouse_disabled;
extern uint8_t mouse_events_enabled, mouse_buttons;
extern int16_t mouse_saved_rect[4];

/* 0: the machine has no mouse. To be set before the program starts. */
extern uint8_t dos_mouse_installed;
/* The program wants to hear of the mouse (mouse_initialize). */
extern uint8_t dos_mouse_handler;

/* Bits of a key word and key numbers, as in gui.h and keyboard.asm. */
enum {
    KEY_SHIFT = 0x0100, KEY_CTRL = 0x0200, KEY_ALT = 0x0400,
    KEY_RELEASED = 0x0800,
    KEY_ENTER = 0x2b, KEY_NONE = 0x2d, KEY_SPACE = 0x3d, KEY_RIGHT_ALT = 0x3e,
    KEY_MOUSE_LEFT = 0x41, KEY_MOUSE_RIGHT = 0x42, KEY_BUTTON_LAST = 0x44,
    KEY_INSERT = 0x4b, KEY_DELETE = 0x4c, KEY_NUM_LOCK = 0x5a,
    KEY_PAD_7 = 0x5b, KEY_PAD_0 = 0x63, KEY_PAD_3 = 0x67, KEY_PAD_DOT = 0x68,
    KEY_PAD_ENTER = 0x6c, KEY_ESCAPE = 0x6e, KEY_F1 = 0x70, KEY_F10 = 0x79,
    KEY_F11 = 0x7a, KEY_SCROLL_LOCK = 0x7d, KEY_UNKNOWN = 0x7f,
    KEY_ACKNOWLEDGE = 0x80
};
enum { INPUT_KEYPAD_MOUSE = 0x1000 };
enum { RECORDING_OFF, RECORDING_RECORD, RECORDING_REPLAY };

/* Bits of mouse_hide_area_state; its low byte counts the nesting. */
enum { HIDE_AREA_HIDDEN = 0x4000, HIDE_AREA_ACTIVE = 0x8000 };

#endif
