/* The ground: tiles, positions, headings, fog and spice, map icons.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_TILES_H
#define DUNE2_G_TILES_H

/* map.c: map services: marks, fog, spice, radar, lookups */
void far Refresh_Cell(int index, int mode, int force);
unsigned long far Get_Adjacent_Coord(unsigned long position, unsigned heading);
void far Unit_Mark(int mode, Unit far *unit);
int far Terrain_Type(int tile);
void far Sight_From(unsigned long position, int radius);
int far Search_For_Spice(int center, int range, int house);
void far Spice_Adjust(int tile, int amount);
int far Toggle_Radar(int owner);
int far In_Radar(unsigned index);
Object far *far Cell_Object(int index);
Unit far *far Cell_Unit(int tile);
Structure far *far Cell_Building(int tile);
void far Spice_Bloom(int tile, int owner);
void far Create_Spice(int center, int radius);
void far Open_Special_Bloom(int tile, int owner);
unsigned far Facing_To_8(unsigned index);
unsigned far Facing_To_16(unsigned index);
int far Calculated_Cell(int mode, int house);
int far Is_Mapped(int index);
int far Destroy_Wall(int tile);     /* v1.07: new */
void far Map_Flyer_Off_Handler(void far *context, int tile);
void far Map_Flyer_Down_Handler(void far *context, int tile);
void far Map_Flyer_Refresh_Handler(void far *context, int tile);
void far Map_Ground_Clear_Handler(Unit far *unit, int tile);
void far Map_Ground_Enter_Handler(Unit far *unit, int tile);
void far Map_Ground_Redraw_Handler(void far *context, int tile);
void far Mark_Area(int mode, Explosion far *effect);
void far Map_Anim_Pickup_Handler(void far *context, int tile);
void far Map_Anim_Down_Handler(void far *context, int tile);
void far Map_Anim_Redraw_Handler(void far *context, int tile);
int far In_Tactical(unsigned index);
void far Center_Map(unsigned tile);
int far Map_Cell(int index, int house);
int far In_View(int index);
unsigned far Find_Approach_Cell(unsigned from, unsigned goal);
extern int tile_neighbors[9];
extern int adjacent_x[8];
extern int adjacent_y[8];
extern void (far *unit_visits[3])(void far *, int);
extern void (far *ground_visits[3])(void far *, int);
extern void (far *effect_visits[3])(void far *, int);
extern int terrain_types[83];
extern int spice_neighbors[4];
extern int fog_neighbors[4];
extern int arrival_inset[3];
extern char radar_name[];

/* tile.c: positions and tiles: parts, distance, heading */
int far position_on_map(Position pos);
Position far position_make(unsigned x, unsigned y);
unsigned far position_x(Position pos);
unsigned far position_y(Position pos);
unsigned far position_tile(Position pos);
Position far tile_center(unsigned tile);
unsigned far position_distance(Position a, Position b);
Position far position_add(Position a, Position b);
int far position_tile_distance(Position a, Position b);
unsigned far position_heading(Position from, Position to);
Position far random_move(Position pos, unsigned radius, int center);
Position far position_center(Position pos);
Position far move_heading(Position pos, int heading, unsigned step);
unsigned far tile_x(unsigned tile);
unsigned far tile_y(unsigned tile);
unsigned far tile_pack(unsigned x, unsigned y);
unsigned far tile_distance(unsigned a, unsigned b);
int far tile_heading(unsigned from, unsigned to);
Position far position_swap_bytes(unsigned x, unsigned y);
unsigned far position_tile_x(Position pos);
unsigned far position_tile_y(Position pos);
unsigned far position_pixel_x(Position pos);
unsigned far position_pixel_y(Position pos);
Position far position_midpoint(Position a, Position b);

/* math.c: heading between points, fractions of 256 */
unsigned far Fixed_To_Cardinal(unsigned left, unsigned right);
unsigned far Cardinal_To_Fixed(unsigned divisor, unsigned numerator);
unsigned far Desired_Facing256(int from_x, int from_y, int to_x, int to_y);
extern unsigned quadrants[4];
extern unsigned long slopes[32];

/* octant.asm: heading between two points in eighths of a turn */
int far coarse_heading(int x, int y, int u, int v);

/* iconload.c: loading of the map icons */
unsigned far icon_load(const char far *name, unsigned scratch,
    unsigned output);
void far icon_release(void);
extern unsigned long icon_used;
extern void far *icon_palettes;
extern int icon_palettes_borrowed;
extern void far *icon_indices;
extern int icon_indices_borrowed;

/* offsets.c: position tables of the map, sprite pointers */
extern int far unit_wobble_offsets[][2];
extern void far *far sprites[355];  /* v1.07: v1.0 has 354 */
extern long far area_offsets[33][8];

#endif
