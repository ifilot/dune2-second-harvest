/* References to objects: one word that names a unit, a structure or a
 * map tile. Orders, targets, partners and the scripts use it wherever a
 * thing of any of the three kinds may stand.
 *
 * Resident segment 1427 (directory row 29), 0001..0314. One original
 * source file; the names are assigned, not historical. The byte at
 * 1427:0000 is alignment.
 *
 * The kind is in the two high bits, and the rest depends on it:
 *   unit       4000h  the index into the unit pool (unitpool.c)
 *   structure  8000h  the index into the structure pool (strupool.c)
 *   tile       C000h  x in bits 1..6, y in bits 8..13; bits 0 and 7
 *                     are set, so that the 14 bits are the centre of
 *                     the tile in units of half a tile
 *   none       0      no kind: 0 stands for "nothing"
 * reference_kind turns these bits into the numbers REFERENCE_... of
 * types.h.
 *
 * Only reference_valid and, for units, reference_make ask whether the
 * object is still in the game. The other routines take a unit or
 * structure that is not there from the pool as it is.
 *
 * Build: bcc -ml -y.
 * v1.07: the file goes through the assembler; without an asm statement in
 * it, so by this pragma. EXACT: the call of a later routine in
 * reference_valid has a NOP behind it. */
#pragma inline
#include "dune2.h"
#include "g_data.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"
#include "g_tiles.h"

/* [1427:0001] Does a reference name something? A unit must be in use and
 * allocated, a structure in use. A tile always counts, and so does a
 * value other than 0 without a kind.
 *
 * ORIGINAL: the pointer to a structure is not tested for null, the one
 * to a unit is. */
int far reference_valid(unsigned value)
{
    int kind;
    Unit far *unit;
    /* EXACT: a copy of the parameter, and the kind through a local. */
    register unsigned target = value;
    register int index;

    if (!target) return 0;
    kind = reference_kind(target);
    index = reference_index(target);
    switch (kind) {
    case REFERENCE_UNIT:
        unit = unit_get(index);
        /* EXACT: two tests, each with its own return. */
        if (!unit) return 0;
        if ((unit->flags & (OBJECT_USED | OBJECT_ALLOCATED)) !=
            (OBJECT_USED | OBJECT_ALLOCATED))
            return 0;
        break;
    case REFERENCE_STRUCTURE:
        if (!(structure_by_index(index)->flags & OBJECT_USED)) return 0;
        break;
    default: break; /* EXACT */
    }
    return 1;
}

/* [1427:0084] The kind of a reference: REFERENCE_NONE, _TILE, _UNIT or
 * _STRUCTURE. */
int far reference_kind(unsigned target)
{
    switch (target & REFERENCE_KIND_BITS) {
    case REFERENCE_UNIT_BITS: return REFERENCE_UNIT;
    case REFERENCE_STRUCTURE_BITS: return REFERENCE_STRUCTURE;
    case REFERENCE_TILE_BITS: return REFERENCE_TILE;
    default: return REFERENCE_NONE;
    }
}

/* [1427:00B3] The index of a unit or structure, or the tile number
 * (y * 64 + x) of a tile. */
int far reference_index(unsigned target)
{
    int x, y;

    if ((target & REFERENCE_KIND_BITS) == REFERENCE_TILE_BITS) {
        /* EXACT: the casts and the mask. */
        y = ((int)target & 0x3f00) >> 2;
        x = ((int)target & 0x7e) >> 1;
        return (x | y) & REFERENCE_INDEX_BITS;
    }
    return target & REFERENCE_INDEX_BITS;
}

/* [1427:00EF] Make a reference.
 *
 *   index    of the unit or structure, or the tile number
 *   kind     REFERENCE_...
 *   returns  0 for another kind, and for a unit that is not allocated
 *
 * ORIGINAL: the index of a unit is not checked; past the pool unit_get
 * gives null, and the flags are read through it. */
