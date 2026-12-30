/* The sound of a run in files, for tests and for listening afterwards:
 * --sound-log writes a line for each event that reaches output.c,
 *   TICKS TIME opl REGISTER VALUE            hexadecimal
 *   TICKS TIME play BANK NUMBER VOLUME       a sequence of the FM driver
 *   TICKS TIME voice BYTES PERIOD FNV        microseconds a byte, FNV-1a
 *   TICKS TIME stop                          the voice is stopped
 * TICKS is clock_ticks, TIME counts periods of the PC timer (1193182 Hz).
 * --wav renders the events, as the device would, to 48 kHz stereo: on the
 * clock of the machine, so nothing is lost and two runs give one file. */
#include "../sound/audiodrv.h"
#include "../sound/output.h"
#include "host.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

extern uint32_t clock_ticks; /* engine/time/clock.c */

static FILE *events, *wave;
static uint32_t frames;

static void listen(const OutputEvent *event)
{
    uint32_t hash = 2166136261u;

    fprintf(events, "%" PRIu32 " %" PRIu64, clock_ticks, event->when);
    switch (event->kind) {
    case OUTPUT_OPL:
        fprintf(events, " opl %02X %02X\n", event->reg, event->value);
        break;
    case OUTPUT_SAMPLE:
        for (uint32_t i = 0; i < event->count; i++)
            hash = (hash ^ event->pcm[i]) * 16777619u;
        fprintf(events, " voice %" PRIu32 " %u %" PRIu32 "\n", event->count,
                event->period, hash);
        break;
    case OUTPUT_STOP: fprintf(events, " stop\n"); break;
    case OUTPUT_SEQUENCE:
        fprintf(events, " play %s %d %d\n", event->name ? event->name : "-",
                event->number, event->volume);
        break;
    }
}

static void little(uint8_t *to, uint32_t value, int bytes)
{
    while (bytes--) {
        *to++ = (uint8_t)value;
        value >>= 8;
    }
}

static bool header(void)
{
    uint8_t h[44] = "RIFF....WAVEfmt ";

    little(h + 4, 36 + frames * 4, 4);
    little(h + 16, 16, 4);
    little(h + 20, 1, 2); /* PCM */
    little(h + 22, 2, 2);
    little(h + 24, OUTPUT_RATE, 4);
    little(h + 28, OUTPUT_RATE * 4, 4);
    little(h + 32, 4, 2);
    little(h + 34, 16, 2);
    memcpy(h + 36, "data", 4);
    little(h + 40, frames * 4, 4);
    return fwrite(h, sizeof h, 1, wave) == 1;
}

bool capture_open(const char *log, const char *wav)
{
    if (log && !(events = fopen(log, "wb"))) {
        perror(log);
        return false;
    }
    if (wav && (!(wave = fopen(wav, "wb")) || !header())) {
        perror(wav);
        return false;
    }
    if (events) output_listener = listen;
    if (wave) output_open();
    return true;
}

void capture_poll(void)
{
    int16_t stereo[2 * 1024];
    uint8_t bytes[sizeof stereo];
    int n;

    while (wave && (n = output_ready()) > 0) {
        if (n > 1024) n = 1024;
        output_render(stereo, n);
        for (int i = 0; i < 2 * n; i++)
            little(bytes + 2 * i, (uint16_t)stereo[i], 2);
        fwrite(bytes, 4, (size_t)n, wave);
        frames += (uint32_t)n;
    }
}

bool capture_close(void)
{
    bool good = true;

    capture_poll();
    output_listener = NULL;
    if (events) good = !fclose(events);
    if (wave) {
        output_close();
        good = !fseek(wave, 0, SEEK_SET) && header() && good;
        good = !fclose(wave) && good;
    }
    events = wave = NULL;
    if (!good) fprintf(stderr, "host: the sound could not be written\n");
    return good;
}
