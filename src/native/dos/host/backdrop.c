/* The battle behind the menu: the thread and the clock (backdrop.h). As
 * embed.c this file is not between the fences, so that what is here stays
 * when a run is over.
 *
 * WHY A THREAD. The program is made of loops that wait inside themselves. It
 * could only be stepped with a second stack, and that is a thread with less
 * help from the system. It meets the caller in one place, poll(), which the
 * machine calls whenever time goes by: there the picture is made, and there
 * the run ends at once when it is to stop, by the jump of embed.c.
 *
 * TIME. The machine has the real clock, but the clock it is given stands
 * still until the battle is on and has gone on for a few seconds. A machine
 * that is never late and whose sleep does nothing runs as fast as it can.
 *
 * FILES. The scenario and the settings are put before the files of the game,
 * in memory. The folder for writing does not exist, so nothing is written. */
#include "backdrop.h"
#include "backdrop_game.h"
#include "embed.h"
#include "dos_rtl.h"
#include "../cost.h"
#include "../machine/machine.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* The clock of the machine, a second time: its statics lie between the
 * fences, and on Windows one is a handle that would be lost with each run. */
#undef host_clock_now
#undef host_clock_sleep
#define DOS_HOST_CLOCK_H
static uint64_t host_clock_now(void *context);
static void host_clock_sleep(void *context, uint64_t ns);
#include "../machine/host_clock.c"

#define SECOND 1000000000u
#ifndef PICTURES /* a second; backdrop_check.py builds a slow one */
#define PICTURES 20
#endif
#define PICTURE_NS (SECOND / PICTURES)
#define PATIENCE_NS (SECOND / 4) /* no caller for this long: stand still */

_Noreturn void host_exit(int status); /* embed.c */
int host_run(const HostCall *call, int (*program)(int argc, char **argv));
int16_t dune2_main(int16_t argc, char **argv);

/* A set of colours. */
typedef struct {
    uint64_t bits[4];
} Colors;

/* Not with the rest: on Windows their first value is not zero, and all of the
 * pictures would lie in the file of the program. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t change = PTHREAD_COND_INITIALIZER; /* stop, or a call of frame */

static struct {
    pthread_t thread;
    bool started;
    HostCall call;
    struct dos_data_file *files;
    bool fast;

    /* Shared with the caller, by the lock. */
    atomic_bool stop;      /* read each time that time goes by, so without the lock */
    bool ready;            /* the picture has not been taken */
    int battle, taken;     /* of the picture; of the one taken last */
    uint64_t asked;        /* when frame was called last */
    uint8_t picture[BACKDROP_WIDTH * BACKDROP_HEIGHT * 3];
    uint8_t changed[BACKDROP_BLOCKS]; /* since the picture before */

    /* The thread's own. */
    int scenario;
    BackdropPlace place;
    char text[8000];
    bool live;       /* it has the real clock */
    uint64_t origin; /* host time at machine time 0, when live */
    uint64_t begun, drawn;
    uint32_t passes;
    int field;       /* which of the two is the new one */
    uint8_t fields[2][BACKDROP_WIDTH * BACKDROP_HEIGHT], colors[768], rgb[768];
    Colors has[BACKDROP_BLOCKS]; /* of each block of the last field */
    bool whole;      /* nothing has been drawn since start */
} b;

static bool stopping(void)
{
#ifdef BACKDROP_RACE /* for backdrop_sanitized_check.py: a plain read of what stop() writes. It waits
 * for that write, so nothing lies between the two that would put them in an order. */
    for (;;) {
        if (*(const volatile bool *)&b.stop) return true;
        host_clock_sleep(NULL, SECOND / 1000);
    }
#endif
    return atomic_load_explicit(&b.stop, memory_order_acquire);
}

static uint64_t now(void *context)
{
    return b.live && !b.fast ? host_clock_now(context) - b.origin : 0;
}

static void rest(void *context, uint64_t ns)
{
    if (b.live && !b.fast) host_clock_sleep(context, ns);
}

/* The present of the machine is the present of the host. */
static void go_live(void)
{
    b.live = true;
    b.origin = host_clock_now(NULL) - machine_time();
}

enum { BLOCK = BACKDROP_BLOCK, ROW = BACKDROP_WIDTH / BLOCK };

