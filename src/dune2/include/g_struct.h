/* Structures: their pool, types and behaviour.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_STRUCT_H
#define DUNE2_G_STRUCT_H

/* structur.c: placing, damage, factories and power of structures */
Structure far *far structure_create(int index, int type, int owner, int tile);
int far structure_place(Structure far *building, int tile);
int far wall_connect(int tile, int spread);
void far structure_stamp(Structure far *building);
int far structure_has_slab(int type, int owner);
int far structure_site(int tile, int type);
void far structure_death(Structure far *building);
void far structure_retire(Structure far *building);
int far structure_damage(Structure far *building, int damage, int effects);
void far structure_set_state(Structure far *building, int state);
unsigned long far structure_mask(int owner);
int far structure_request(Structure far *building, int command);
unsigned long far structure_options(Structure far *building);
void far structure_cancel(Structure far *building);
void far structure_power(int owner);
void far structure_hp_max(int owner);
unsigned far structure_priority(Unit far *unit, Structure far *building);
Structure far *far structure_target(Unit far *unit, int mode);
void far structure_reveal(Structure far *building);
int far exit_tile(Structure far *building, int toward_spice);
int far structure_can_upgrade(Structure far *building);
int far structure_upgrade(Structure far *building, int enable,
    void far *button);
int far structure_repair(Structure far *building, int enable,
    void far *button);
void far structure_forget(Structure far *building);
extern unsigned char far wall_codes[74];
extern int wall_steps[4];
extern unsigned char wall_lookup[256];
extern int wall_ready;

/* struscr.c: structure pass, script callbacks */
void far structure_update_all(void);
unsigned far build_unused(Script far *script);
unsigned far build_get(Script far *script);
unsigned far vm_structure_linked(Script far *script);
unsigned far vm_structure_find_carrier(Script far *script);
unsigned far build_set(Script far *script);
unsigned far vm_structure_deploy(Script far *script);
unsigned far vm_structure_find_target(Script far *script);
unsigned far vm_structure_rotate_turret(Script far *script);
unsigned far vm_structure_direction(Script far *script);
unsigned far vm_structure_unit_clear(Script far *script);
unsigned far vm_structure_fire(Script far *script);
unsigned far vm_structure_voice(Script far *script);
unsigned far vm_structure_uncover(Script far *script);
unsigned far vm_structure_refine(Script far *script);
unsigned far vm_structure_explode(Script far *script);
unsigned far vm_structure_destroy(Script far *script);
extern ScriptCallback structure_callbacks[25];
extern StructureType far *script_structure_type;
extern Structure far *script_structure;

/* strupool.c: structure pool and the list of structures in use */
Structure far *far structure_allocate(int requested, int type);
void far structure_recount(void);
unsigned long far structure_pool_initialize(void far *buffer);
void far structure_reset(void);
Structure far *far structure_first(PoolSearch far *cursor, int owner,
    int type);
Structure far *far structure_next(PoolSearch far *cursor);
void far structure_free(Structure far *structure);
Structure far *far structure_by_index(int index);
extern Structure far *structure_pool;
extern unsigned structure_count;
extern PoolSearch structure_cursor;
extern Structure far *structure_list[102];

/* strudata.c: the 19 structure types, layouts, animations; structure type
 * from its name */
int far structure_type_by_name(char far *name);
extern StructureType far structure_types[STRUCTURE_TYPES];
extern unsigned far structure_rubble[];
extern unsigned far structure_idle[];
extern int layout_tile_offsets[7][9];
extern unsigned layout_edges[7][8];
extern int layout_tile_counts[7];
extern int layout_neighbors[7][16];
extern Size layout_sizes[7];
extern Position layout_centers[7];

#endif
