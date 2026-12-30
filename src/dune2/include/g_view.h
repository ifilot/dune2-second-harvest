/* What the map shows: map window, minimap, selection, explosions and
 * tile animations.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_VIEW_H
#define DUNE2_G_VIEW_H

/* mapview.c: the map painter: map window and minimap */
void far map_render_update(int page);
void far minimap_queue_add(int tile);
void far map_render(int force, int scrolled, int hidden);
void far minimap_draw(int direct);
void far minimap_tile_draw(int tile);
void far *far image_for_house(int number, int house);
int far position_view_pixel(unsigned long position, int far *to_x,
    int far *to_y);
extern int view_vehicle_headings[8][2];
extern int view_foot_headings[8][2];
extern int view_air_headings[8][2];
extern int view_air_headings_16[16][2];
extern int minimap_queue_count;
extern long view_text_deadline;
extern char view_foot_frames[4];
extern int view_dust_offsets[8][2];
extern int siege_tank_turret_offsets[8][2];
extern int devastator_turret_offsets[8][2];
extern int view_wing_frames[4];
extern int minimap_queue[200];
extern unsigned char view_house_colors[16];

/* select.c: selected ground, tile choice, outline, scroll */
void far minimap_outline_move(int tile, int force);
int far selection_move(int wanted);
int far selection_resize(int size);
void far tile_select(int tile);
void far selection_mark(int tile, int enable);
int far view_scroll(int direction);
extern int minimap_outline_tile;
extern int minimap_outline_offsets[47];
extern int selection_marked_tile;
extern int selection_size;

/* explosn.c: explosions and the map effect interpreter */
long far effect_update(void);
void far explosion_start(int effect, unsigned long center, unsigned damage,
    unsigned source);
void far deviation_area(int effect, unsigned long center, int radius);
int far effect_start(const unsigned far *stream, unsigned long position);
int far effect_cancel(int tile);
int far effect_end(Explosion far *record, unsigned operand);
int far effect_terrain(Explosion far *record, unsigned operand);
int far effect_sound(Explosion far *record, unsigned operand);
int far effect_pulse(Explosion far *record, unsigned operand);
int far effect_trigger(Explosion far *record, unsigned operand);
int far effect_stamp(Explosion far *record, unsigned operand);
int far effect_x(Explosion far *record, unsigned operand);
int far effect_y(Explosion far *record, unsigned operand);
int far effect_restart(Explosion far *record, unsigned operand);
int far effect_stop(Explosion far *record, unsigned operand);
int far effect_delay(Explosion far *record, unsigned operand);
int far effect_random_delay(Explosion far *record, unsigned operand);
int far effect_image(Explosion far *record, unsigned operand);
int far effect_overlay(Explosion far *record, unsigned operand);
extern long effect_next;
extern unsigned far *explosion_streams[EXPLOSION_TYPES];
extern int (far *effect_dispatch[15])(Explosion far *, unsigned);
extern int effect_group[3];

/* stamp.c: timed map images (tile animations) */
int far image_stamp_start(const unsigned far *stream, unsigned long position,
    int kind, int owner, unsigned image_kind);
int far image_stamp_cancel(int tile);
long far image_stamp_update(void);
int far image_stamp_fallback(Stamp far *record, int operand);
int far image_stamp_sound(Stamp far *record, int operand);
int far image_stamp_restart(Stamp far *record, int operand);
int far image_stamp_jump(Stamp far *record, int operand);
int far image_stamp_remove(Stamp far *record, int unused);
int far image_stamp_finish(Stamp far *record, int operand);
int far image_stamp_wait(Stamp far *record, int operand);
int far image_stamp_overlay(Stamp far *record, int operand);
int far image_stamp_ground(Stamp far *record, int operand);
int far image_stamp_set_group(Stamp far *record, int operand);
extern long image_stamp_next_time;
extern int (far *image_stamp_commands[10])(Stamp far *, int);

/* tileanim.c: animation streams of units and explosions */
extern unsigned far unit_tracks[8][8];
extern unsigned far stamp_steps_3[4][8];
extern unsigned far stamp_other[4][8];
extern unsigned far effect_streams[8][8];

#endif