/* Whether a block of the new field has other pixels, or is to be taken anyhow;
 * then what colours it has. */
static bool differs(const uint8_t *new, const uint8_t *old, bool whole, Colors *colors)
{
    uint64_t row[BLOCK], before, other = 0;

    _Static_assert(BLOCK == sizeof *row, "a row of a block is a word");
    for (int y = 0; y < BLOCK; y++, new += BACKDROP_WIDTH, old += BACKDROP_WIDTH) {
        memcpy(&row[y], new, BLOCK);
        memcpy(&before, old, BLOCK);
        other |= row[y] ^ before;
    }
    if (!other && !whole) return false;
    *colors = (Colors){{0}};
    for (int y = 0; y < BLOCK; y++)
        for (int x = 0; x < BLOCK; x++, row[y] >>= 8)
            colors->bits[(uint8_t)row[y] >> 6] |= (uint64_t)1 << (row[y] & 63);
    return true;
}

static void draw(void)
{
    uint8_t *field = b.fields[b.field ^= 1], *before = b.fields[!b.field];
    Colors other = {{0}}; /* those that are others now */

    backdrop_game_draw(b.place.top, field, b.colors);
    for (int i = 0; i < 256; i++) {
        uint8_t rgb[3];

        for (int k = 0; k < 3; k++) rgb[k] = (uint8_t)(b.colors[3 * i + k] << 2 | b.colors[3 * i + k] >> 4);
        if (b.whole || memcmp(rgb, b.rgb + 3 * i, 3)) other.bits[i >> 6] |= (uint64_t)1 << (i & 63);
        memcpy(b.rgb + 3 * i, rgb, 3);
    }
    pthread_mutex_lock(&lock);
    for (int i = 0; i < BACKDROP_BLOCKS; i++) {
        int at = i / ROW * BLOCK * BACKDROP_WIDTH + i % ROW * BLOCK;
        Colors *has = &b.has[i];

        b.changed[i] = differs(field + at, before + at, b.whole, has);
        for (int k = 0; k < 4; k++) b.changed[i] |= (has->bits[k] & other.bits[k]) != 0;
        for (int y = 0; b.changed[i] && y < BLOCK; y++, at += BACKDROP_WIDTH)
            for (int x = 0; x < BLOCK; x++) memcpy(b.picture + 3 * (at + x), b.rgb + 3 * field[at + x], 3);
    }
    b.whole = false;
    b.ready = true;
    pthread_mutex_unlock(&lock);
}

/* At the end of a pass of the main loop, with the battle on. */
static void pass(void)
{
    uint64_t age, time = machine_time();
    bool wanted, again = false;

    if (!b.begun) {
        backdrop_game_uncover();
        b.begun = time;
    }
    age = time - b.begun;
    if (age < (uint64_t)b.place.skip * SECOND) return;
    if (!b.live) {
        go_live();
        b.drawn = 0;
        pthread_mutex_lock(&lock);
        b.battle++;
        pthread_mutex_unlock(&lock);
    }
    if (time - b.drawn < PICTURE_NS) return;
    if (age > (uint64_t)b.place.limit * SECOND || backdrop_game_over()) host_exit(0);

    pthread_mutex_lock(&lock);
    while (!b.stop && (b.fast ? b.ready : b.ready && host_clock_now(NULL) - b.asked > PATIENCE_NS)) {
        pthread_cond_wait(&change, &lock);
        again = true;
    }
    wanted = !b.ready && !b.stop;
    pthread_mutex_unlock(&lock);
    if (again) go_live();
    if (wanted) {
        draw();
        b.drawn = time;
    }
}

static void poll(void *context)
{
    (void)context;
    if (stopping()) host_exit(0);
    /* The first call after a pass comes from dos_pass_time itself, the last
     * thing in the loop: the game is between two steps there. */
    if (backdrop_game_playing() && dos_passes != b.passes) {
        b.passes = dos_passes;
        pass();
    }
}

static void video_mode(uint8_t mode)
{
    dos_bios_video(mode);
}

static void silent(const char *text, uint32_t count)
{
    (void)text;
    (void)count;
}

/* The seed of the random numbers for tests; else each battle is another. */
static int32_t same_time(void)
{
    return 723211200;
}

