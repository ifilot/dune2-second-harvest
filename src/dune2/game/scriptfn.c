/* The routines of the game that scripts call by number and that are not
 * tied to one kind of object: waiting, random numbers, messages, and
 * questions about a target.
 *
 * Resident segment 0CA8 (directory row 13), 0003..06FB. One original
 * source file; the names are assigned, not historical. The bytes
 * 0CA8:0000..0002 belong to the file before.
 *
 * Main data
 *   script_object  OBJECT: the unit or structure whose script runs, set
 *                  by unitscr.c and struscr.c. For a team it is not
 *                  set; the routines teams use do not need it.
 *   Script         the state of that script (script.h), the argument of
 *                  every routine here
 *
 * How the routines relate
 *   script_step (script.c) calls these routines through a table and
 *   makes the result the result word of the script. The number in front
 *   of a comment is the place in the table of units, unit_callbacks
 *   (unitscr.c); the places in structure_callbacks (struscr.c) and
 *   team_callbacks (team.c) are named where there are any, and so are
 *   those in house_callbacks (house.c), a table that no program is
 *   loaded with. The arguments lie on the stack of the script, the first
 *   on top; they stay there.
 *
 * Most targets are references (refer.c).
 *
 * Build: bcc -ml -y -i64. */
#include <stdio.h>
#include "dune2.h"
#include "g_data.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_script.h"
#include "g_tiles.h"
#include "g_widget.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_memory.h"
#include "e_time.h"

/* An argument of the callback; 0 is the first. */
#define PARAM(n) state->stack[state->stack_index + (n)]
/* The object the script runs for, and its position. */
#define OBJECT script_object
#define ORIGIN (script_object->position)
/* A text of the script program by number. The text chunk begins with a
 * table of offsets, high byte first. */
#define SCRIPT_TEXT_AT(n) \
    ((char far *)state->image->text + word_swap_bytes(state->image->text[n]))

/* What vm_distance and vm_edge_distance return without a target. */
#define NO_DISTANCE 65535

/* [0CA8:0003] Callback 2, structures 5, houses 2: show a text of the
 * script in the message bar. The arguments are the number of the text and
 * three numbers to print in it. Returns 0.
 *
 * ORIGINAL: the finished text is handed on as a format again. */
unsigned far vm_message(Script far *state)
{
    const char far *format = SCRIPT_TEXT_AT(PARAM(0));

    sprintf(text_buffer, format, PARAM(1), PARAM(2), PARAM(3));
    message_bar_update(text_buffer, 0);
    return 0;
}

/* [0CA8:00B4] Callback 16, structures 0, teams 0, houses 0: wait. The
 * argument is a time in ticks; a fifth of it is written to the member
 * delay of the record the script belongs to, which counts rounds. A
 * round of units and structures is 5 ticks, one of teams 5 to 12
 * (team_update_all). Returns the rounds.
 *
 * The delay is the word in front of the Script in a Unit, a Structure and
 * a Team alike. */
unsigned far script_delay(Script far *state)
{
    int far *delay;
    int rounds = PARAM(0) / 5;

    /* EXACT: in these steps, here and in vm_random_delay. */
    delay = (int far *)state;
    delay--;
    *delay = rounds;
    return rounds;
}

/* [0CA8:00F3] Callback 60, teams 10: as script_delay, with a random time
 * from 0 to the argument.
 *
 * ORIGINAL: the division is unsigned here and signed in script_delay. */
unsigned far vm_random_delay(Script far *state)
{
    unsigned far *delay;
    register unsigned rounds = Fixed_To_Cardinal(PARAM(0), random_next()) / 5;

    delay = (unsigned far *)state;
    delay--;
    *delay = rounds;
    return rounds;
}

/* [0CA8:0142] Callback 23, houses 3: a random number between the two
 * arguments, both included, in either order. */
unsigned far vm_random_range(Script far *state)
{
    return random_range(PARAM(0), PARAM(1));
}

/* [0CA8:0177] Callback, houses 7: the number of the scenario. */
unsigned far vm_scenario_number(Script far *state)
{
    return scenario_number;
}

/* [0CA8:0181] Callback, teams 11, houses 10: show a text of the script in
 * a window and wait for a key. Returns the key. */
unsigned far vm_dialog(Script far *state)
{
    return dialog_show(SCRIPT_TEXT_AT(PARAM(0)), -1); /* no picture */
}

/* [0CA8:01CF] Callback, houses 11: show a hint of the game by number,
 * once. Returns the key that ended it, 0 when it was not shown. */
unsigned far vm_hint(Script far *state)
{
    return hint_show(PARAM(0), -1); /* no picture */
}

/* [0CA8:01F4] Callback 3: the distance from the object to a target, in
 * position units; NO_DISTANCE when the target is not valid. */
unsigned far vm_distance(Script far *state)
{
    unsigned distance;
    register unsigned target = PARAM(0);

    if (reference_valid(target)) {
        /* EXACT: the result through a local, here and below. */
        distance = position_distance(ORIGIN, reference_position(target));
        return distance;
    }
    return NO_DISTANCE;
}

/* [0CA8:0248] Callback 62: as vm_distance, but for a structure the
 * distance to the middle of the tile of it that faces the object, not to
 * its centre. */
unsigned far vm_edge_distance(Script far *state)
{
    unsigned distance;
    unsigned long position;
    Structure far *building;
    register unsigned target = PARAM(0);
    register unsigned tile;

    if (reference_valid(target)) {
        building = reference_structure(target);
        if (building) {
            position = building->position;
            tile = position_tile(position);
            /* The direction from the building back to the object. */
            tile += layout_edges
                [structure_types[building->type].layout]
                [(Facing_To_8(position_heading(ORIGIN, position)) + 4) & 7];
            position = tile_center(tile);
        } else {
            position = reference_position(target);
        }
        distance = position_distance(ORIGIN, position);
        return distance;
    }
    return NO_DISTANCE;
}