unsigned far reference_make(register unsigned index, int kind)
{
    int x, y;

    switch (kind) {
    case REFERENCE_TILE:
        x = ((index & 0x3f) << 1) + 1;
        y = ((index & 0xfc0) << 2) + 0x80;
        return x | y | REFERENCE_TILE_BITS;
    case REFERENCE_UNIT:
        if (unit_get(index)->flags & OBJECT_ALLOCATED)
            return REFERENCE_UNIT_BITS | index;
        break;
    case REFERENCE_STRUCTURE: return REFERENCE_STRUCTURE_BITS | index;
    default: break;
    }
    return 0;
}

/* [1427:015E] The tile an object stands on; 0 without a kind. For a
 * structure it is the tile of its position, the first one it covers. */
int far reference_tile(register unsigned target)
{
    register int index;

    index = reference_index(target);
    switch (reference_kind(target)) {
    case REFERENCE_TILE: return index;
    case REFERENCE_UNIT: return position_tile(unit_get(index)->position);
    case REFERENCE_STRUCTURE:
        return position_tile(structure_by_index(index)->position);
    default: break;
    }
    return 0;
}

/* [1427:01B7] The position of an object; 0 without a kind. For a
 * structure it is the centre of the ground it covers, as layout_centers
 * gives it, for a tile the centre of the tile.
 *
 * ORIGINAL: for structures of 3 by 2 tiles the entry of layout_centers
 * (strudata.c) is a tile too far to the right. */
unsigned long far reference_position(register unsigned target)
{
    int x, y;
    unsigned long position;
    Structure far *structure;
    StructureType far *definition;
    register int index;

    index = reference_index(target);
    switch (reference_kind(target)) {
    case REFERENCE_TILE:
        /* The raw bits count half tiles, 128 position units each. */
        index = target & REFERENCE_INDEX_BITS;
        x = (index & 0x7f) << 7;
        y = index & 0x3f80;
        return position_make(x, y);
    case REFERENCE_UNIT: return unit_get(index)->position;
    case REFERENCE_STRUCTURE:
        structure = structure_by_index(index);
        definition = &structure_types[structure->type];
        /* EXACT: the sum through a local. */
        position = structure->position + layout_centers[definition->layout];
        return position;
    default: break;
    }
    return 0;
}

/* [1427:0280] The unit a reference names; null for another kind. */
Unit far *far reference_unit(register unsigned target)
{
    if (reference_kind(target) == REFERENCE_UNIT)
        return unit_get(reference_index(target));
    return 0;
}

/* [1427:02AA] The structure a reference names; null for another kind. */
Structure far *far reference_structure(register unsigned target)
{
    if (reference_kind(target) == REFERENCE_STRUCTURE)
        return structure_by_index(reference_index(target));
    return 0;
}

/* [1427:02D4] The unit or structure a reference names, as an Object;
 * null for a tile and without a kind. */
Object far *far reference_object(register unsigned target)
{
    switch (reference_kind(target)) {
    case REFERENCE_STRUCTURE:
        return (Object far *)structure_by_index(reference_index(target));
    case REFERENCE_UNIT:
        return (Object far *)unit_get(reference_index(target));
    default: break;
    }
    return 0;
}

/* v1.07: new. The distance from an object to a target, in position
 * units; for a structure the distance to the tile of it that faces the
 * object. It was a part of vm_edge_distance (scriptfn.c); vm_fire
 * (unitscr.c) now measures with it too.
 *
 * DEFECT: the layout is taken with the type of the object, a unit, and not
 * with that of the building as in v1.0. So the size used is that of another
 * building, UNIT_TANK (9) counts every target as a STRUCTURE_WINDTRAP (9),
 * and the tile can be a wrong one. The types from 19 on would read behind
 * structure_types; of those only the sandworm fires. */
unsigned far reference_edge_distance(Object far *object,
                                     register unsigned target)
{
    Structure far *building;
    unsigned distance;
    unsigned long position;
    register unsigned tile;

    building = reference_structure(target);
    if (building) {
        position = building->position;
        tile = position_tile(position);
        /* The direction from the building back to the object. */
        tile += layout_edges
            [structure_types[object->type].layout]
            [(Facing_To_8(position_heading(object->position, position)) + 4) &
             7];
        position = tile_center(tile);
    } else {
        position = reference_position(target);
    }
    /* ORIGINAL: script_object as in v1.0, not `object`; the two are the same
     * in both calls. */
    distance = position_distance(script_object->position, position);
    return distance;
}
