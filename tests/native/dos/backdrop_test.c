// Drives the battle behind the menu without a window (backdrop_check.py):
//
//   backdrop_checks GAME COMMAND...
//
//   fast            from here on the battle does not wait for the clock
//   start  stop     and each says in what state it left the battle
//   take N          wait for N pictures and write a line of the sum of each
//   save FILE       the last picture as a PPM
//   sleep MS
//   menu S, hidden S   what it costs, asked for pictures and not, for S seconds,
//                      and how late the machine is
//   play ENGINE     with the options that stand behind --, as in dune2
#define _POSIX_C_SOURCE 200809L
#include "app/backdrop.h"
#include "app/blur.h"
#include "app/engines.h"
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern const HostBackdrop classic100_host_backdrop;

_Static_assert(BACKDROP_WIDTH * BACKDROP_HEIGHT * 3 % 8 == 0, "take sums words");
static uint8_t rgb[BACKDROP_WIDTH * BACKDROP_HEIGHT * 3], changed[BACKDROP_BLOCKS];

static void rest(int ms) {
    nanosleep(&(struct timespec){ms / 1000, ms % 1000 * 1000000L}, NULL);
}

// For the next picture. The shortest sleep of Windows is 16 ms, eight pictures.
static void rest_short(void) {
#ifdef _WIN32
    sched_yield();
#else
    nanosleep(&(struct timespec){0, 100000}, NULL);
#endif
}

static double read_clock(clockid_t which) {
    struct timespec t;
    clock_gettime(which, &t);
    return (double)t.tv_sec + t.tv_nsec / 1e9;
}

static double seconds(void) { return read_clock(CLOCK_MONOTONIC); }

static double blur_clock(void) {
#ifdef _WIN32 // the time of a thread goes on in steps of 16 ms there
    return seconds();
#else
    return read_clock(CLOCK_THREAD_CPUTIME_ID);
#endif
}

// The machine itself: a thread that sleeps 5 ms and nothing else. What it
// wakes too late, beyond 25 ms, is time in which the battle got none either.
static struct {
    pthread_mutex_t lock;
    bool stop;
    double late, used;
} watch = {.lock = PTHREAD_MUTEX_INITIALIZER};

static void *watching(void *context) {
    double late = 0, last = seconds();
    bool stop = false;
    (void)context;
    while (!stop) {
        rest(5);
        double time = seconds();
        late += time - last > .025 ? time - last - .005 : 0;
        last = time;
        pthread_mutex_lock(&watch.lock);
        stop = watch.stop;
        pthread_mutex_unlock(&watch.lock);
    }
    watch.late = late;
    watch.used = read_clock(CLOCK_THREAD_CPUTIME_ID);
    return NULL;
}

// What the battle costs beside a menu that asks 60 times a second, or not at
// all when it is hidden.
static void cost(const char *what, int length, bool asking) {
    static uint8_t soft[sizeof rgb];
    int count = 0, blocks = 0;
    pthread_t thread;
    watch.stop = false;
    if (pthread_create(&thread, NULL, watching, NULL))
        return;
    double from = seconds(), used = read_clock(CLOCK_PROCESS_CPUTIME_ID), softened = 0;
    while (seconds() - from < length) {
        if (asking && backdrop_frame(rgb, changed)) {
            double start = blur_clock();
            blur_changed(rgb, soft, BACKDROP_WIDTH, BACKDROP_HEIGHT, BATTLE_SOFT, changed);
            softened += blur_clock() - start;
            count++;
            for (int i = 0; i < BACKDROP_BLOCKS; i++)
                blocks += changed[i];
        }
        rest(asking ? 16 : 500);
    }
    pthread_mutex_lock(&watch.lock);
    watch.stop = true;
    pthread_mutex_unlock(&watch.lock);
    pthread_join(thread, NULL);
    double took = seconds() - from;
    printf("%s: %.1f pictures a second, %.2f of 100 of one processor", what, count / took,
           100 * (read_clock(CLOCK_PROCESS_CPUTIME_ID) - used - watch.used) / took);
    if (count)
        printf(", of it the blur %.2f, %.2f ms and %.1f of 100 blocks a picture", 100 * softened / took,
               1000 * softened / count, 100. * blocks / count / BACKDROP_BLOCKS);
    printf(", the machine late %.1f of 100\n", 100 * watch.late / took);
}

static bool take(int count) {
    double from = seconds();
    for (int i = 0; i < count; i++) {
        double limit = seconds() + 120;
        while (!backdrop_frame(rgb, changed)) {
            if (seconds() > limit) {
                printf("no picture\n");
                return false;
            }
            rest_short();
        }
        // Eight bytes at a time: 2 MB for each of thousands of pictures.
        uint64_t sum = 14695981039346656037u, word;
        for (size_t at = 0; at < sizeof rgb; at += sizeof word) {
            memcpy(&word, rgb + at, sizeof word);
            sum = (sum ^ word) * 0x9e3779b97f4a7c15u;
            sum ^= sum >> 32;
        }
        printf("picture %d battle %d %016llx\n", i, backdrop_battle(), (unsigned long long)sum);
    }
    fprintf(stderr, "%d pictures in %.3f s\n", count, seconds() - from);
    return true;
}

static bool save(const char *path) {
    FILE *file = fopen(path, "wb");
    if (!file)
        return false;
    fprintf(file, "P6\n%d %d\n255\n", BACKDROP_WIDTH, BACKDROP_HEIGHT);
    fwrite(rgb, sizeof rgb, 1, file);
    return !fclose(file);
}

int main(int argc, char **argv) {
    char folder[STORE_PATH], reason[STORE_REASON];
    bool fast = false;
    int options = 2;
    if (argc < 3)
        return 2;
    if (store_link(argv[1], folder, reason) < 0 || !engine_saves(argv[0], "saves")) {
        fprintf(stderr, "%s\n", reason);
        return 2;
    }
    while (options < argc && strcmp(argv[options], "--"))
        options++;
    for (int i = options + 1; i < argc; i++)
        engine_option(argv[i]);
    for (int i = 2; i < options; i++) {
        const char *word = argv[i], *value = i + 1 < options ? argv[i + 1] : "";
        double from = seconds();
        if (!strcmp(word, "fast"))
            fast = true;
        else if (!strcmp(word, "start")) {
            int count;
            const StoreFile *files = store_files(FILES_V100, &count);
            bool good = fast ? classic100_host_backdrop.start(files, count, true) : backdrop_start();
            printf("start %d\n", good);
        } else if (!strcmp(word, "stop")) {
            backdrop_stop();
            fprintf(stderr, "stopped in %.3f s\n", seconds() - from);
            printf("stop\n");
        } else if (!strcmp(word, "take") && ++i) {
            if (!take(atoi(value)))
                return 1;
        } else if (!strcmp(word, "save") && ++i) {
            if (!save(value))
                return 1;
        } else if (!strcmp(word, "sleep") && ++i)
            rest(atoi(value));
        else if (!strcmp(word, "menu") && ++i)
            cost("menu", atoi(value), true);
        else if (!strcmp(word, "hidden") && ++i)
            cost("hidden", atoi(value), false);
        else if (!strcmp(word, "play") && ++i) {
            const Engine *engine = find_engine(value);
            int status = engine ? engine_play(engine, NULL, NULL, true) : 2;
            printf("played %s %d\n", value, status);
            if (status)
                return 1;
        } else {
            fprintf(stderr, "%s?\n", word);
            return 2;
        }
        fflush(stdout);
    }
    backdrop_stop();
    return 0;
}