/* In place of host_main: what main.c does for a run without a window. */
static int play(int argc, char **argv)
{
    static char name[] = "C:\\DUNE2.EXE";
    static char *arguments[] = {name, NULL};
    MachineConfig config = machine_defaults();

    (void)argc;
    (void)argv;
    b.files[0].size = (uint32_t)backdrop_scenario(b.scenario, b.text, sizeof b.text, &b.place);
    config.now = now;
    config.sleep = rest;
    config.poll = poll;
    config.poll_ns = 1; /* whenever time goes by */
    machine_init(&config);
    dos_library_initialize();
    dos_rtl_set_files(b.call.files, b.call.file_count);
    dos_rtl_set_directories(".", "/dev/null/none");
    dos_rtl_exit_hook = host_exit;
    dos_rtl_video_mode_hook = video_mode;
    dos_rtl_stdout = silent;
    if (b.fast) dos_rtl_time_hook = same_time;
    backdrop_game_prepare();
    dune2_main(1, arguments);
    return 0;
}

static void *thread(void *context)
{
    int before;

    (void)context;
    do {
        before = b.battle;
        b.live = false;
        b.begun = b.drawn = b.passes = 0;
        host_run(&b.call, play);
        b.scenario = (b.scenario + 1) % backdrop_scenarios;
        /* One that did not come to its battle would not the next time. */
    } while (!stopping() && b.battle != before);
    return NULL;
}

static void stop(void)
{
    if (!b.started) return;
    pthread_mutex_lock(&lock);
    b.stop = true;
    pthread_cond_signal(&change);
    pthread_mutex_unlock(&lock);
    pthread_join(b.thread, NULL);
    b.started = false;
    free(b.files);
    b.files = NULL;
}

/* DUNE.CFG as add_machine of app/store.c has it, but without a sound card. */
static void configure(uint8_t config[10])
{
    static const uint8_t plain[8] = {12, 0, 0, 0, 1, 1, 0, 0};
    uint8_t sum = 0;

    for (int i = 0; i < 8; i++) {
        sum += plain[i];
        config[i] = (uint8_t)(plain[i] + 7 - i) ^ 0xa5;
    }
    config[9] = sum ^ 0xa5;
}

static bool start(const struct dos_data_file *files, int file_count, bool fast)
{
    static uint8_t config[10];
    /* no music, no sound, the middle speed, no hints */
    static const uint8_t options[10] = {0, 0, 0, 0, 2};
    enum { OURS = 3 };

    if (b.started || !files) return false;
    b.files = malloc((size_t)(file_count + OURS) * sizeof *b.files);
    if (!b.files) return false;
    configure(config);
    b.files[0] = (struct dos_data_file){"SCENH001.INI", (const uint8_t *)b.text, 0};
    b.files[1] = (struct dos_data_file){"DUNE.CFG", config, sizeof config};
    b.files[2] = (struct dos_data_file){"OPTIONS.CFG", options, sizeof options};
    memcpy(b.files + OURS, files, (size_t)file_count * sizeof *files);
    b.call = (HostCall){.files = b.files, .file_count = file_count + OURS};
    b.fast = fast;
    b.stop = b.ready = false;
    b.whole = true;
    b.battle = b.taken = b.scenario = 0;
    b.asked = host_clock_now(NULL);
    b.started = !pthread_create(&b.thread, NULL, thread, NULL);
    if (!b.started) free(b.files);
    return b.started;
}

static bool frame(uint8_t *rgb, uint8_t *changed)
{
    bool ready;

    if (!b.started) return false;
    pthread_mutex_lock(&lock);
    ready = b.ready;
    if (ready) {
        memcpy(changed, b.changed, sizeof b.changed);
        for (int i = 0; i < BACKDROP_BLOCKS; i++) {
            int at = 3 * (i / ROW * BLOCK * BACKDROP_WIDTH + i % ROW * BLOCK);

            for (int y = 0; changed[i] && y < BLOCK; y++, at += 3 * BACKDROP_WIDTH)
                memcpy(rgb + at, b.picture + at, 3 * BLOCK);
        }
        b.taken = b.battle;
        b.ready = false;
    }
    b.asked = host_clock_now(NULL);
    pthread_cond_signal(&change);
    pthread_mutex_unlock(&lock);
    return ready;
}

static int battle(void)
{
    return b.taken;
}

const HostBackdrop host_backdrop = {start, frame, battle, stop};
