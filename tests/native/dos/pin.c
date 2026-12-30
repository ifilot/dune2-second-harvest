/* The port tied to a recording of DOS: linked into the program only when the
 * build has -DDUNE2_PIN=<this file>, see pin_replay.py.
 *
 * The recording (dos_probe.py --log) has the calls of several hundred
 * functions of the original in their order, and for every interrupt that it
 * took the number of calls before it. Here the clock of the machine stands
 * still. The compiler calls __cyg_profile_func_enter and _exit around every
 * function of the game and the library (-finstrument-functions), so the port
 * counts the same calls, and an interrupt comes after the same call as in
 * DOS; not by any count of time. So the port makes as many passes of the main
 * loop between two ticks as DOS did, and gets each key and click in the same
 * pass. Every counted call is compared with the call of DOS of that number.
 *
 * Between two counted calls the place is the first at which the port is in
 * the same function, called by the same functions, at a call, a return or a
 * branch (-fsanitize-coverage=trace-pc); else the last before the
 * next counted call, or the first at which the port waits.
 *
 * Where a function reads a clock, only the places count, as long as there are
 * any, at which the port has done the last read that stands in front of the
 * instruction at which DOS was.
 *
 * That first place can be the wrong one: the interrupt may have come after
 * the function had read the clock, not before. So the program forks at each
 * such place. The child gets the interrupt there; if it then makes another
 * call than DOS, draws another number, has something due at another moment, or
 * waits for an interrupt that DOS had later, it leaves with RETRY, and its
 * parent goes on to the next place. BACK processes wait like that, the older
 * ones are ended. When another place was the right one, it is remembered for
 * the instruction at which DOS was, and tried first when DOS is there again.
 * When nothing helps, the difference is counted and the run goes on.
 *
 * Forks are most of the time of a run, and the same program finds the same
 * places again. So a run writes down where each interrupt came at last, as the
 * number of looks since the last counted call or interrupt (DUNE2_PIN_WAY names
 * the file; pin_replay.py keeps it), and the next one goes there at once. All
 * that is compared is compared as before. It forks at every KEEP-th record
 * only. When something differs, because the program is another one now, it
 * goes back to that record and searches from there until AFTER records past
 * the difference, and then follows the file again.
 *
 * DUNE2_PIN_LOG names the list that pin_replay.py wrote, one line each:
 *   F address number name    a function to count
 *   I number                 leave that one out
 *   V address name           a variable of 4 bytes: when something is due
 *   R address number         a call of host_service in front of the read of a
 *                            clock: which one it is in its function
 *   S state                  what srand made of the time of day in DOS
 *   T place values calls rand next x y n address... clocks    an interrupt of
 *       the timer: a number for the instruction at which DOS was, the values
 *       of those variables, the calls before it, the states of the two random
 *       generators, where the game has the pointer, and the functions at work, innermost first, as addresses
 *       in this program, 0 for one that it does not have, and :number, how
 *       many of its reads of a clock are in front of the place in the code of
 *       DOS; the three clocks
 *   M place values calls rand next x y n address... x y buttons     the mouse
 *   K place values calls rand next x y n address... code            the keyboard
 *   P name number    write the picture to DUNE2_PIN_OUT/name.ppm. With a number,
 *       0 for the first, the memory in front of the map was looked at in DOS at
 *       this moment: that block of DUNE2_PIN_FRONT goes in front of the map
 *       of the port (front, below)
 *   E                the end: leave
 * DUNE2_PIN_CALLS is the file with the calls of DOS, a word for each, the
 * number of the function. The answer is on standard error, a line for each P
 * and one at the end:
 *   pin NAME record N tick T calls C exact A near B late L lost D other E
 * exact: in the same function. near: after the same call. late: the port had
 * made more calls, lost: it waited and had made less. other: calls that the
 * port made and DOS did not, or DOS and not the port. The states of the
 * generators and the variables are compared at each interrupt: "unlike"
 * counts the interrupts at which they differed, "clock" those at which a
 * clock did; the variables and clocks are then set right.
 *
 * A call of DOS has 8000h more while a sample plays. The end of a sample is
 * no work of the timer; it comes here with the first call that lacks it. */
#include "../../../src/native/dos/dos.h"
#include "../../../src/native/dos/machine/machine.h"
#include "../../../src/native/dos/rtl/dos_rtl.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#define QUIET __attribute__((no_instrument_function))

/* The port waits: so many calls of host_service, or so many events, or so
 * many at places that were tried before, or so many calls that DOS did not
 * make, without an interrupt. */
#define WAITS 30 /* the place is not known: near enough */
#define LOST 600
#define IDLE 10000000
#define REFUSED 200000
#define ALONE 3000

#define BACK 40   /* processes that wait */
#define TRIES 200 /* places for one interrupt, or DUNE2_PIN_TRIES; 60 were too few for a tick between the two
                   * reads of the clock in credit_draw (starport, v1.07) */
