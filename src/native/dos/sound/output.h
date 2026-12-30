/* Where the sound drivers end: stamped events from the game thread, which
 * an audio thread renders. The game thread calls the first group and never
 * learns what became of the events. */
#ifndef PORT_OUTPUT_H
#define PORT_OUTPUT_H
#include <stdbool.h>
#include <stdint.h>

/* Game thread. Times are those of timer_clock (audiodrv.h), which stands
 * between two interrupts; those of samples are of timer_now. */
void output_opl(uint8_t reg, uint8_t value); /* a write of the FM chip, now */
/* Play count unsigned bytes from the time when on, each for period
 * microseconds, in place of what plays. The bytes are copied. */
void output_sample(uint64_t when, const uint8_t *pcm, uint32_t count,
                   unsigned period);
void output_sample_stop(void);
void output_mark(void); /* all events up to timer_clock have been given */
/* A callable driver starts a sequence of the bank file name; only for the
 * listener. */
void output_sequence(const char *name, int number, int volume);

/* Game thread. When set, it is called with each event before the device gets
 * it, also without a device. For tests (host/capture.c). */
typedef struct {
    enum { OUTPUT_OPL, OUTPUT_SAMPLE, OUTPUT_STOP, OUTPUT_SEQUENCE } kind;
    uint64_t when;
    uint8_t reg, value;  /* OPL */
    const uint8_t *pcm;  /* SAMPLE */
    uint32_t count;
    unsigned period;
    const char *name;    /* SEQUENCE */
    int number, volume;
} OutputEvent;
extern void (*output_listener)(const OutputEvent *event);

/* The device. Events are only kept while something renders them. Open and
 * close it with no renderer running. */
enum { OUTPUT_RATE = 48000 };
bool output_open(void);
void output_close(void);
/* Audio thread: the next frames, two channels. Never fails. */
bool output_render(int16_t *stereo, int frames);
/* Frames that can be rendered before the renderer has to hold. */
int output_ready(void);

typedef struct {
    unsigned dropped; /* events lost because the queue was full */
    unsigned starved; /* frames rendered while the game stood still */
    unsigned skipped; /* frames left out because the game ran ahead */
} OutputStats;
OutputStats output_stats(void);

/* device.c: the OpenAL thread. */
bool sound_device_open(void);
void sound_device_close(void);
#endif
