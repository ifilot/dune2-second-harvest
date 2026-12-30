/* The sound output: a queue of stamped events from the game thread, and the
 * renderer that the audio thread calls. There is one writer and one reader,
 * so the two counters of each ring are enough.
 *
 * The renderer keeps the distances between the events as their stamps give
 * them. When it has caught up with the last mark of the game it stands
 * still on that timeline while the chip goes on sounding; the time lost so
 * is the delay that the next marks fill. When it is more than LAG_MAX
 * behind it takes the events up to LAG_KEPT without rendering. */
#include "output.h"
#include "audiodrv.h"
#include "opl3.h"
#include <stdatomic.h>
#include <string.h>

enum {
    EVENTS = 1 << 15,
    BYTES = 1 << 18, /* the largest VOC file of v1.0 has 27950 bytes */
    LAG_MAX = OUTPUT_RATE / 4,
    LAG_KEPT = OUTPUT_RATE / 20
};

enum kind { EVENT_OPL, EVENT_SAMPLE, EVENT_STOP };

struct event {
    uint64_t when;
    uint32_t count; /* of the bytes of a sample */
    uint32_t at;    /* where they are in the ring of bytes */
    uint16_t period;
    uint8_t kind, reg, value;
};

static struct event events[EVENTS];
static uint8_t bytes[BYTES];
static _Atomic uint32_t events_in, events_out, bytes_out;
static uint32_t bytes_in; /* game thread only */
static _Atomic uint64_t marked;
static atomic_bool active;
static atomic_uint dropped, starved, skipped;

/* The renderer. */
static opl3_chip chip;
static int64_t position; /* the next frame of the timeline */
static struct {
    uint32_t at, count, period; /* count 0: nothing plays */
    uint32_t index, phase;      /* phase in microseconds * OUTPUT_RATE */
} sample;

/*--------------------------------------------------------------------------
 * Game thread. */

/* The last value of each register, for a device that is opened later. */
static uint8_t registers[256];

void (*output_listener)(const OutputEvent *event);

static bool put(struct event event)
{
    uint32_t in = atomic_load_explicit(&events_in, memory_order_relaxed);
    if (in - atomic_load_explicit(&events_out, memory_order_acquire) >=
        EVENTS) {
        atomic_fetch_add(&dropped, 1);
        return false;
    }
    events[in % EVENTS] = event;
    atomic_store_explicit(&events_in, in + 1, memory_order_release);
    return true;
}

void output_opl(uint8_t reg, uint8_t value)
{
    registers[reg] = value;
    if (output_listener)
        output_listener(&(OutputEvent){.kind = OUTPUT_OPL, .when = timer_clock,
                                       .reg = reg, .value = value});
    if (atomic_load(&active))
        put((struct event){
            .when = timer_clock, .kind = EVENT_OPL, .reg = reg, .value = value});
}

void output_sample(uint64_t when, const uint8_t *pcm, uint32_t count,
                   unsigned period)
{
    uint32_t in = bytes_in;
    uint32_t first;

    if (output_listener)
        output_listener(&(OutputEvent){.kind = OUTPUT_SAMPLE, .when = when,
                                       .pcm = pcm, .count = count,
                                       .period = period});
    if (!atomic_load(&active) || !count) return;
    if (count > BYTES || in - atomic_load_explicit(&bytes_out,
                                                   memory_order_acquire) >
                             BYTES - count) {
        atomic_fetch_add(&dropped, 1);
        return;
    }
    first = BYTES - in % BYTES;
    if (first > count) first = count;
    memcpy(bytes + in % BYTES, pcm, first);
    memcpy(bytes, pcm + first, count - first);
    /* The bytes are only taken with the event: that frees them later. */
    if (put((struct event){.when = when,
                           .kind = EVENT_SAMPLE,
                           .at = in,
                           .count = count,
                           .period = (uint16_t)period}))
        bytes_in = in + count;
}

void output_sample_stop(void)
{
    if (output_listener)
        output_listener(&(OutputEvent){.kind = OUTPUT_STOP, .when = timer_now()});
    if (atomic_load(&active))
        put((struct event){.when = timer_now(), .kind = EVENT_STOP});
}

void output_sequence(const char *name, int number, int volume)
{
    if (output_listener)
        output_listener(&(OutputEvent){.kind = OUTPUT_SEQUENCE,
                                       .when = timer_clock, .name = name,
                                       .number = number, .volume = volume});
}

void output_mark(void)
{
    atomic_store_explicit(&marked, timer_clock, memory_order_release);
}