#define BLOCKS 40 /* and so many at a branch, not a call or a return */
#define TURNS 8
#define TWICE 2   /* one place in a loop counts so often */
#define TURNED 240 /* and when nothing else helps, so often in all: the loop over the 110 image stamps with a tick
                    * in one of its turns (campaign_harkonnen, v1.07) */
#define RETRY 75
#define FILES 40
#define SEARCH 400 /* calls of DOS that are searched for one of the port */

#define KEEP 400  /* on a known way: records from one fork to the next */
#define AFTER 40  /* and so many are searched past a difference */
#define SAMPLES 65536

#define DEEP 256
#define CHAIN 9
#define TABLE 4096
#define SITES 1024
#define PLACES 65536
#define WATCHED 48
#define NUMBER 0x3ff
#define FRONT (4 * 4096) /* bytes in front of the map, dos_map_room */
#define PLAYS 0x8000

extern int32_t random_generator_state;
extern uint32_t clock_ticks, clock_ui_ticks, clock_game_ticks;
extern int32_t clock_countdown;
extern void *map_records;
extern int16_t mouse_x, mouse_y;
extern uint16_t mouse_lock;
extern int16_t mouse_hide_depth;
void dos_rand_set(uint32_t state);
void machine_irq_now(void);
void machine_mouse_now(int x, int y, unsigned buttons);
void machine_key_now(uint8_t code);
void sbdig_end(void);
bool sbdig_plays(void);

typedef struct {
    char what;
    uint32_t place, values[WATCHED], calls, rand, next;
    int16_t x, y;
    int count;
    uintptr_t chain[CHAIN];
    int reads[CHAIN]; /* -1: not known */
    int value[3];
    char *name;
} Record;

static struct {
    Record *record;
    size_t count, at;
    uintptr_t stack[DEEP];
    int read[DEEP]; /* the last read of a clock in each */
    int depth;
    struct {
        uintptr_t function;
        uint16_t number;
        const char *name;
    } table[TABLE];
    struct {
        uintptr_t place;
        int number;
    } site[SITES];
    uint16_t *call; /* the calls of DOS */
    size_t calls, called;
    bool ignored[NUMBER + 1];
    uint32_t seed;
    struct {
        uint32_t *place;
        const char *name;
    } watched[WATCHED];
    int watches;
    bool on, busy;
    uintptr_t code; /* where the port is: a number for this event */
    bool counting;  /* in count(): what comes now came before the call */
    unsigned waited, idle, refused, alone;
    unsigned exact, near, late, lost, other, unlike, clock;

    /* The choice of a place. */
    uintptr_t seen[TRIES + BLOCKS + 2]; /* for the next interrupt */
    int seen_count;
    uintptr_t turn[TURNS]; /* the calls of the machine since the interrupt */
    int turns;
    bool skips, open; /* only the remembered place counts; no longer */
    bool strict, loose; /* only a place after the same read; no longer */
    bool soft, hard; /* the later turns of a loop are passed over; tried */
    bool hinted, suits, above; /* set by stands */
    int ending; /* the sample ends when the function of that depth returns */
    uintptr_t chosen[BACK];
    struct {
        pid_t pid;
        size_t at;
        bool more;
    } parent[BACK];
    int parents;

    /* The way of the run before. */
    unsigned looks;  /* since the last counted call or interrupt */
    size_t search;   /* up to this record it is not followed */
    size_t next;     /* the record with the next fork of its own */
    size_t samples;  /* how many ends of a sample there was a choice for */

    const char *out, *drawn; /* the last picture */
    FILE *trace;
    size_t shown;
    int front; /* the file with the memory in front of the map, or -1 */
} pin;

/* The same for all processes. */
static struct {
    bool done;
    int retries, most;
    unsigned long forks;
    size_t oldest;   /* the parents of earlier records are ended */
    size_t last;     /* the record that a parent has gone on with */
    size_t furthest; /* where it went wrong, 0: nowhere */
    unsigned long followed; /* interrupts at their known place */
    struct {
        uint32_t place;
        uintptr_t code;
    } known[PLACES];
    struct {
        unsigned char tries, blocks, turns;
    } of[];
} *shared;

/* The way, one for the run before and one for this: for each record the looks
 * before its interrupt and how it came. A process that goes back writes over
 * what the one that failed wrote. */
enum { UNKNOWN, EXACT, NEAR, CALL }; /* CALL: with the next counted call */
typedef struct {
    size_t count, calls; /* of the recording */
    uint8_t ends[SAMPLES]; /* 1 + the choice in count() */
    struct {
        uint32_t looks;
        uint32_t how;
    } of[];
} Way;
static Way *known_way, *new_way;

/* What happens in the port. A function is entered twice: ENTER in the caller
 * and INSIDE. BLOCK is a branch, SERVICE a call of the machine. */
enum { ENTER, INSIDE, EXIT, BLOCK, SERVICE };

/*--------------------------------------------------------------------------
 * The port and the record. */

