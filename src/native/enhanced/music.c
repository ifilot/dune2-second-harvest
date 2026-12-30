#include "music.h"
#include "art.h"
#include "sound/alfx.h"
#include "vendor/nuked-opl3/opl3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A file DUNE<bank>.ADL and the number in it; from audio_sequence_entries.
static const struct {
    uint8_t bank, track;
} tunes[] = {{0, 0},  {1, 2},  {1, 3},  {1, 4},  {1, 5},  {17, 4}, {8, 3},  {8, 2},   {1, 6},   {2, 6},  {3, 6}, {4, 6},
             {5, 6},  {6, 6},  {9, 4},  {9, 5},  {18, 6}, {10, 7}, {11, 7}, {12, 7},  {13, 7},  {14, 7}, {15, 7}};
enum { QUIET_FIRST = 8, FIGHT_FIRST = QUIET_FIRST + QUIET_TUNES, TUNES = FIGHT_FIRST + FIGHT_TUNES };
_Static_assert(sizeof tunes / sizeof *tunes == TUNES, "a tune is missing");
static const uint8_t won[] = {[HOUSE_HARKONNEN] = 6, [HOUSE_ATREIDES] = 7, [HOUSE_ORDOS] = 5};
static const uint8_t lost[] = {[HOUSE_HARKONNEN] = 3, [HOUSE_ATREIDES] = 4, [HOUSE_ORDOS] = 2};

enum { WON_MOST = 60 * MUSIC_RATE }; // those have no end of their own
enum { TRACKS = 120 }; // the first bytes of a file: which sequence each of them is
enum { START = 2, BANK = 4, PLAY = 6, PLAYING = 7 }; // commands of the driver
#define DRIVER_SUM 0xf1fad02au                       // the only one that alfx.c knows

typedef struct {
    Alfx driver;
    opl3_chip chip;
    int due; // of the next tick, in parts of a frame: ALFX_RATE of them are one
} Card;
static Card card;
static bool open;
static Mood mood;
static int tune, last[2]; // last: the quiet one and the one for a fight, or 0
static uint32_t dice;
static int played; // frames of this tune

static void write_chip(void *context, uint8_t reg, uint8_t value) {
    OPL3_WriteRegBuffered(context, reg, value);
}

static void read_driver(void *to) {
    *(Span *)to = game_file("ALFX.DRV");
}

typedef struct {
    int number;
    Span file;
} Bank;

static void read_bank(void *to) {
    char name[16];
    Bank *bank = to;
    snprintf(name, sizeof name, "DUNE%d.ADL", bank->number);
    bank->file = game_file(name);
}

// From the beginning, so that nothing is left of what was before.
static bool start(Card *c, int number, int track) {
    Span image = {0};
    Bank bank = {number, {0}};
    char reason[STORE_REASON];
    if (!game_read(read_driver, &image, reason) || !game_read(read_bank, &bank, reason) ||
        image.size != sizeof c->driver.image || bank.file.size <= TRACKS)
        return false;
    uint32_t sum = 2166136261u;
    for (size_t i = 0; i < image.size; i++)
        sum = (sum ^ image.data[i]) * 16777619u;
    const int sequence = bank.file.data[track];
    if (sum != DRIVER_SUM || sequence == 255)
        return false;
    c->driver = (Alfx){.write = write_chip, .context = &c->chip, .bank_length = sizeof c->driver.bank};
    memcpy(c->driver.image, image.data, image.size);
    const size_t size = bank.file.size - TRACKS;
    memcpy(c->driver.bank, bank.file.data + TRACKS, size < sizeof c->driver.bank ? size : sizeof c->driver.bank);
    OPL3_Reset(&c->chip, MUSIC_RATE);
    c->due = 0;
    alfx_command(&c->driver, START, 0, 0, 0);
    alfx_command(&c->driver, BANK, 0, 0, ALFX_BANK);
    alfx_command(&c->driver, PLAY, (uint16_t)sequence, 0, 0);
    return !c->driver.failed;
}

static bool play(int number) {
    const bool good = start(&card, tunes[number].bank, tunes[number].track);
    tune = good ? number : 0;
    played = 0;
    return good;
}

