/* The script engine and the callbacks that all scripts share.
 * One section a source file: its routines, then its shared variables.
 * Include it as dune2.h says. */
#ifndef DUNE2_G_SCRIPT_H
#define DUNE2_G_SCRIPT_H

/* script.c: script engine: load, start, interrupt, step */
void far script_state_initialize(Script far *state, ScriptImage far *image);
void far script_state_select_entry(Script far *state, unsigned entry);
void far script_interrupt(Script far *state, unsigned entry);
int far script_ready(Script far *state);
int far script_step(Script far *state);
void far script_storage_release(ScriptImage far *image);
unsigned far script_resource_load(const char far *name, ScriptImage far *image,
    ScriptCallback far *callbacks, void far *storage);

/* scriptfn.c: script callbacks shared by the tables */
unsigned far vm_message(Script far *state);
unsigned far script_delay(Script far *state);
unsigned far vm_random_delay(Script far *state);
unsigned far vm_random_range(Script far *state);
unsigned far vm_distance(Script far *state);
unsigned far vm_edge_distance(Script far *state);
unsigned far vm_target_not_unit(Script far *state);
unsigned far vm_target_heading(Script far *state);
unsigned far vm_count_type(Script far *state);
unsigned far vm_target_index(Script far *state);
unsigned far vm_target_kind(Script far *state);
unsigned far vm_link_type(Script far *state);
unsigned far vm_sound(Script far *state);
unsigned far vm_find_spice(Script far *state);
unsigned far vm_usable(Script far *state);
unsigned far vm_other_owner(Script far *state);
unsigned far vm_building(Script far *state);
unsigned far vm_scenario_number(Script far *state);
unsigned far vm_dialog(Script far *state);
unsigned far vm_hint(Script far *state);

#endif
