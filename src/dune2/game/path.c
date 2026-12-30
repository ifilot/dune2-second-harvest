/* The path search: the steps from one tile to another around what is in
 * the way. The caller says by a cost routine what a step costs and which
 * tiles are closed.
 *
 * Resident segment 10CF (directory row 22), 000B..0688. One original
 * source file; the names are assigned, not historical.
 *
 * Main data
 *   Path         a route (map.h): start tile, cost, and steps. A step is
 *                a direction 0..7: 0 up, then clockwise in turns of 45
 *                degrees, so the odd ones are diagonal. STEP_END ends
 *                the list.
 *   path_result  the route find_path returns; there is only one
 *   cost, limit  cost(tile, direction) is the price of stepping onto a
 *                tile in a direction; above the limit it is closed
 *
 * How the routines relate
 *   find_path walks straight at the goal. Where the next tile is closed
 *   it looks for the far side of the obstacle, lets path_detour follow
 *   the edge of the obstacle on the left and on the right, and takes the
 *   cheaper way. path_reduce straightens each detour and the whole route
 *   and works out the cost. The one caller in the game is vm_path
 *   (unitscr.c), with path_price as the cost routine.
 *
 * Build: bcc -ml -y. */
#include <string.h>
#include "dune2.h"

typedef signed char far *PathSteps;
typedef int(far *PathCost)(int tile, int direction);

/* clang-format off */

/* [DS:3326] What a step in each direction adds to a tile number. */
int path_offsets[8] = { -64, -63, 1, 65, 64, 63, -1, -65 };

/* [DS:3336] What path_reduce does with two steps that follow each other,
 * by the turn between them in eighths, clockwise: 0 leaves them, 1 and 2
 * (-1 and -2) put one step in their place, turned that far from the first
 * when it is straight, TURN_BACK strikes out both. */
signed char path_turns[8] = { 0, 0, 1, 2, 3, -2, -1, 0 };
#define TURN_BACK 3

/* clang-format on */

/* [DS:82B8] The route found by find_path. The only uninitialized variable
 * of this file.
 * EXACT: defined in front of the declaration headers (dune2.h has the
 * reason). */
Path path_result;

#include "g_units.h"
#include "g_tiles.h"

#define RESULT path_result

/* Two values of a step that are no direction. */
#define STEP_END (-1)
#define STEP_REMOVED (-2) /* struck out by path_reduce */

/* The longest detour, and the room for one with its end mark. */
#define DETOUR_STEPS 100
#define DETOUR_SIZE 102


/* [10CF:000B] A direction turned by a number of eighths, clockwise. */
int far path_turn(int direction, int change)
{
    /* EXACT: in steps. */
    direction += change;
    direction &= 7;
    return direction;
}

/* [10CF:001D] The number of the next tile in a direction. The edge of the
 * map is not looked at. */
int far path_neighbor(int tile, int direction)
{
    return tile + path_offsets[direction];
}

/* [10CF:0030] Find a route.
 *
 *   start, goal  tile numbers
 *   steps        room for the steps, belongs to the caller
 *   capacity     its size, with the end mark
 *   returns      path_result; null without steps or cost
 *
 * The count of the result includes the end mark. The route may end short
 * of the goal: when the goal is closed, when no way round was found, or
 * when the room is used up. The result does not say so. */
Path far *far find_path(int start, register int goal, PathSteps steps,
                        int capacity, PathCost cost, int limit)
{
    int current, direction, forward, price, left_ok, right_ok, length;
    Path left, right;
    Path far *best;
    signed char left_steps[DETOUR_SIZE], right_steps[DETOUR_SIZE];
    register int next;

    /* An empty route. */
    if (!steps || !cost) return 0;
    RESULT.start = start;
    RESULT.cost = 0;
    RESULT.steps = steps;
    RESULT.steps[0] = STEP_END;
    RESULT.count = 0;
    capacity--; /* room for the end mark */
    current = start;
    while (RESULT.count < capacity) {
        if (current == goal) break;
        /* One step straight at the goal, if the next tile is open.
         * EXACT: two statements. */
        direction = tile_heading(current, goal) >> 5;
        direction &= 7;
        next = path_neighbor(current, direction);
        price = cost(next, direction);
        if (price <= limit) {
            RESULT.steps[RESULT.count] = direction;
            RESULT.count++;
            RESULT.cost += price;
        } else {
            /* It is closed: look for a way round. */
            if (next == goal) break;
            for (;;) {
                /* Straight on to the first open tile behind the closed
                 * ones; when the goal itself is closed, give up. */
                do {
                    if (next == goal) goto finish;
                    forward = tile_heading(next, goal) >> 5;
                    next = path_neighbor(next, forward);
                } while (cost(next, forward) > limit);
                /* Try to get there on both sides. */
                left.steps = left_steps;
                left.cost = 0;
                left.count = 0;
                left.start = current;
                left_ok = path_detour(next, &left, -1, direction, cost, limit);
                right.steps = right_steps;
                right.cost = 0;
                right.count = 0;
                right.start = current;
                right_ok = path_detour(next, &right, 1, direction, cost,
                                       limit);
                if (left_ok || right_ok) break;
                /* No way: on to the next closed tile, and try again
                 * with what is behind that; give up at the goal. */
                do {
                    if (next == goal) goto finish;
                    forward = tile_heading(next, goal) >> 5;
                    next = path_neighbor(next, forward);
                } while (cost(next, forward) <= limit);
            }
            /* Take the cheaper of the two ways, or as much of it as there
             * is room for. */
            best = &left;
            if (right_ok) {
                best = &right;
                if (left_ok) {
                    /* EXACT: right is set again. */
                    if (left.cost < right.cost)
                        best = &left;
                    else
                        best = &right;
                }
            }
            length = best->count;
            length = MINIMUM(length, capacity - RESULT.count);
            if (length > 0) {
                memcpy(RESULT.steps + RESULT.count, best->steps, length);
                RESULT.count += length;
            } else {
                break;
            }
            RESULT.cost += best->cost;
        }
        current = next;
    }
finish:
    /* Mark the end, straighten the route and work out its cost. */
    if (RESULT.count < capacity) {
        RESULT.steps[RESULT.count] = STEP_END;
        RESULT.count++;
    }
    path_reduce(&RESULT, cost, limit);
    return &RESULT;
}