/* The functions of the record are looked for on the stack, from the outside
 * in; callers that the record lacks (functions without a frame) are passed
 * over. True when the port stands in the very function in which DOS was. When
 * that one is not known (the mouse driver was at work, or the BIOS), only its
 * caller is; and when the overlay manager has replaced return addresses,
 * still less.
 *
 * pin.above: the port is in one of the callers. DOS was in a function that
 * the port does not call or that is not the same there. */
QUIET static bool stands(const Record *r)
{
    int i = r->count - 1, last = 0;

    pin.hinted = pin.above = false;
    pin.suits = true;

    for (int k = 0; k < pin.depth && i >= 0; k++) {
        while (i >= 0 && !r->chain[i]) i--;
        if (i >= 0 && pin.stack[k] == r->chain[i]) {
            if (r->reads[i] >= 0) {
                /* The innermost that reads a clock counts. */
                pin.hinted = true;
                pin.suits = r->reads[i] == pin.read[k];
            }
            i--, last = k + 1;
        }
    }
    while (i >= 0 && !r->chain[i]) i--;
    if (i >= 0) {
        pin.above = last == pin.depth && last > 0;
        return false;
    }
    return last == pin.depth || (!r->chain[0] && (last + 1 == pin.depth || !r->chain[1]));
}

/* The name of what is not as it was in DOS: the generators or a variable.
 * srand is not counted, so before it nothing can be said of rand; nor of a
 * generator when the interrupt came while a new state was being stored (1
 * and 1000000h). */
QUIET static const char *unlike(const Record *r)
{
    static char text[120];
    const Record *before = r, *after = r;

    while (before > pin.record && (--before)->what == 'P') continue;
    while (after < pin.record + pin.count - 1 && (++after)->what == 'P') continue;

    if (dos_rand_state() != r->rand && r->rand != 1 && !pin.seed) return "rand";
    if (((uint32_t)random_generator_state & 0xffffff) != r->next && r->next < 0x1000000)
        return "random_next";
    /* A movement does nothing while the game holds the pointer. A tick can
     * come while the handler of the mouse is at work, before the movement. */
    if ((mouse_x != r->x || mouse_y != r->y) &&
        !(before != r && before->what == 'M' && before->calls == r->calls && before->x == r->x && before->y == r->y &&
          mouse_x == before->value[0] && mouse_y == before->value[1]))
        return "pointer";
    for (int i = 0; i < pin.watches; i++)
        /* DOS stores the upper half of a long first and may have been
         * interrupted before the lower. */
        if ((uint16_t)*pin.watched[i].place != (uint16_t)r->values[i]) {
            /* Or it had read the clock and not stored the sum. The port has
             * no place between the two. */
            if (before->count && after->count && before != r && *pin.watched[i].place == after->values[i] &&
                pin.suits && (pin.hinted || r->values[i] == before->values[i]))
                continue;
            snprintf(text, sizeof text, "%s=%u/%u", pin.watched[i].name, *pin.watched[i].place,
                     r->values[i]);
            return text;
        }
    return NULL;
}

/*--------------------------------------------------------------------------
 * The other ways. */

/* What is remembered of an instruction of DOS. */
QUIET static uintptr_t *place(uint32_t number)
{
    unsigned i = number * 2654435761u >> 16;

    while (shared->known[i].place && shared->known[i].place != number) i = (i + 1) % PLACES;
    shared->known[i].place = number;
    return &shared->known[i].code;
}

/* The port does something else than DOS. Go back to a place where there is
 * still a choice; return when there is none. */
QUIET static void differs(const char *why)
{
    for (int i = 0; i < pin.parents; i++)
        if (pin.parent[i].at >= shared->oldest && pin.parent[i].more) {
            if (pin.trace) {
                fprintf(pin.trace, "%zu - back from call %zu, DOS calls %u before %s; at %#lx in", pin.at, pin.called,
                        pin.called < pin.calls ? pin.call[pin.called] & NUMBER : 0, why, (unsigned long)pin.code / 8);
                for (int k = pin.depth; k-- > 0 && k > pin.depth - 5;)
                    fprintf(pin.trace, " %#lx", (unsigned long)pin.stack[k]);
                fprintf(pin.trace, "\n");
                fflush(pin.trace);
            }
            if (shared->furthest < pin.at) shared->furthest = pin.at;
            _Exit(RETRY);
        }
    for (int i = 0; i < pin.parents; i++)
        if (pin.parent[i].at >= shared->oldest) kill(pin.parent[i].pid, SIGKILL);
    pin.parents = 0;
    shared->oldest = pin.at;
    shared->furthest = 0;
}

/* Two ways to go on. True in the child, which tries the first; false in the
 * parent when the child has come back. */