/* [0CA8:0336] Callback 59: 0 when the target is a unit, else 1.
 *
 * In full: 1 for a structure whose record has the index the target names,
 * 1 for a tile, for no target and for a reference whose index is past
 * the pool, 0 for any other structure and for a unit in any state. */
unsigned far vm_target_not_unit(Script far *state)
{
    Structure far *structure;
    register unsigned target = PARAM(0);

    structure = reference_structure(target);
    if (structure &&
        reference_make(structure->index, REFERENCE_STRUCTURE) == target)
        return 1;
    return reference_object(target) == 0;
}

/* [0CA8:0398] Callback 56: the heading of the body of a target unit
 * (0..255); 128 when the target is not a unit. */
unsigned far vm_target_heading(Script far *state)
{
    Unit far *unit = reference_unit(PARAM(0));

    if (unit) return unit->facing[0].current;
    return 128;
}

/* [0CA8:03D9] Callback 50: how many units of a type (-1 any) fight for
 * the owner of the object. Units off the map are not counted (unit_first
 * passes over them). */
unsigned far vm_count_type(Script far *state)
{
    Unit far *item;
    register unsigned count = 0;

    for (item = unit_first(0, OBJECT->owner, PARAM(0)); item;
         item = unit_next(0))
        count++;
    return count;
}

/* [0CA8:0434] Callback 46: the index of a target, or its tile number; -1
 * when it is not valid. */
unsigned far vm_target_index(Script far *state)
{
    register unsigned target = PARAM(0);

    if (reference_valid(target)) return reference_index(target);
    return -1;
}

/* [0CA8:0467] Callback 45: the kind of a target, REFERENCE_...; -1 when it
 * is not valid. */
unsigned far vm_target_kind(Script far *state)
{
    register unsigned target = PARAM(0);

    if (reference_valid(target)) return reference_kind(target);
    return -1;
}

/* [0CA8:049A] Callback 44: the type of the unit in the link of the object;
 * -1 when there is none. */
unsigned far vm_link_type(Script far *state)
{
    Unit far *linked;

    if (OBJECT->link != -1) {
        linked = unit_get(OBJECT->link); /* EXACT: through a local */
        return linked->type;
    }
    return -1;
}

/* [0CA8:04D4] Callback 38: play a sound effect by number at the place of
 * the object. Returns 0. */
unsigned far vm_sound(Script far *state)
{
    audio_effect_play(PARAM(0), OBJECT->position);
    return 0;
}

/* [0CA8:0504] Callback 41: a tile with spice near the object, as a
 * reference; the argument is how many tiles away to look. Returns 0 when
 * no spice counts. Search_For_Spice (map.c) chooses the tile. */
unsigned far vm_find_spice(Script far *state)
{
    register unsigned tile = Search_For_Spice(position_tile(OBJECT->position),
                                              PARAM(0), OBJECT->owner);

    if (tile) return reference_make(tile, REFERENCE_TILE);
    return 0;
}

/* [0CA8:055C] Callback 17: 1 when the target is a unit or structure that
 * is in use, on the map, and not of another house; else 0. A target in
 * use that is not valid any more (a dying unit of the player) gives 1
 * whatever its house: vm_other_owner is 0 for it. */
unsigned far vm_usable(Script far *state)
{
    Object far *target;
    unsigned encoded = PARAM(0); /* EXACT */

    target = reference_object(encoded);
    if (target &&
        (target->flags & (OBJECT_USED | OBJECT_OFF_MAP)) == OBJECT_USED)
        return !vm_other_owner(state);
    return 0;
}

/* [0CA8:05BA] Callback 13: 1 when the target is a unit or structure of
 * another house than the object; 0 also for a tile and a target that is
 * not valid. An allied house is another one. The target, if a unit, counts
 * for the house it fights for (unit_house), the object for its owner. */
unsigned far vm_other_owner(Script far *state)
{
    register unsigned target = PARAM(0);

    if (reference_valid(target)) {
        switch (reference_kind(target)) {
        case REFERENCE_UNIT:
            return unit_house(reference_unit(target)) != OBJECT->owner;
        case REFERENCE_STRUCTURE:
            return reference_structure(target)->owner != OBJECT->owner;
        default: break; /* EXACT */
        }
    }
    return 0;
}

/* [0CA8:0642] Callback 24: is a building of the owner of the object idle?
 *
 *   argument  a reference to a structure, or a structure type
 *   returns   for a reference 1 or 0; for a type a reference to the first
 *             idle structure of the type, 0 when there is none
 *
 * ORIGINAL: the pointer to the structure of a reference is not tested. */
unsigned far vm_building(Script far *state)
{
    Structure far *building;
    register unsigned target = PARAM(0);

    if (target & REFERENCE_KIND_BITS) {
        if (reference_kind(target) == REFERENCE_STRUCTURE) {
            building = reference_structure(target);
            if (building->owner == OBJECT->owner &&
                building->state == STRUCTURE_STATE_IDLE)
                return 1;
        }
        return 0;
    } else { /* EXACT: the else after a return */
        for (building = structure_first(0, OBJECT->owner, target); building;
             building = structure_next(0)) {
            if (building->state == STRUCTURE_STATE_IDLE)
                return reference_make(building->index, REFERENCE_STRUCTURE);
        }
    }
    return 0;
}
