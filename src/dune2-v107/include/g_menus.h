/* Menus, text entry, the factory window and the texts of the game.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_MENUS_H
#define DUNE2_G_MENUS_H

/* textedit.c: one-line text entry */
int far edit_run(char far *text, int limit, int window, void far *nodes,
    int (far *idle)(void), int options);
void far edit_cursor_draw(int column, int blink);
extern unsigned long edit_deadline;
extern int edit_cursor;

/* menulist.c: menu lists (keys and mouse) */
int far menu_inside(int x, int y, int left, int top, int right, int bottom);
void far menu_draw(int id, char far *far *labels, unsigned long mask,
    int shift, int gap);
int far menu_poll(int id, char far *far *labels, long unused,
    unsigned long mask, int shift);
extern int menu_hover;
extern int menu_gap;
extern int menu_key;

/* options.c: options menu, load and save, settings */
int far menu_read_options(void);
int far menu_run(Widget far *button);
int far menu_options_dialog(Widget far *button);
int far menu_file_list(int save);
int far menu_edit_name(int slot);
void far menu_scroll(int save, int force);
void far menu_palette_restore(void);
void far menu_palette_dim(void);
int far menu_button_draw(Widget far *button);
int far menu_confirm_dialog(int text);
int far menu_first_free(void);
void far menu_save_name(char far *name, int slot);
int far menu_disk_space(long needed);
void far menu_refresh(int save);
char far *far menu_text(int id);
void far menu_fill(Widget far *button, int color);
extern Widget menu_nodes[9];
extern Widget far *menu_buttons[7];
extern int menu_disk_ok;
extern Widget far *menu_list;
extern int menu_top;
extern int menu_shown;
extern int menu_music_stopped;
extern int menu_save_count;
extern char menu_names[5][51];      /* v1.07: v1.0 has 61 */

/* factory.c: factory and starport window */
int far purchase_run(int panel, int starport, int upgrade);
int far purchase_next(Widget far *node);
int far purchase_previous(Widget far *node);
int far purchase_confirm(Widget far *node);
int far purchase_cancel(Widget far *node);
int far purchase_upgrade(Widget far *node);
int far purchase_select(Widget far *node);
int far purchase_add(Widget far *node);
int far purchase_remove(Widget far *node);
int far purchase_show(Widget far *node);
void far purchase_invoice(void);
void far purchase_digits(char far *text, int x, int y, int ink, int paper,
    int advance);
void far purchase_detail(void);
void far purchase_text(char far *message);
void far purchase_quantity(void);
void far purchase_highlight(int reset);
void far purchase_restore(void);
void far purchase_scroll_by(int delta);
void far purchase_bounce(int delta);
FactoryOrder far *far purchase_order(int position);
void far purchase_setup(void);
unsigned far purchase_build(void);
void far purchase_list(void);
unsigned far starport_price(unsigned base);
int far compare_orders(FactoryOrder far *left, FactoryOrder far *right);
unsigned long far purchase_load_gray(void);
void far purchase_dump(unsigned char far *source, int length, int line);
extern long purchase_deadline;
extern char purchase_intensity;
extern char purchase_increment;
extern Widget far *purchase_widgets;
extern unsigned long purchase_capacity;
extern unsigned char far *purchase_gray;
extern unsigned char far *purchase_movie;
extern unsigned char far *purchase_workspace;
extern int purchase_total;
extern int purchase_scroll;
extern int purchase_count;
extern int purchase_selection;
extern int purchase_price;
extern int purchase_result;
extern int purchase_starport;

/* string.c: text resource, reader of the house text files */
char far *far text_string(unsigned index);
void far text_resource_load(char far *name);
int far help_text(char far *name, unsigned index, char far *buffer,
    int capacity);

#endif
