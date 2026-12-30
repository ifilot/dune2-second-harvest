/* Links between a unit and the structure or unit it is about to meet: a
 * carryall and its load, a harvester and its refinery.
 *
 * Resident segment 09E8 (directory row 10), 000F..02B0. One original
 * source file; the names are assigned, not historical. The bytes
 * 09E8:0000..000E are the end of the last routine of row 9.
 *
 * Main data
 *   script.variables[VAR_LINK]  of a unit or structure: the reference
 *                               of its partner, 0 none. The scripts read
 *                               it as well.
 *   Object.link                 is something else: the index of the
 *                               unit held inside. This file only looks
 *                               at it.
 *
 * How the routines relate
 *   object_pair links two objects to each other, after object_unpair
 *   has removed the links they had; object_set_partner and
 *   object_clear_partner change one side. A structure that shows its
 *   links changes its animation with each of these two.
 *
 * Build: bcc -ml. */

#include "dune2.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_houses.h"

/* Is this a structure that holds no unit and whose state follows the
 * link? */
#define SHOWS_LINK(item)                                                      \
    (!((item)->events & OBJECT_EVENT_IS_UNIT) &&                              \
     (structure_types[(item)->type].flags & TYPE_SHOWS_PARTNER) &&            \
     !linked_unit(item))

/* [09E8:000F] Link two objects to each other, after removing the links
 * they had.
 *
 *   first, second  references of units or structures
 *   returns        0 if one of them is invalid or is no object, else 1
 *
 * ORIGINAL: two objects that both have the same third one as partner are
 * left as they are, and the result is still 1. */
int far object_pair(unsigned first, unsigned second)
{
    Object far *a;
    Object far *b;

    if (!reference_valid(first) || !reference_valid(second)) return 0;
    a = reference_object(first);
    b = reference_object(second);
    if (!a || !b) return 0;
    if (object_partner(a) != object_partner(b)) {
        object_unpair(a);
        object_unpair(b);
    }
    if (!object_has_partner(a)) {
        object_set_partner(a, second);
        object_set_partner(b, first);
    }
    return 1;
}

/* [09E8:00D9] Set the partner of an object; the other side is not
 * touched. A structure that shows its links becomes busy.
 *
 *   link     the reference of the partner
 *   returns  0 for a null object, else 1 */
int far object_set_partner(Object far *item, unsigned link)
{
    if (!item) return 0;
    item->script.variables[VAR_LINK] = link;
    if (SHOWS_LINK(item))
        structure_set_state((Structure far *)item, STRUCTURE_STATE_BUSY);
    return 1;
}

/* [09E8:0144] Does the object have a partner? 0 for a null object. */
int far object_has_partner(Object far *item)
{
    if (item) return object_partner(item) != 0;
    return 0;
}

/* [09E8:016F] The reference of the partner of an object, 0 if it has
 * none or the object is null. */
unsigned far object_partner(Object far *item)
{
    if (item) return item->script.variables[VAR_LINK];
    return 0;
}

/* [09E8:0189] Remove the link of an object on both sides. The partner
 * loses its link even if that names another object.
 *
 *   returns  always 0
 *
 * DEFECT: the test of target_move against the link comes when the link
 * of the partner has been cleared already. It is true only for a target
 * of 0, so a partner that was on its way here keeps its target. */
int far object_unpair(Object far *item)
{
    Object far *other;
    Unit far *unit;
    unsigned link;

    if (item) {
        link = item->script.variables[VAR_LINK];
        other = reference_object(link);
        object_clear_partner(item);
        object_clear_partner(other);
        if (link) {
            other = 0; /* EXACT */
            unit = reference_unit(link);
            if (unit) {
                other = (Object far *)unit;
                if (unit->target_move == unit->script.variables[VAR_LINK])
                    unit->target_move = 0;
            } else if (reference_structure(link)) { /* EXACT: twice */
                other = (Object far *)reference_structure(link);
            }
            if (other) other->script.variables[VAR_LINK] = 0;
            item->script.variables[VAR_LINK] = 0;
        }
    }
    return 0;
}

/* [09E8:024E] Clear the partner of an object, which may be null; the
 * other side is not touched. A structure that shows its links becomes
 * idle. */
void far object_clear_partner(Object far *item)
{
    if (!item) return;
    item->script.variables[VAR_LINK] = 0;
    if (SHOWS_LINK(item))
        structure_set_state((Structure far *)item, STRUCTURE_STATE_IDLE);
}