/* [10CF:02AF] Follow the edge of an obstacle to a tile behind it.
 *
 *   goal     the tile to reach
 *   path     its start and steps are given; gets the steps, the cost and
 *            the count, here without the end mark
 *   side     -1 looks for an open tile counterclockwise, 1 clockwise
 *   blocked  the direction of the closed tile in front of the start
 *   returns  1 when the goal was reached; 0 when there is no way on, the
 *            walk comes back to the start, or it takes more than
 *            DETOUR_STEPS */
int far path_detour(int goal, Path far *path, register int side, int blocked,
                    PathCost cost, int limit)
{
    int direction, current;
    PathSteps steps;
    int count;
    register int next;

    if (!path || !cost) return 0;
    current = path->start;
    steps = path->steps;
    count = 0;
    while (count < DETOUR_STEPS) {
        /* Turn from the closed tile until a tile is open. A diagonal is
         * passed over when the straight step after it leads to the goal. */
        direction = blocked;
        for (;;) {
            direction = path_turn(direction, side);
            if ((direction & 1) &&
                path_neighbor(current, path_turn(direction, side)) == goal) {
                direction = path_turn(direction, side);
                next = path_neighbor(current, direction);
                break;
            }
            if (direction == blocked) return 0;
            next = path_neighbor(current, direction);
            if (cost(next, direction) <= limit) break;
        }
        *steps++ = direction;
        count++;
        if (next == goal) {
            *steps = STEP_END;
            path->count = count;
            path_reduce(path, cost, limit);
            path->count--;
            return 1;
        }
        if (path->start == next) return 0;
        /* Three eighths back counts as closed, to stay at the edge. */
        blocked = path_turn(direction, -side * 3);
        current = next;
    }
    return 0;
}

/* [10CF:03EB] Straighten a route and work out its cost.
 *
 *   path     count steps from start; gets the new steps, cost and count,
 *            with the end mark
 *   returns  the count; 0 when an argument is null
 *
 * Two steps with a turn of 90 degrees or more between them are replaced:
 *   - there and back again: both go;
 *   - 90 degrees between two diagonal steps: two straight steps, if the
 *     tile between them is open;
 *   - any other: one step that leads to the same tile.
 * After a replacement by one step this step is compared with the one in
 * front of it.
 *
 * DEFECT: tile is to be the place where the step previous begins. When
 * a step there and back is struck out it is not moved back to the step
 * in front, so a test that follows may look at a wrong tile. */
int far path_reduce(Path far *path, PathCost cost, int limit)
{
    PathSteps previous, current;
    signed char change;
    int direction;
    register int tile;

    if (!path || !path->steps || !cost) return 0;
    path->steps[path->count] = STEP_END;
    tile = path->start;

    /* Go through the steps and replace each pair that turns too far. */
    if (path->count > 1) {
        current = path->steps + 1;
        while (*current != STEP_END) {
            previous = current - 1;
            while (*previous == STEP_REMOVED && path->steps != previous)
                previous--;
            if (*previous == STEP_REMOVED) goto advance;
            /* previous is the last step that is left. */
            change = *current - *previous;
            if (change < 0) change += 8;
            change = path_turns[change];
            if (change == TURN_BACK) {
                *previous = STEP_REMOVED;
                *current = STEP_REMOVED;
                goto advance;
            }
            if (change != 0) {
                if (*previous & 1) { /* a diagonal step */
                    direction = path_turn(*previous, change < 0 ? -1 : 1);
                    if ((change < 0 ? -change : change) == 1) {
                        /* The second step is diagonal too. */
                        if (cost(path_neighbor(tile, direction), direction) <=
                            limit) {
                            *current = direction;
                            *previous = direction;
                        }
                        goto keep;
                    }
                } else {
                    direction = path_turn(*previous, change);
                }
                *current = direction;
                *previous = STEP_REMOVED;
                while (*previous == STEP_REMOVED && path->steps != previous)
                    previous--;
                if (*previous != STEP_REMOVED)
                    tile = path_neighbor(tile, path_turn(*previous, 4));
                else
                    tile = path->start;
                continue;
            }
        keep:
            tile = path_neighbor(tile, *previous);
        advance:
            current++;
        }
    }

    /* Close the gaps, and add up the cost. */
    previous = path->steps;
    current = path->steps;
    tile = path->start;
    path->cost = 0;
    path->count = 0;
    while (*current != STEP_END) {
        if (*current != STEP_REMOVED) {
            tile = path_neighbor(tile, *current);
            path->cost += cost(tile, *current);
            path->count++;
            *previous++ = *current;
        }
        current++;
    }
    path->count++;
    *previous = STEP_END;
    return path->count;
}