QUIET static bool split(bool more)
{
    off_t offset[FILES];
    pid_t child, self = getpid();
    int status;

    fflush(NULL);
    for (int i = 0; i < FILES; i++) offset[i] = lseek(i, 0, SEEK_CUR);
    shared->forks++;
    child = fork();
    if (child < 0) abort();
    if (!child) {
        if (pin.parents == BACK) {
            if (pin.parent[0].at >= shared->oldest) {
                kill(pin.parent[0].pid, SIGKILL);
                shared->oldest = pin.parent[0].at + 1;
            }
            memmove(pin.parent, pin.parent + 1, (BACK - 1) * sizeof pin.parent[0]);
            pin.parents--;
        }
        pin.parent[pin.parents].pid = self;
        pin.parent[pin.parents].at = pin.at;
        pin.parent[pin.parents++].more = more;
        return true;
    }
    if (waitpid(child, &status, 0) != child) abort();
    if (!WIFEXITED(status) || WEXITSTATUS(status) != RETRY)
        _Exit(WIFEXITED(status) ? WEXITSTATUS(status) : 3);
    /* The place in a file is the same for both. */
    for (int i = 0; i < FILES; i++)
        if (offset[i] >= 0) lseek(i, offset[i], SEEK_SET);
    shared->retries++;
    shared->last = pin.at;
    return false;
}

/* An interrupt in the middle of a wait: DOS made no call since the one before
 * nor until the one after. Each place in the loop is as good as another. */
QUIET static bool between(void)
{
    const Record *r = &pin.record[pin.at], *before = r, *after = r;

    /* Not the records of a picture. */
    while (before > pin.record && (--before)->what == 'P') continue;
    while (after < pin.record + pin.count - 1 && (++after)->what == 'P') continue;
    return r->what == 'T' && before != r && before->what == 'T' && before->calls == r->calls && after->what == 'T' &&
           after->calls == r->calls;
}

/* Shall the next interrupt come here? */
QUIET static bool here(const Record *r, int what)
{
    uintptr_t known = *place(r->place);
    bool more = shared->of[pin.at].tries < shared->most;
    int times = 0;

    if (between()) {
        /* At the second turn of the loop, so that the program has seen the
         * clock since the interrupt before. */
        if (what == EXIT) return true; /* a wait without one */
        if (what != SERVICE) return false;
        for (int i = 0; i < pin.turns; i++)
            if (pin.turn[i] == pin.code) return true;
        if (pin.turns < TURNS) pin.turn[pin.turns++] = pin.code;
        return false;
    }
    if (pin.hinted && !pin.suits && !pin.strict && !pin.loose) {
        if (more && split(true)) {
            pin.strict = true;
            return false;
        }
        pin.loose = true;
    }
    if (pin.strict && !pin.suits) return false;
    if (known && pin.code != known && !pin.skips && !pin.open) {
        if (more && split(true)) {
            pin.skips = true;
            return false;
        }
        pin.open = true;
    }
    if (pin.skips && pin.code != known) return false;
    for (int i = 0; i < pin.seen_count; i++) times += pin.seen[i] == pin.code;
    if (!pin.hard && (times >= TWICE || (what == BLOCK && shared->of[pin.at].blocks >= BLOCKS))) {
        /* A loop: nearly always the place is none of its later turns. When
         * all else fails, each of them is tried. */
        if (!pin.soft) {
            if (shared->of[pin.at].turns < TURNED && split(true))
                pin.soft = true;
            else
                pin.hard = shared->of[pin.at].turns < TURNED;
        }
        if (!pin.hard) {
            if (++pin.refused >= REFUSED) pin.idle = IDLE;
            return false;
        }
    }
    if (pin.hard) {
        if (shared->of[pin.at].turns >= TURNED) {
            if (++pin.refused >= REFUSED) pin.idle = IDLE;
            return false;
        }
        shared->of[pin.at].turns++;
        return split(true);
    }
    if (shared->of[pin.at].tries >= shared->most) return true;
    if (pin.seen_count < TRIES + BLOCKS) pin.seen[pin.seen_count++] = pin.code;
    if (what == BLOCK)
        shared->of[pin.at].blocks++;
    else
        shared->of[pin.at].tries++;
    return split(shared->of[pin.at].tries < shared->most);
}

/* Is the place of the next interrupt known, and to be used? */
QUIET static int way(void)
{
    if (!known_way || pin.at < pin.search || pin.at >= pin.count) return UNKNOWN;
    return (int)known_way->of[pin.at].how;
}

/* On the known way: a place to come back to. */
QUIET static void keep(void)
{
    if (pin.at < pin.next) return;
    pin.next = pin.at + KEEP;
    if (!split(true)) {
        pin.search = (shared->furthest > pin.at ? shared->furthest : pin.at) + AFTER;
        pin.next = pin.search; /* where the way goes on it may fail again at once */
    }
}

/*--------------------------------------------------------------------------
 * What the recording has. */

QUIET static void report(const char *name)
{
    fprintf(stderr,
            "pin %s record %zu tick %u calls %zu exact %u near %u late %u lost %u other %u unlike %u clock %u\n",
            name, pin.at, clock_ticks, pin.called, pin.exact, pin.near, pin.late, pin.lost, pin.other, pin.unlike,
            pin.clock);
}

QUIET static void picture(const char *name)
{
    static MachineFrame frame;
    char path[1000];

    snprintf(path, sizeof path, "%s/%s.ppm", pin.out, name);
    machine_frame(&frame);
    machine_write_ppm(&frame, path);
}

