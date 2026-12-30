/* Checks of output.c and device.c, without the drivers: random events are
 * rendered by output_render in pieces of random size, and by a renderer
 * that is written down here frame by frame. The mode is the argument:
 *   render   marks far ahead: every frame equal to the reference
 *   starve   the game stops in between: equal but for the held frames
 *   skip     the game runs ahead of the renderer: the counts, and the end
 *   full     more events than the queue holds: counted, no harm
 *   device   both threads in real time with the OpenAL device */
#include "opl3.h"
#include "sound/audiodrv.h"
#include "sound/output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

uint64_t timer_clock; /* of audiodrv.c, which is not linked here */
uint64_t timer_now(void) { return timer_clock; }

#define REQUIRE(c)                                                            \
    do {                                                                      \
        if (!(c)) {                                                           \
            printf("line %d: %s\n", __LINE__, #c);                            \
            exit(1);                                                          \
        }                                                                     \
    } while (0)

enum { FRAMES = 48000 * 6, EVENTS = 40000 };
struct event { uint64_t when; int kind, a, b; const uint8_t *pcm; };
static struct event list[EVENTS];
static int listed;
static uint8_t noise[30000];
static int16_t got[2 * FRAMES], want[2 * FRAMES];

static uint8_t shadow[256]; /* output_open begins with the last registers */

static uint32_t seed = 1;
static uint32_t dice(uint32_t n)
{
    seed = seed * 1103515245u + 12345u;
    return (seed >> 8) % n;
}

/* The reference: one frame at a time, each event before the frame that its
 * time falls in, the byte of the sample from the time since its start. */
static opl3_chip chip;
static int next_event;
static const struct event *playing;
static int64_t played;
static int64_t frame_of(uint64_t when) { return (int64_t)(when * 48000 / 1193182); }
static void reference(int64_t frame, int16_t *out)
{
    for (; next_event < listed && frame_of(list[next_event].when) <= frame; next_event++) {
        const struct event *e = &list[next_event];
        if (e->kind == 0) OPL3_WriteRegBuffered(&chip, (uint16_t)e->a, (uint8_t)e->b);
        else {
            playing = e->kind == 1 ? e : 0;
            played = 0;
        }
    }
    OPL3_GenerateStream(&chip, out, 1);
    if (playing) {
        int64_t at = played++ * 1000000 / ((int64_t)playing->b * 48000);
        if (at >= playing->a) playing = 0;
        else
            for (int side = 0; side < 2; side++) {
                int sum = out[side] + (playing->pcm[at] - 128) * 256;
                out[side] = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
            }
    }
}

/* One period of the timer in the game: a few events and the mark. */
static void game(void)
{
    struct event e = {.when = timer_clock += 16572};
    int n = dice(3) ? 0 : (int)dice(12);

    while (n--) {
        /* Any register but the test register, mostly the notes. */
        e.kind = 0;
        e.a = dice(2) ? 0xa0 + (int)dice(2) * 16 + (int)dice(9) : 0x20 + (int)dice(0xd6);
        e.b = (int)dice(256);
        output_opl((uint8_t)e.a, (uint8_t)e.b);
        shadow[e.a] = (uint8_t)e.b;
        list[listed++] = e;
    }
    if (!dice(40)) {
        e.kind = 1;
        e.a = 1 + (int)dice(dice(4) ? 9000 : 28000);
        e.b = (int[]){90, 91, 125, 256 - 131, 45, 20}[dice(6)];
        e.pcm = noise + dice(2000);
        output_sample(e.when, e.pcm, (uint32_t)e.a, (unsigned)e.b);
        list[listed++] = e;
    } else if (!dice(90)) {
        e.kind = 2;
        output_sample_stop();
        list[listed++] = e;
    }
    output_mark();
}

static void start(uint32_t with)
{
    seed = with;
    for (size_t i = 0; i < sizeof noise; i++) noise[i] = (uint8_t)dice(256);
    timer_clock = 5000000000u; /* over 32 bits, as after an hour */
    listed = next_event = 0;
    playing = 0;
    OPL3_Reset(&chip, 48000);
    for (int i = 0; i < 256; i++)
        if (shadow[i]) OPL3_WriteReg(&chip, (uint16_t)i, shadow[i]);
    REQUIRE(output_open());
    REQUIRE(!output_open());
}

/* starve: the game stands still for held frames at one mark. */
static void render(uint32_t with, int starve)
{
    int64_t base, frame = 0, ahead;
    int at = 0, loud = 0, samples = 0;
    unsigned held = 0;

    start(with);
    base = frame_of(timer_clock);
    while (at < FRAMES) {
        int n = 1 + (int)dice(dice(2) ? 1500 : 50);
        if (n > FRAMES - at) n = FRAMES - at;
        /* Stay below LAG_MAX, or the renderer skips. */
        while (frame_of(timer_clock) - base < frame + n) game();
        if (starve && !dice(10)) n = (int)dice(4000) < FRAMES - at ? n + (int)dice(2000) : n;
        if (n > FRAMES - at) n = FRAMES - at;
        output_render(got + 2 * at, n);
        ahead = frame_of(timer_clock) - base - frame;
        for (int i = 0; i < n; i++) {
            /* Held: the time stands at the mark, the chip goes on. */
            reference(base + (i < ahead ? frame + i : frame + ahead), want + 2 * (at + i));
            if (i >= ahead) held++;
        }
        frame += n < ahead ? n : ahead;
        at += n;
    }
    for (int i = 0; i < 2 * FRAMES; i++) {
        if (got[i] != want[i]) printf("frame %d: %d, reference %d\n", i / 2, got[i], want[i]);
        REQUIRE(got[i] == want[i]);
        loud += got[i] != 0;
    }
    for (int i = 0; i < listed; i++) samples += list[i].kind == 1;
    REQUIRE(loud > FRAMES && samples > 5);
    REQUIRE(output_stats().starved == held && (held > 0) == starve);
    REQUIRE(!output_stats().dropped && !output_stats().skipped);
    output_close();
    printf("  %s %u: %d frames equal, %d events, %d samples, %u held\n",
           starve ? "starve" : "render", with, FRAMES, listed, samples, held);
}

/* Ten seconds of the game at once, then the renderer: it leaves out all
 * but LAG_KEPT, and then plays what the last events of the ten seconds
 * set. With a silent chip and a long sample the place is exact. */
static void skip(void)
{
    static uint8_t ramp[28000];
    int16_t out[2 * 480];
    int64_t base, last = 0, index;

    start(9);
    base = frame_of(timer_clock);
    for (size_t i = 0; i < sizeof ramp; i++) ramp[i] = (uint8_t)(i / 110);
    for (int i = 0; i < 720; i++) {
        timer_clock += 16572;
        if (i == 650) output_sample(timer_clock, ramp, sizeof ramp, 91);
        if (i == 650) last = frame_of(timer_clock);
        output_mark();
    }
    output_render(out, 480);
    index = frame_of(timer_clock) - 48000 / 20;
    REQUIRE(output_stats().skipped == index - base);
    for (int i = 0; i < 480; i++)
        REQUIRE(out[2 * i] == (ramp[(index + i - last) * 1000000 / (91 * 48000)] - 128) * 256);
    REQUIRE(!output_stats().starved && !output_stats().dropped);
    output_close();
    printf("  skip: %u frames left out, the sample at its place\n", (unsigned)(index - base));
}

/* Nothing renders: the queue fills, the rest is counted, and after the
 * renderer has caught up all is accepted again. */
static void full(void)
{
    static int16_t out[2 * 4800];

    start(10);
    for (int i = 0; i < 40000; i++) output_opl(0x20, (uint8_t)i);
    REQUIRE(output_stats().dropped == 40000 - 32768);
    for (int i = 0; i < 20; i++) output_sample(timer_clock, noise, 28000, 91);
    REQUIRE(output_stats().dropped == 40000 - 32768 + 20);
    output_mark();
    output_render(out, 480);
    for (int turn = 0; turn < 50; turn++) {
        output_sample(timer_clock, noise, 28000, 91);
        timer_clock += 16572 * 4;
        output_mark();
        output_render(out, 2300);
    }
    REQUIRE(output_stats().dropped == 40000 - 32768 + 20);
    output_close();
    /* Closed: nothing is kept and nothing is counted. */
    for (int i = 0; i < 40000; i++) output_opl(0x20, 0);
    REQUIRE(output_open() && !output_stats().dropped);
    output_close();
    printf("  full: %d events refused, then accepted again\n", 40000 - 32768 + 20);
}

static void device(void)
{
    struct timespec begin, now;
    OutputStats stats;
    int turns = 0;

    for (int again = 0; again < 2; again++) {
        seed = 11;
        listed = 0;
        REQUIRE(sound_device_open());
        REQUIRE(!sound_device_open());
        clock_gettime(CLOCK_MONOTONIC, &begin);
        for (int64_t done = 0, due = 0; due < 72 * 2;) {
            clock_gettime(CLOCK_MONOTONIC, &now);
            due = ((now.tv_sec - begin.tv_sec) * 1000 + (now.tv_nsec - begin.tv_nsec) / 1000000) * 72 / 1000;
            for (; done < due; done++, turns++) game();
            nanosleep(&(struct timespec){0, 4000000}, 0);
        }
        stats = output_stats();
        sound_device_close();
        REQUIRE(!stats.dropped);
        /* A second or so of real time cannot be held, if it was rendered. */
        REQUIRE(stats.starved < 48000);
        printf("  device: %d turns, %u held, %u left out\n", turns, stats.starved, stats.skipped);
    }
}

int main(int count, char **mode)
{
    for (int i = 1; i < count; i++) {
        if (!strcmp(mode[i], "render")) for (uint32_t n = 1; n <= 6; n++) render(n, 0);
        else if (!strcmp(mode[i], "starve")) for (uint32_t n = 1; n <= 6; n++) render(n, 1);
        else if (!strcmp(mode[i], "skip")) skip();
        else if (!strcmp(mode[i], "full")) full();
        else if (!strcmp(mode[i], "device")) device();
        else return 2;
    }
    return 0;
}