// Every bank has the effects of the driver beside its tunes. It is made as loud as
// eight bits can hold, since it has to be stored like the others.
Sound music_effect(int number) {
    enum { MOST = 4 * MUSIC_RATE, EACH = 2, QUIET = MUSIC_RATE / 50 };
    static Card other;
    static int16_t made[MOST];
    Sound sound = {0};
    int loudest = 0, end = 0;
    if (!start(&other, 1, number))
        return sound;
    for (int i = 0; i < MOST; i++, other.due -= ALFX_RATE) {
        int16_t both[2];
        if (other.due <= 0) {
            alfx_tick(&other.driver);
            other.due += MUSIC_RATE;
        }
        OPL3_GenerateStream(&other.chip, both, 1);
        made[i] = both[0];
        loudest = abs(made[i]) > loudest ? abs(made[i]) : loudest;
    }
    for (int i = 0; i < MOST; i++)
        if (50 * abs(made[i]) > loudest)
            end = i + 1;
        else if (end && i - end > QUIET)
            break; // what comes after a silence is only the end of the note
    if (other.driver.failed || !loudest)
        return sound;
    sound = (Sound){match_room(NULL, (size_t)end / EACH + 1, 1), (size_t)end / EACH, MUSIC_RATE / EACH};
    for (size_t i = 0; i < sound.size; i++)
        sound.samples[i] = (uint8_t)(128 + (made[EACH * i] + made[EACH * i + 1]) * 120 / (2 * loudest));
    return sound;
}

// One of its kind, but not the last one of them again.
static bool next_tune(void) {
    const bool fight = mood == MOOD_FIGHT;
    const int first = fight ? FIGHT_FIRST : QUIET_FIRST, count = fight ? FIGHT_TUNES : QUIET_TUNES;
    dice = dice * 1664525u + 1013904223u;
    const int before = last[fight], step = (int)((dice >> 8) % (uint32_t)(before ? count - 1 : count));
    last[fight] = before ? first + (before - first + 1 + step) % count : first + step;
    return play(last[fight]);
}

bool music_open(uint32_t seed) {
    dice = seed;
    tune = last[0] = last[1] = 0;
    mood = MOOD_QUIET;
    open = next_tune();
    return open;
}

bool music_begin(void) {
    mood = MOOD_QUIET;
    return open && next_tune();
}

bool music_mood(Mood wanted, House house) {
    const Mood before = mood;
    if (!open || wanted == before)
        return false;
    mood = wanted;
    if (wanted == MOOD_QUIET)
        return false;
    return wanted == MOOD_FIGHT ? (tune < FIGHT_FIRST && next_tune()) : play((wanted == MOOD_WON ? won : lost)[house]);
}

Mood music_listen(const Match *m, int player) {
    enum { WHILE = 10 * TICKS };
    const Player *p = m->players + player;
    return p->hit != NOWHERE && m->tick - p->hit_tick < WHILE ? MOOD_FIGHT : MOOD_QUIET;
}

int music_tune(void) { return open ? tune : 0; }

void music_render(int16_t *samples, int frames) {
    while (frames) {
        if (!open || !tune) {
            memset(samples, 0, (size_t)frames * sizeof *samples);
            return;
        }
        if (card.due <= 0) {
            alfx_tick(&card.driver);
            card.due += MUSIC_RATE;
            if (card.driver.failed || alfx_command(&card.driver, PLAYING, 0, 0, 0) <= 0 ||
                (mood == MOOD_WON && played >= WON_MOST)) {
                if (mood == MOOD_WON || mood == MOOD_LOST)
                    mood = MOOD_QUIET;
                next_tune();
                continue;
            }
        }
        const int until = (card.due + ALFX_RATE - 1) / ALFX_RATE;
        int16_t both[2 * 256];
        const int count = frames < 256 ? frames < until ? frames : until : until < 256 ? until : 256;
        OPL3_GenerateStream(&card.chip, both, (uint32_t)count);
        // The card has one channel, so both are the same. Twice as loud: no tune
        // needs more than half of the room, and all are softer than the sounds.
        for (int i = 0; i < count; i++) {
            const int loud = 2 * both[2 * i];
            *samples++ = (int16_t)(loud > INT16_MAX ? INT16_MAX : loud < INT16_MIN ? INT16_MIN : loud);
        }
        frames -= count;
        played += count;
        card.due -= count * ALFX_RATE;
    }
}