/* The program shows the pointer again: the first time that it was hidden after
 * a picture there is one more, NAMEh, without the pointer. */
QUIET static void hidden(void)
{
    char name[100];

    if (!pin.drawn || !mouse_hide_depth) return;
    snprintf(name, sizeof name, "%sh", pin.drawn);
    picture(name);
    pin.drawn = NULL;
}

/* What DOS had in front of the map at this moment: spice_edge, map_fog_edge
 * and the search for spice read tiles there, and find a building or spice in
 * whatever it is. The port has zeros. The tile at -1
 * is the same in both and stays. */
QUIET static void front(int number)
{
    if (number < 0 || pin.front < 0 || !map_records) return;
    if (pread(pin.front, (uint8_t *)map_records - FRONT, FRONT - 4, (off_t)number * FRONT) != FRONT - 4) abort();
}

/* Pictures and the end need no place. */
QUIET static void others(void)
{

    while (pin.at < pin.count) {
        Record *r = &pin.record[pin.at];

        if (r->what == 'P') {
            picture(r->name);
            pin.drawn = r->name;
            report(r->name);
            front(r->value[0]);
        } else if (r->what == 'E') {
            report("end");
            fflush(NULL);
            shared->done = true;
            _Exit(0);
        } else
            return;
        pin.at++;
    }
}

/* A tick, with the clocks as they were in DOS. */
QUIET static void tick(const Record *r)
{
    const Record *after = r;
    int32_t countdown;

    if (clock_ticks != (uint32_t)r->value[0] || clock_ui_ticks != (uint32_t)r->value[1] ||
        clock_game_ticks != (uint32_t)r->value[2]) {
        pin.clock++;
        if (pin.trace)
            fprintf(pin.trace, "%zu - clocks %u %u %u, in DOS %d %d %d\n", pin.at - 1, clock_ticks,
                    clock_ui_ticks, clock_game_ticks, r->value[0], r->value[1], r->value[2]);
        clock_ticks = (uint32_t)r->value[0];
        clock_ui_ticks = (uint32_t)r->value[1];
        clock_game_ticks = (uint32_t)r->value[2];
    }
    /* Not every interrupt makes a tick: the next record tells. The music
     * goes on with each of them. */
    while (after < pin.record + pin.count - 1 && (++after)->what != 'T') continue;
    countdown = clock_countdown;
    machine_irq_now();
    if (after->what != 'T' || after == r) return;
    if (after->value[0] == r->value[0]) {
        clock_ticks = (uint32_t)r->value[0];
        clock_ui_ticks = (uint32_t)r->value[1];
        clock_game_ticks = (uint32_t)r->value[2];
        clock_countdown = countdown;
    } else if (clock_ticks == (uint32_t)r->value[0])
        dos_timer_tick();
}

/* A movement of the mouse. DOS drops it when the program holds the pointer,
 * and mouse_in_rect does so for a few instructions, while it reads the place;
 * the port has no moment in there. The next record tells, but for a tick
 * before the next call, which may have come before the movement was done. */
QUIET static void movement(const Record *r)
{
    const Record *after = r;
    bool held;

    while (after < pin.record + pin.count - 1 && ((++after)->what == 'P' || (after->calls == r->calls && after->what == 'T')))
        continue;
    held = after->what != 'E' && after->x == r->x && after->y == r->y &&
           (r->x != r->value[0] || r->y != r->value[1]);
    if (held && pin.trace) fprintf(pin.trace, "%zu - DOS dropped the movement\n", pin.at - 1);
    mouse_lock += held;
    machine_mouse_now(r->value[0], r->value[1], (unsigned)r->value[2]);
    mouse_lock -= held;
}

QUIET static void deliver(const char *how)
{
    const Record *r = &pin.record[pin.at];
    const char *why = unlike(r);

    new_way->of[pin.at].looks = pin.looks;
    new_way->of[pin.at].how = pin.counting ? CALL : *how == 'e' ? EXACT : *how == 'n' ? NEAR : UNKNOWN;
    pin.looks = 0;

    if (why) {
        differs(why);
        pin.unlike++;
        for (int i = 0; i < pin.watches; i++) *pin.watched[i].place = r->values[i];
        mouse_x = r->x;
        mouse_y = r->y;
    }
    pin.chosen[pin.at++ % BACK] = pin.code;
    /* Past the record where it went wrong: the last choice was right. */
    if (shared->furthest && pin.at > shared->furthest + 2) {
        if (shared->last + BACK > pin.at)
            *place(pin.record[shared->last].place) = pin.chosen[shared->last % BACK];
        shared->furthest = 0;
    }
    pin.waited = pin.idle = pin.refused = pin.alone = 0;
    pin.seen_count = pin.turns = 0;
    pin.skips = pin.open = pin.strict = pin.loose = pin.soft = pin.hard = false;
    if (pin.trace) {
        fprintf(pin.trace, "%zu %c %s tick %u calls %u %zu %s", pin.at - 1, r->what, how, clock_ticks, r->calls,
                pin.called, why ? why : "");
        if (strcmp(how, "exact")) {
            fprintf(pin.trace, " wanted");
            for (int i = 0; i < r->count; i++) fprintf(pin.trace, " %#lx", (unsigned long)r->chain[i]);
            fprintf(pin.trace, " stands");
            for (int i = pin.depth; i-- > 0;) fprintf(pin.trace, " %#lx", (unsigned long)pin.stack[i]);
        }
        fprintf(pin.trace, "\n");
    }
    if (r->what == 'T')
        tick(r);
    else if (r->what == 'M')
        movement(r);
    else
        machine_key_now((uint8_t)r->value[0]);
    others();
}

