/* Houses and teams, and the links and references between objects.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_HOUSES_H
#define DUNE2_G_HOUSES_H

/* house.c: house pass: credits, power, deliveries */
void far house_update_all(void);
unsigned far house_unused(Script far *script);
unsigned far vm_house_harvester(Script far *script);
unsigned far vm_house_sound(Script far *script);
unsigned far vm_house_unit_create(Script far *script);
extern ScriptCallback house_callbacks[13];
extern long tick_house;
extern long tick_power;
extern long tick_starport;
extern long tick_reinforcement;
extern long tick_unused;
extern long tick_missile;
extern long tick_available;

/* houspool.c: house pool, the records of the houses in play */
House far *far house_first(PoolSearch far *cursor);
House far *far house_next(PoolSearch far *cursor);
House far *far house_get(int index);
unsigned long far house_pool_initialize(void far *buffer);
void far house_reset(void);
House far *far house_allocate(int slot);
void far house_remove(House far *house);
extern PoolSearch house_cursor_default;
extern House far *house_pool;
extern unsigned house_count;
extern House far *house_list[6];

/* team.c: team pass and team script callbacks */
void far team_update_all(void);
unsigned far team_unused(Script far *state);
unsigned far team_message(Script far *state);
unsigned far team_members(Script far *state);
unsigned far team_minimum(Script far *state);
unsigned far team_target(Script far *state);
unsigned far team_recruit(Script far *state);
unsigned far team_centroid(Script far *state);
unsigned far team_formation(Script far *state);
unsigned far team_attack(Script far *state);
unsigned far team_strike(Script far *state);
unsigned far team_action(Script far *state);
unsigned far team_restore(Script far *state);
extern Team far *script_team;
extern ScriptCallback team_callbacks[15];

/* teampool.c: team pool, the records of the teams */
Team far *far team_get(int index);
void far team_recount(void);
unsigned long far team_pool_initialize(void far *block);
void far team_reset(void);
Team far *far team_first(PoolSearch far *cursor, int owner);
Team far *far team_next(PoolSearch far *cursor);
Team far *far team_allocate(int index);
Team far *far team_create(int owner, int action, int kind, int minimum,
    int maximum);
void far team_remove(Team far *team);
extern Team far *team_pool;
extern int team_count;
extern PoolSearch team_cursor;
extern Team far *team_list[16];

/* teammemb.c: a unit joins or leaves a team */
int far team_leave(Unit far *unit);
int far team_join(Team far *team, Unit far *unit);

/* link.c: partner links between units and structures */
int far object_pair(unsigned first, unsigned second);
int far object_set_partner(Object far *item, unsigned link);
int far object_has_partner(Object far *item);
unsigned far object_partner(Object far *item);
int far object_unpair(Object far *item);
void far object_clear_partner(Object far *item);

/* refer.c: references to a unit, structure or tile */
int far reference_valid(unsigned value);
int far reference_kind(unsigned target);
int far reference_index(unsigned target);
unsigned far reference_make(unsigned index, int kind);
int far reference_tile(unsigned target);
unsigned long far reference_position(unsigned target);
Unit far *far reference_unit(unsigned target);
Structure far *far reference_structure(unsigned target);
Object far *far reference_object(unsigned target);
/* v1.07: new */
unsigned far reference_edge_distance(Object far *object, unsigned target);

#endif
