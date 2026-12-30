/* The game screen: side panel, message bar, dialogs, widgets.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_WIDGET_H
#define DUNE2_G_WIDGET_H

/* gui.c: side panel, dialogs, credits, message bar, text */
int far hint_show(int index, int sprite);
void far message_bar_update(const char far *format, int priority, ...);
void far panel_draw(int force);
void far text_format_draw(char far *format, int x, int y, int foreground,
    int background, unsigned flags, ...);
void far window_draw(int number, int style, int alternate);
void far screen_redraw(int requested);
void far bevel_draw(int left, int top, int width, int height, int index,
    int fill);
int far dialog_wrap(char far *text, int width, int separator);
int far dialog_show(const char far *format, int sprite, ...);
void far credit_draw(int owner, int mode);
void far draw_meter(int index, int amount, int maximum);
int far panel_state(int force);
int far panel_button_text_set(void);
extern void far *dialog_backing;
extern BevelColors bevel_colors[5];
extern int credit_count;
extern int credit_phase;
extern long credit_deadline;
extern char msg_current[80];
extern char msg_next[80];
extern char msg_pending[80];
extern int msg_priority;
extern int msg_next_priority;
extern int msg_pending_priority;
extern int msg_active;
extern long msg_deadline;
extern unsigned msg_row;
extern int text_font_selector;
extern int text_remap_selector;

/* widggame.c: click and draw routines of the game screen */
int far ui_selection_center(Widget far *widget);
int far ui_map_input(Widget far *widget);
int far ui_cancel_button(Widget far *widget);
int far ui_build_button(Widget far *widget);
int far ui_selection_icon_button(Widget far *widget);
int far ui_repair_button(Widget far *widget);
void far ui_build_draw(Widget far *widget);
void far ui_selection_icon_draw(Widget far *widget);
void far ui_text_button_draw(Widget far *widget);
extern long cursor_tick;
extern long scroll_tick;

/* widget.c: widget scan (mouse and keys) and drawing */
void far ui_widget_draw(Widget far *widget);
void far ui_list_mark_dirty(void);
int far ui_list_poll_key(Widget far *list);
int far ui_list_poll(Widget far *list);
int far ui_list_dispatch(Widget far *widget, int event);
extern Widget far *widget_capture;
extern Widget far *widget_head;
extern unsigned widget_priority[16];
extern unsigned widget_buttons;

/* widglist.c: widget lists, state of single widgets */
Widget far *far ui_widget_find(Widget far *node, unsigned id);
Widget far *far ui_widget_deselect(Widget far *node, int notify);
Widget far *far ui_widget_select(Widget far *node, int notify);
void far ui_list_draw(Widget far *head);
Widget far *far ui_list_append(Widget far *head, Widget far *node);
Widget far *far ui_widget_disable(Widget far *node);
Widget far *far ui_widget_enable(Widget far *node);
Widget far *far ui_list_insert(Widget far *head, Widget far *node);
int far ui_widget_enabled(Widget far *node);
int far ui_widget_selected(Widget far *node);
int far ui_widget_pressed(Widget far *node);

/* widggrey.c: drawing of a disabled widget */
void far ui_widget_draw_stippled(Widget far *node, unsigned color);

/* stiprect.asm: the stipple over a disabled widget */
void far stipple(int x, int y, int width, int height, unsigned color);

/* scrollbr.c: scroll bars */
int far scroll_set(Widget far *w, int total, int page, int position);
int far scroll_get(Widget far *w);
Widget far *far scroll_arrow(int id, int parent, int x, int y,
    unsigned char far *normal, unsigned char far *down, Widget far *track,
    int forward);
void far scroll_free_arrow(Widget far *w);
Widget far *far scroll_create(int id, int parent, int x, int y, int width,
    int height, int (far *changed)(Widget far *));
void far scroll_free(Widget far *w);
int far scroll_up(Widget far *w);
int far scroll_down(Widget far *w);
int far scroll_press(Widget far *w);
void far scroll_draw(Widget far *w);

#endif