/*--------------------------------------------------------------------------
 * What the port does. */

/* The port calls a function that is counted. */
QUIET static void count(uintptr_t function)
{
    unsigned i = function % TABLE;

    while (pin.table[i].function && pin.table[i].function != function) i = (i + 1) % TABLE;
    if (!pin.table[i].function) return;
    /* What DOS got before this call. */
    pin.counting = true;
    while (pin.at < pin.count && pin.record[pin.at].calls <= pin.called) {
        if (pin.record[pin.at].calls == pin.called) {
            pin.near++;
            deliver("near");
        } else {
            differs("the port is ahead");
            pin.late++;
            deliver("late");
        }
    }
    pin.counting = false;
    pin.waited = pin.idle = pin.looks = 0;
    if (!strncmp(pin.table[i].name, "mouse_show", 10)) hidden();
    if (pin.called >= pin.calls) return;
    if (!(pin.call[pin.called] & PLAYS)) {
        sbdig_end();
        pin.ending = 0;
    }
    if ((pin.call[pin.called] & NUMBER) != pin.table[i].number) differs(pin.table[i].name);
    for (size_t k = pin.called; k < pin.calls && k < pin.called + SEARCH; k++) {
        if ((pin.call[k] & NUMBER) != pin.table[i].number) continue;
        if (k > pin.called) {
            pin.other += (unsigned)(k - pin.called);
            if (pin.trace) {
                fprintf(pin.trace, "%zu - DOS calls", pin.at);
                for (size_t j = pin.called; j < k && j < pin.called + 8; j++)
                    fprintf(pin.trace, " %u", pin.call[j] & NUMBER);
                fprintf(pin.trace, " before %s, %zu calls from %zu\n", pin.table[i].name, k - pin.called,
                        pin.called);
            }
        }
        pin.called = k + 1;
        /* The sample ends before the next call: before this function has
         * asked for it, when it returns, or later? */
        if (pin.called < pin.calls && (pin.call[k] & PLAYS) && !(pin.call[pin.called] & PLAYS) &&
            sbdig_plays()) {
            int choice = known_way && pin.at >= pin.search && pin.samples < SAMPLES
                             ? known_way->ends[pin.samples] : 0;

            if (!choice) choice = split(true) ? 1 : split(true) ? 2 : 3;
            if (choice == 1)
                sbdig_end();
            else if (choice == 2)
                pin.ending = pin.depth + 1;
            if (pin.samples < SAMPLES) new_way->ends[pin.samples++] = (uint8_t)choice;
        }
        return;
    }
    pin.other++;
    if (pin.trace && ++pin.alone < 50)
        fprintf(pin.trace, "%zu - only the port calls %s at %zu\n", pin.at, pin.table[i].name, pin.called);
}

/* DUNE2_PIN_AT=record: what the port looks like at each place there. */
QUIET static void show(int what)
{
    const Record *r = &pin.record[pin.at];
    const char *why;

    if (pin.at >= pin.count || r->calls != pin.called) return;
    why = stands(r) ? unlike(r) : "elsewhere";
    fprintf(pin.trace, "%zu ? %d at %#lx in %#lx read %d%s%s%s%s%s %s\n", pin.at, what, (unsigned long)pin.code / 8,
            pin.depth ? (unsigned long)pin.stack[pin.depth - 1] : 0, pin.depth ? pin.read[pin.depth - 1] : 0,
            pin.hinted ? " hinted" : "", pin.suits ? " suits" : "", pin.above ? " above" : "",
            pin.strict ? " strict" : "", pin.loose ? " loose" : "", why ? why : "");
}