bool output_open(void)
{
    int reg;

    if (atomic_load(&active)) return false;
    OPL3_Reset(&chip, OUTPUT_RATE);
    for (reg = 0; reg < 256; reg++)
        if (registers[reg]) OPL3_WriteReg(&chip, (uint16_t)reg, registers[reg]);
    atomic_store(&events_in, 0);
    atomic_store(&events_out, 0);
    bytes_in = 0;
    atomic_store(&bytes_out, 0);
    atomic_store(&dropped, 0);
    atomic_store(&starved, 0);
    atomic_store(&skipped, 0);
    memset(&sample, 0, sizeof sample);
    atomic_store(&marked, timer_clock);
    position = (int64_t)(timer_clock * OUTPUT_RATE / TIMER_HZ);
    atomic_store(&active, true);
    return true;
}

void output_close(void)
{
    atomic_store(&active, false);
}

OutputStats output_stats(void)
{
    return (OutputStats){atomic_load(&dropped), atomic_load(&starved),
                         atomic_load(&skipped)};
}

/*--------------------------------------------------------------------------
 * Audio thread. */

static int64_t frame_of(uint64_t when)
{
    return (int64_t)(when * OUTPUT_RATE / TIMER_HZ);
}

/* The bytes of the sample that played, and of any before it, are free. */
static void sample_ends(void)
{
    if (sample.count)
        atomic_store_explicit(&bytes_out, sample.at + sample.count,
                              memory_order_release);
    sample.count = 0;
}

/* The next event at or before the frame limit, or null. */
static const struct event *peek(int64_t limit)
{
    uint32_t out = atomic_load_explicit(&events_out, memory_order_relaxed);
    if (out == atomic_load_explicit(&events_in, memory_order_acquire))
        return 0;
    return frame_of(events[out % EVENTS].when) <= limit ? &events[out % EVENTS]
                                                        : 0;
}

static void take(const struct event *event)
{
    switch (event->kind) {
    case EVENT_OPL:
        OPL3_WriteRegBuffered(&chip, event->reg, event->value);
        break;
    case EVENT_SAMPLE:
        sample_ends();
        sample.at = event->at;
        sample.count = event->count;
        sample.period = event->period;
        sample.index = sample.phase = 0;
        break;
    case EVENT_STOP: sample_ends(); break;
    }
    atomic_fetch_add_explicit(&events_out, 1, memory_order_release);
}

/* Add the sample to n frames; each byte is held for its period. Null stereo
 * only moves on. The level is that of the card at full volume: SBDIG.ADV
 * has no other. */
static void mix_sample(int16_t *stereo, int n)
{
    while (n-- && sample.count) {
        if (stereo) {
            int pcm = (bytes[(sample.at + sample.index) % BYTES] - 128) * 256;
            for (int side = 0; side < 2; side++) {
                int sum = stereo[side] + pcm;
                stereo[side] = (int16_t)(sum > 32767    ? 32767
                                         : sum < -32768 ? -32768
                                                        : sum);
            }
            stereo += 2;
        }
        sample.phase += 1000000;
        while (sample.phase >= sample.period * OUTPUT_RATE) {
            sample.phase -= sample.period * OUTPUT_RATE;
            if (++sample.index == sample.count) {
                sample_ends();
                break;
            }
        }
    }
}

static void render(int16_t *stereo, int n)
{
    OPL3_GenerateStream(&chip, stereo, n);
    mix_sample(stereo, n);
}

int output_ready(void)
{
    int64_t end = frame_of(atomic_load_explicit(&marked, memory_order_acquire));
    return end > position ? (int)(end - position) : 0;
}

bool output_render(int16_t *stereo, int frames)
{
    int64_t end = frame_of(atomic_load_explicit(&marked, memory_order_acquire));
    const struct event *event;

    if (end - position > LAG_MAX) {
        int64_t target = end - LAG_KEPT;
        while (position < target) {
            int64_t next = target;
            event = peek(target);
            if (event && frame_of(event->when) < next)
                next = frame_of(event->when);
            if (next > position) {
                mix_sample(0, (int)(next - position));
                atomic_fetch_add(&skipped, (unsigned)(next - position));
                position = next;
            }
            if (event) take(event);
        }
    }
    while (frames > 0) {
        int64_t n = frames;
        while ((event = peek(position))) take(event);
        if (position >= end) {
            render(stereo, frames);
            atomic_fetch_add(&starved, (unsigned)frames);
            return true;
        }
        if (n > end - position) n = end - position;
        event = peek(position + n - 1);
        if (event) n = frame_of(event->when) - position;
        render(stereo, (int)n);
        position += n;
        stereo += 2 * n;
        frames -= (int)n;
    }
    return true;
}
