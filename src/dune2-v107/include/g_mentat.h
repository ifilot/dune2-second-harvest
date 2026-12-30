/* The screens between missions: mentat, strategic map, results.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_MENTAT_H
#define DUNE2_G_MENTAT_H

/* mentscrn.c: mentat screen, speech, manual questions */
void far mentat_open(char far *movie, int owner);
void far mentat_close(void);
void far mentat_animate(int mode);
void far mentat_detail(int page);
int far mentat_speak(char far *movie, char far *caption, char far *text,
    int loop, Widget far *widgets);
int far mentat_manual_questions(void);
int far mentat_update(void);
void far mentat_key(char far *text);
void far mentat_caption(char far *text);
void far mentat_refresh(void);
int far mentat_split(char far *text, int limit);
int far mentat_lines(char far *text, int x, int y, int step, int skip,
    int count, int unused, int style);
extern int mentat_hold;
extern long mentat_deadline;

/* menthelp.c: mentat help topics */
void far help_open(int alternate);
void far help_poll(void);
int far help_choose(Widget far *row);
void far help_index(int reset);
void far help_read(void);
void far help_draw(int force);
int far help_scroll(Widget far *bar);
void far help_move(int amount);
char far *far help_next(char far *p);
char far *far help_prev(char far *p);
void far help_build(void);
extern int help_keyboard;
extern char far *help_names;
extern int help_prior;
extern Widget far *help_button;
extern Widget far *help_widgets;
extern Widget far *help_up;
extern Widget far *help_down;
extern Widget far *help_bar;
extern unsigned help_count;
extern unsigned help_selected;
extern unsigned help_top;
extern char help_file[13];
extern char far *help_first;

/* stratmap.c: strategic map between missions */
int far region_map_show(int group, int animate);
int far region_choose(int group);
int far region_hit(void);
void far region_history(int last);
void far region_assign(int house, int group);
void far region_changes(int group);
void far region_piece(int owner, int piece, int present);
void far region_caption(char far *text);
void far region_load(void);
unsigned long far region_crop(unsigned char far *page);
unsigned long far region_read(char far *name, unsigned char far *dest);
int far region_reset(void);
void far region_mark(int region, int selected);
int far region_marked(int region);
void far region_cycle(void);
int far region_skip(void);
extern unsigned long region_chosen;
extern char region_languages[5][4]; /* v1.07: new */
extern unsigned long region_deadline;
extern int region_phase;
extern int region_escape;
extern long region_next;
extern unsigned char region_colors[12];
extern unsigned char region_colors2[12];
extern int far *region_owners;
extern unsigned char far *region_clicks;
extern char far *region_ini;
extern unsigned char far *region_arrows;
extern unsigned char far *region_pieces;

/* score.c: mission results, Hall of Fame */
void far fame_results(unsigned allied_units_lost, unsigned enemy_units_lost,
    unsigned allied_structures_lost, unsigned enemy_structures_lost,
    unsigned allied_spice, unsigned enemy_spice, int points, int owner);
void far fame_open(int score);
void far fame_release(Widget far *head);
int far fame_clear(Widget far *b);
int far fame_close(Widget far *b);
void far fame_heading(int score, int hall);
void far fame_label(char far *text, int top);
void far fame_rank_text(int score, int reveal);
int far fame_rank(int score);
int far fame_score(int points, unsigned far *allies, unsigned far *enemies,
    int owner);
void far fame_wait(int ticks);
int far fame_blink(void);
extern unsigned fame_colors[20];
extern int fame_step;
extern long fame_deadline;
extern int fame_done;
extern unsigned char fame_old[3];
extern int fame_minutes;
extern unsigned char far *fame_channel;
extern unsigned char fame_saved[40];

/* victory.c: "Victory Controls" screen; nothing calls it */
void far victory_controls_draw(void);
void far victory_empty(void);
void far victory_controls_key(int key);

#endif