QUIET static void look(int what)
{
    others();
    if (pin.trace && pin.at == pin.shown) show(what);
    pin.idle++;
    if (what == SERVICE) pin.waited++;
    pin.looks++;
    while (pin.at < pin.count) {
        const Record *r = &pin.record[pin.at];
        bool in;
        int how;

        if (r->calls < pin.called) {
            differs("the port is ahead");
            pin.late++;
            deliver("late");
            continue;
        }
        if (pin.waited >= LOST || pin.idle >= IDLE || pin.alone >= ALONE) {
            differs("the port waits");
            pin.lost++;
            deliver("lost");
            return;
        }
        if (r->calls > pin.called) return;
        in = stands(r); /* first: unlike() goes by what it finds */
        if ((how = way()) != UNKNOWN) {
            /* It came with the call: count() sees to it. */
            if (how == CALL || pin.looks < known_way->of[pin.at].looks) return;
            if (pin.looks > known_way->of[pin.at].looks || unlike(r) || (how == EXACT && !in)) {
                differs("the known way ends");
                pin.search = pin.at + AFTER; /* no fork is left: go on from here */
                continue;
            }
            keep();
            if (way() == UNKNOWN) continue; /* it came back */
            shared->followed++;
            if (how == EXACT)
                pin.exact++;
            else
                pin.near++;
            deliver(how == EXACT ? "exact" : "near");
        } else if (in && !unlike(r)) {
            if (!here(r, what)) return;
            pin.exact++;
            deliver("exact");
            if (what == SERVICE) return;
        } else if (pin.waited >= WAITS ||
                   (pin.above && (what == EXIT || (what == SERVICE && pin.hinted && pin.suits)) && !unlike(r))) {
            /* It leaves the caller, or reads the clock once more: what comes
             * behind it is too late. */
            if (!here(r, what)) return;
            pin.near++;
            deliver("near");
            return;
        } else
            return;
    }
}

/* What the handlers of the interrupts call is no moment of its own. */
QUIET static void event(int what, uintptr_t function, void *code)
{
    if (!pin.on || pin.busy) return;
    pin.busy = true;
    pin.code = 8 * (uintptr_t)code + (unsigned)what;
    look(what);
    if (what == ENTER) count(function);
    pin.busy = false;
}

QUIET void pin_service(void *caller)
{
    unsigned i = (uintptr_t)caller % SITES;

    event(SERVICE, 0, caller);
    if (!pin.on || pin.busy || !pin.depth) return;
    while (pin.site[i].place && pin.site[i].place != (uintptr_t)caller) i = (i + 1) % SITES;
    if (pin.site[i].place) pin.read[pin.depth - 1] = pin.site[i].number;
}

/* -fsanitize-coverage=trace-pc: a block of instructions begins. The tick may
 * have come between two looks at the clock without a call between them. */
QUIET void __sanitizer_cov_trace_pc(void)
{
    if (!pin.on || pin.busy || pin.at >= pin.count || pin.record[pin.at].calls != pin.called) return;
    event(BLOCK, 0, __builtin_return_address(0));
}

QUIET void __cyg_profile_func_enter(void *function, void *caller)
{
    event(ENTER, (uintptr_t)function, caller);
    if (pin.busy) return;
    if (pin.depth == DEEP) abort();
    pin.read[pin.depth] = 0;
    pin.stack[pin.depth++] = (uintptr_t)function;
    event(INSIDE, 0, function);
}

QUIET void __cyg_profile_func_exit(void *function, void *caller)
{
    (void)caller;
    if (pin.busy) return;
    event(EXIT, 0, function);
    if (pin.ending && pin.ending == pin.depth) {
        sbdig_end();
        pin.ending = 0;
    }
    if (function == (void *)dos_srand && pin.seed) {
        dos_rand_set(pin.seed);
        pin.seed = 0;
    }
    if (pin.depth) pin.depth--;
}

/* The program has ended before the recording has: in DOS the last interrupts
 * come behind the end. */
__attribute__((destructor)) QUIET static void ended(void)
{
    if (pin.on) report("exit");
}

/*--------------------------------------------------------------------------
 * The start. */

QUIET static uint32_t word(char **at)
{
    return (uint32_t)strtoul(*at, at, 0);
}

/* Memory that all processes have in common. The records and the calls of
 * DOS are tens of megabytes that nothing changes after the start: as private
 * memory every fork had to copy the tables of their pages, and every end of
 * a process to free them, which was most of the time of a session. */
