/* A battle for the background of the launcher's menu: an engine plays one of
 * the scenarios of backdrop_game.c without a window or sound, in a thread of
 * its own, and hands out pictures of the battlefield alone.
 *
 * The engine is the one of the launcher, not a copy. Between start and stop
 * it may not be played, and stop has to come before. The next run of
 * host_play then finds it as it was linked, as after any other run. */
#ifndef DOS_HOST_BACKDROP_H
#define DOS_HOST_BACKDROP_H

#include <stdbool.h>
#include <stdint.h>

/* The size of the pictures: 64 by 40 tiles, all of the map from side to side.
 * A battle has one place; it is for the caller to move over the picture. They
 * are compared in blocks. */
enum {
    BACKDROP_WIDTH = 1024,
    BACKDROP_HEIGHT = 640,
    BACKDROP_BLOCK = 8,
    BACKDROP_BLOCKS = BACKDROP_WIDTH / BACKDROP_BLOCK * (BACKDROP_HEIGHT / BACKDROP_BLOCK)
};

struct dos_data_file; /* ../rtl/dos_rtl.h */

typedef struct {
    /* Starts the thread. The files are those of HostCall and have to stay
     * until stop. fast is for tests: no clock is waited for, every
     * picture is made when the one before has been taken, and the random
     * numbers are the same each time. False when it runs
     * already or there is no thread to be had. */
    bool (*start)(const struct dos_data_file *files, int file_count, bool fast);
    /* The newest picture, BACKDROP_WIDTH * BACKDROP_HEIGHT * 3 bytes, red,
     * green and blue. Only the blocks are written that differ from the
     * picture before, so give the same buffer each time; changed gets a 1 for
     * each of these and a 0 for the others, line by line. The first picture
     * after start is written whole. False, and nothing written, when it is the
     * one given before or there is none. It never waits for the battle. A quarter of a
     * second without a call and the battle stands still, at no cost, until
     * the next one. */
    bool (*frame)(uint8_t *rgb, uint8_t *changed);
    /* The number of the battle that the picture taken last is of, from 1;
     * 0 before the first. Between two battles no picture comes for a
     * moment. */
    int (*battle)(void);
    /* From any state, also when it was not started. It returns when the
     * thread is gone. */
    void (*stop)(void);
} HostBackdrop;

#endif
