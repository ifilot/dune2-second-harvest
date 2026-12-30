/* Keyboard and mouse.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_E_INPUT_H
#define DUNE2_E_INPUT_H

/* keyboard.asm: keyboard interrupt, input queue, key translation */
unsigned far input_translate(unsigned);
int far input_flags_add(int flags);              /* the new flags */
int far input_flags_remove(int flags);           /* the new flags */
int far input_ascii_poll(void);
int far input_key_poll(void);
int far input_ready(void);
void far input_queue_reset(void);
int far input_key_read(void);
int far input_event_read(void);
int far input_event_raw(void);
int far input_key_down(int);
void far input_initialize(void);
void far input_event_helper(int);
void far input_shutdown(void);
extern int far input_jump_points[];
extern int effects_enabled;
extern int music_enabled;
extern char recording_mode;
extern int recording_file;
extern int replay_key;
extern int replay_delay;
extern int replay_x;
extern int replay_y;
extern int replay_empty;

/* keyxlat.asm: key number of a character */
int far ui_shortcut_translate(int);

/* mousedrv.asm: mouse driver callback, setup, pointer record */
int far mouse_initialize(void);
void far mouse_shutdown(void);
int far mouse_in_rect(int, int, int, int);

/* mousespr.asm: pointer shape, variables of the pointer */
void far *far mouse_sprite_update(int hot_x, int hot_y, void far *shape);
extern int mouse_x;
extern int mouse_y;
extern int mouse_click_x;
extern int mouse_click_y;
extern int mouse_hide_depth;
extern unsigned char mouse_present;
extern unsigned char mouse_disabled;
extern unsigned char mouse_buttons;

/* mousehid.asm: hiding and showing the pointer */
void far mouse_hide(void);
void far mouse_show(void);
void far mouse_hide_in_area(int, int, int, int);
void far mouse_show_from_area(void);

/* mousemov.asm: moving the pointer from the program */
void far mouse_absolute(int, int);

/* mouselim.asm: limits of the pointer */
void far mouse_limits(int, int, int, int);

/* inputrec.c: input recording and replay */
void far recording_control(int mode, const char far *name);

#endif