QUIET static void *common(size_t size)
{
    void *room = mmap(NULL, size ? size : 1, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    if (room == MAP_FAILED) abort();
    return room;
}

QUIET static void read_list(FILE *file)
{
    char line[1200], name[80];
    unsigned long address;
    unsigned number;
    size_t room = 0;

    /* No more records than lines. */
    while (fgets(line, sizeof line, file)) room++;
    rewind(file);
    pin.record = common(room * sizeof *pin.record);

    while (fgets(line, sizeof line, file)) {
        Record *r;
        char *at = line + 1;

        line[strcspn(line, "\n")] = 0;
        switch (line[0]) {
        case 'F':
            if (sscanf(line, "F %lx %u %79s", &address, &number, name) != 3) abort();
            for (number |= (unsigned)(address % TABLE) << 16; pin.table[number >> 16].function;)
                number = (((number >> 16) + 1) % TABLE) << 16 | (number & 0xffff);
            pin.table[number >> 16].function = address;
            pin.table[number >> 16].number = (uint16_t)number;
            pin.table[number >> 16].name = strdup(name);
            continue;
        case 'R':
            address = strtoul(at, &at, 0);
            for (number = (unsigned)(address % SITES); pin.site[number].place;) number = (number + 1) % SITES;
            pin.site[number].place = address;
            pin.site[number].number = (int)word(&at);
            continue;
        case 'I': pin.ignored[word(&at) & NUMBER] = true; continue;
        case 'V':
            if (pin.watches == WATCHED || sscanf(line, "V %lx %79s", &address, name) != 2) abort();
            pin.watched[pin.watches].place = (uint32_t *)address;
            pin.watched[pin.watches++].name = strdup(name);
            continue;
        case 'S': pin.seed = word(&at); continue;
        }
        if (pin.count == room) abort();
        r = &pin.record[pin.count++];
        memset(r, 0, sizeof *r);
        r->what = line[0];
        if (r->what == 'P') {
            if (sscanf(line, "P %79s %d", name, &r->value[0]) != 2) r->value[0] = -1;
            r->name = strdup(name);
        }
        if (r->what == 'P' || r->what == 'E') continue;
        r->place = word(&at);
        for (int i = 0; i < pin.watches; i++) r->values[i] = word(&at);
        r->calls = word(&at);
        r->rand = word(&at);
        r->next = word(&at);
        r->x = (int16_t)word(&at);
        r->y = (int16_t)word(&at);
        r->count = (int)word(&at);
        if (r->count > CHAIN) abort();
        for (int i = 0; i < r->count; i++) {
            r->chain[i] = strtoull(at, &at, 0);
            r->reads[i] = *at == ':' ? (at++, (int)word(&at)) : -1;
        }
        for (int i = 0; i < 3; i++) r->value[i] = (int)strtol(at, &at, 0);
    }
}

QUIET static void read_calls(FILE *file)
{
    size_t kept = 0, at = 0;

    fseek(file, 0, SEEK_END);
    pin.calls = (size_t)ftell(file) / 2;
    rewind(file);
    pin.call = common(2 * pin.calls + 2);
    if (fread(pin.call, 2, pin.calls, file) != pin.calls) abort();
    /* Take out the calls that are not to count. */
    for (size_t i = 0; i <= pin.calls; i++) {
        for (; at < pin.count && (!pin.record[at].count || pin.record[at].calls == i); at++)
            pin.record[at].calls = (uint32_t)kept;
        if (i < pin.calls && !pin.ignored[pin.call[i] & NUMBER]) pin.call[kept++] = pin.call[i];
    }
    pin.calls = kept;
}

QUIET static FILE *named(const char *name)
{
    const char *path = getenv(name);
    FILE *file = path ? fopen(path, "rb") : NULL;

    if (!file) {
        fprintf(stderr, "pin: no %s\n", name);
        _Exit(2);
    }
    return file;
}

QUIET static size_t way_size(void)
{
    return sizeof(Way) + pin.count * sizeof known_way->of[0];
}

/* A file of another recording is none. */
QUIET static void read_way(void)
{
    const char *path = getenv("DUNE2_PIN_WAY");
    FILE *file = path ? fopen(path, "rb") : NULL;

    new_way = common(way_size());
    if (!file) return;
    known_way = common(way_size());
    if (fread(known_way, 1, way_size(), file) != way_size() || fgetc(file) != EOF ||
        known_way->count != pin.count || known_way->calls != pin.calls)
        known_way = NULL;
    fclose(file);
}

/* pin_replay.py looks at the result and then keeps it or not. */
QUIET static void write_way(void)
{
    const char *path = getenv("DUNE2_PIN_WAY_OUT");
    FILE *file = path ? fopen(path, "wb") : NULL;

    if (!file) return;
    new_way->count = pin.count;
    new_way->calls = pin.calls;
    if (fwrite(new_way, 1, way_size(), file) != way_size() || fclose(file)) remove(path);
}

__attribute__((constructor)) QUIET static void start(void)
{
    const char *text;
    FILE *file = named("DUNE2_PIN_LOG");
    pid_t child;

    read_list(file);
    fclose(file);
    file = named("DUNE2_PIN_CALLS");
    read_calls(file);
    fclose(file);
    read_way();
    text = getenv("DUNE2_PIN_FRONT");
    pin.front = text ? open(text, O_RDONLY) : -1;
    pin.out = getenv("DUNE2_PIN_OUT");
    if (!pin.out) pin.out = ".";
    text = getenv("DUNE2_PIN_TRACE");
    if (text) pin.trace = fopen(text, "a");
    text = getenv("DUNE2_PIN_AT");
    pin.shown = text ? (size_t)atol(text) : SIZE_MAX;
    shared = mmap(NULL, sizeof *shared + pin.count * sizeof shared->of[0], PROT_READ | PROT_WRITE,
                  MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (shared == MAP_FAILED) abort();
    text = getenv("DUNE2_PIN_TRIES");
    shared->most = text ? atoi(text) : TRIES;
    /* This process waits for all the others. */
    prctl(PR_SET_CHILD_SUBREAPER, 1);
    child = fork();
    if (child < 0) abort();
    if (child) {
        while (wait(NULL) > 0) continue;
        fprintf(stderr, "pin: %d times back, %lu forks, %lu of %zu places known\n", shared->retries, shared->forks,
                shared->followed, pin.count);
        write_way();
        _Exit(shared->done ? 0 : 1);
    }
    pin.on = true;
}
