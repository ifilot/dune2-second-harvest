/* Units: their pool, types, behaviour and paths.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_UNITS_H
#define DUNE2_G_UNITS_H

/* unit.c: movement, creation, damage and targets of units */
int far unit_action_button(Widget far *button);
int far unit_move(Unit far *unit, int distance);
Unit far *far unit_create(int slot, int type, int owner,
    unsigned long position, int heading);
int far unit_damage(Unit far *unit, int damage, int effects);
int far unit_blocked(Unit far *unit);
void far unit_select(Unit far *unit);
void far unit_remove(Unit far *unit);
unsigned far unit_priority(Unit far *unit, Unit far *target);
Unit far *far unit_target(Unit far *unit, int policy);
int far prey_score(Unit far *actor, Unit far *target);
Unit far *far prey_find(Unit far *actor);
int far unit_begin_step(Unit far *unit);
int far deviate(Unit far *unit, unsigned chance);
int far unit_recover(Unit far *unit, int amount);
void far unit_set_target(Unit far *unit, unsigned value);
void far unit_set_goal(Unit far *unit, unsigned value);
void far request_heading(Unit far *unit, int angle, int snap, int turret);
void far *far unit_turn(Unit far *unit, int level);
void far unit_speed(Unit far *unit, unsigned requested);
long far unit_move_tick(Unit far *unit);
int far harvester_ensure(int owner);
Unit far *far unit_deliver(int owner, int type, unsigned destination);
Unit far *far projectile_create(unsigned long origin, int kind, int house,
    int damage, unsigned target);
void far unit_describe(Unit far *unit);
int far place_unit(Unit far *unit, unsigned long position);
void far unit_store(Unit far *unit);
void far unit_reveal(Unit far *unit);
Unit far *far find_carrier(int kind, int house, unsigned target, int create);
void far unit_enter(Unit far *unit, Structure far *building);
int far pick_tile(int index);
int far unit_access(Unit far *unit, Structure far *building);
int far step_cost(Unit far *unit, int tile, int direction);
int far unit_home(Unit far *unit);
Unit far *far linked_unit(Object far *item);
Structure far *far linked_building(Object far *item);
unsigned far choose_target(Unit far *unit, int mode);
int far unit_house(Unit far *unit);
void far unit_untarget(Unit far *unit);
int far unit_deactivate(Unit far *unit);
extern int pick_offsets[9];
extern Offset blast_offsets[17];

/* unitscr.c: unit pass, change of action, script callbacks */
void far unit_set_action(Unit far *unit, int order);
void far unit_update_all(void);
unsigned far unit_unused(Script far *script);
unsigned far vm_priority(Script far *script);
unsigned far vm_choose(Script far *script);
unsigned far vm_unload(Script far *script);
unsigned far vm_pickup(Script far *script);
unsigned far vm_stop(Script far *script);
unsigned far vm_speed(Script far *script);
unsigned far vm_wreck_image(Script far *script);
unsigned far vm_glide(Script far *script);
unsigned far vm_retire(Script far *script);
unsigned far vm_explode(Script far *script);
unsigned far vm_barrage(Script far *script);
unsigned far vm_fire(Script far *script);
unsigned far vm_face(Script far *script);
unsigned far vm_track(Script far *script);
unsigned far vm_direction(Script far *script);
unsigned far vm_destination(Script far *script);
unsigned far vm_aim(Script far *script);
unsigned far vm_reorder(Script far *script);
unsigned far vm_default_order(Script far *script);
unsigned far vm_approach(Script far *script);
unsigned far vm_query(Script far *script);
int far path_price(int tile, int direction);
unsigned far vm_path(Script far *script);
unsigned far vm_reserve(Script far *script);
unsigned far vm_linked_load(Script far *script);
unsigned far vm_loaded(Script far *script);
unsigned far vm_stamp(Script far *script);
unsigned far vm_spawn(Script far *script);
unsigned far vm_request_carrier(Script far *script);
unsigned far vm_release_carrier(Script far *script);
unsigned far vm_available(Script far *script);
unsigned far vm_destroyed(Script far *script);
unsigned far vm_reveal(Script far *script);
unsigned far vm_harvest(Script far *script);
unsigned far vm_drop_check(Script far *script);
unsigned far vm_nearby(Script far *script);
unsigned far vm_idle(Script far *script);
unsigned far vm_route_building(Script far *script);
unsigned far vm_deploy(Script far *script);
unsigned far vm_prey(Script far *script);
unsigned far vm_reciprocal(Script far *script);
unsigned far vm_blink(Script far *script);
extern ScriptCallback unit_callbacks[64];
extern Unit far *script_unit;
extern UnitType far *script_definition;
extern long tick_unit_move;
extern long tick_unit_rotate;
extern long tick_unit_blink;
extern long tick_unit_target;
extern long tick_unit_script;
extern long tick_unit_frame;
extern long tick_unit_deviation;
extern int deploy_offsets[4];
extern char path_scratch[40];

/* unitpool.c: unit pool and the list of units in play */
Unit far *far unit_first(PoolSearch far *cursor, int house, int type);
Unit far *far unit_next(PoolSearch far *cursor);
Unit far *far unit_allocate(int requested, int type, int owner);
void far unit_list_sort_pass(void);
unsigned long far unit_pool_initialize(void far *block);
void far unit_recount(void);
void far unit_list_reset(void);
int far unit_exists(int house, int type);
void far unit_free(Unit far *unit);
Unit far *far unit_get(int index);
Team far *far unit_team(Unit far *unit);
extern Unit far *unit_pool;
extern Unit far *unit_list[UNIT_POOL];
extern PoolSearch unit_cursor;
extern int unit_list_count;

/* unitdata.c: the 27 unit types; unit type from its name */
int far scenario_unit(const char far *name);
extern UnitType far unit_types[UNIT_TYPES];

/* path.c: path search, the steps from one tile to another */
Path far *far find_path(int start, int goal, char far *steps, int capacity,
    int (far *cost)(int, int), int limit);
int far path_turn(int direction, int change);
int far path_neighbor(int tile, int direction);
int far path_detour(int goal, Path far *path, int side, int blocked,
    int (far *cost)(int, int), int limit);
int far path_reduce(Path far *path, int (far *cost)(int, int), int limit);
extern int path_offsets[8];
extern char path_turns[8];
extern Path path_result;

#endif
