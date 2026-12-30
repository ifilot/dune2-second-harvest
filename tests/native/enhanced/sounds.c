// What the player hears of a match, without a sound card: every sound is in the
// files of the game, each thing that happens has the right one, and the voice
// does not talk without end. Run with the folder of the game
// (tests/native/with_game.py).
#include "app/settings.h"
#include "skirmish.h"
#include "sounds.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static Skirmish game;
static View v;
static Ears ears;
static Heard heard;

static uint32_t seed = 4;
static void start(bool watched) {
    skirmish_free(&game);
    view_close(&v);
    game = skirmish_new(&(SkirmishSetup){.difficulty = NORMAL, .seed = seed, .side = 64, .house = HOUSE_ATREIDES, .players = 3, .watched = watched, .credits = 2500, .peace = 600});
    view_open(&v, NULL, 0);
    view_size(&v, 1280, 720);
    view_match(&v, game.match, 32 * 64 + 32);
    v.all = true; // what is heard here is not where the player has been
    ears = (Ears){0};
}

static void listen(bool speaking) { ears_listen(&ears, &v, speaking, &heard); }

// A shot so many tiles to the right of the middle of the window.
static void shot(ShotType type, int by, double tiles) {
    const double x = (v.x + v.width / 2. / v.zoom) / TILE_DOTS + tiles, y = (v.y + v.height / 2. / v.zoom) / TILE_DOTS;
    match_noise(game.match, (Noise){.kind = NOISE_SHOT, .type = type, .by = by, .x = (int32_t)(x * TILE), .y = (int32_t)(y * TILE)});
}

static bool only(SoundId sound, double volume) {
    return heard.effect_count == 1 && heard.effects[0].sound == sound && fabs(heard.effects[0].volume - volume) < .02;
}

static int files(void) {
    for (int house = 0; house < HOUSES; house++) {
        const Sound *sounds = sounds_of((House)house);
        CHECK(!sounds[SOUND_NONE].size);
        for (int i = SOUND_NONE + 1; i < SOUNDS; i++)
            if (i == SOUND_SONIC)
                CHECK(sounds[i].size > (size_t)sounds[i].rate && sounds[i].size < 3 * (size_t)sounds[i].rate);
            else if (i >= SOUND_CREDIT_UP && i <= SOUND_COIN_DOWN) // made, and short
                CHECK(sounds[i].size > (size_t)sounds[i].rate / 20 && sounds[i].size < (size_t)sounds[i].rate / 3);
            else
                CHECK(sounds[i].size > 1000 && sounds[i].rate >= 3900 && sounds[i].rate < 12000);
        for (int other = 0; other < house; other++) { // each house has its own voice
            const Sound *others = sounds_of((House)other);
            for (int i = WORD_HARKONNEN; i < SOUNDS; i++)
                CHECK(sounds[i].size != others[i].size || memcmp(sounds[i].samples, others[i].samples, sounds[i].size));
        }
    }
    return 0;
}

static int effects(void) {
    start(false);
    Match *m = game.match;
    const double half = v.width / 2. / v.zoom / TILE_DOTS;
    shot(SHOT_BULLET, UNIT_TANK, 0);
    listen(false);
    CHECK(only(SOUND_CANNON, 1) && fabs(heard.effects[0].side) < .02 && !heard.word && !heard.answer);
    listen(false);
    CHECK(!heard.effect_count); // once only
    v.all = false; // in the fog
    shot(SHOT_BULLET, UNIT_TANK, 0);
    listen(false);
    CHECK(!heard.effect_count);
    v.all = true;
    shot(SHOT_BULLET, UNIT_SOLDIER, half - .5);
    listen(false);
    CHECK(only(SOUND_GUN, 1) && heard.effects[0].side > .9);
    shot(SHOT_BULLET, UNIT_QUAD, -half - 10);
    listen(false);
    CHECK(only(SOUND_GUNS, .5) && heard.effects[0].side == -1);
    shot(SHOT_ROCKET, UNIT_LAUNCHER, half + 21);
    listen(false);
    CHECK(!heard.effect_count);
    shot(SHOT_ROCKET, UNIT_LAUNCHER, half + 10);
    shot(SHOT_TURRET_ROCKET, NOBODY, 0);
    shot(SHOT_GAS_ROCKET, UNIT_DEVIATOR, half + 5);
    shot(SHOT_BULLET, NOBODY, 0);
    listen(false);
    CHECK(only(SOUND_ROCKET, 1)); // the loudest of three; the other one has none
    shot(SHOT_SONIC, UNIT_SONIC_TANK, 0);
    listen(false);
    CHECK(only(SOUND_SONIC, 1));
    // A house of nine tiles does not fall down all at once.
    enum { PIECES = 9 };
    for (int i = 0; i < PIECES; i++)
        match_noise(m, (Noise){.kind = NOISE_BLAST, .type = BLAST_COLLAPSE, .x = (int32_t)(v.x * 16) + i * TILE, .y = (int32_t)(v.y * 16) + 100});
    int rounds = 0;
    for (int i = 0; i < 60; i++, m->tick++) {
        listen(false);
        CHECK(!heard.effect_count || only(SOUND_BLAST_LARGE, 1));
        rounds += heard.effect_count;
    }
    CHECK(rounds > 3 && rounds <= PIECES && !ears.late_count);
    // Those on foot do not all cry alike.
    SoundId cries[2];
    for (int i = 0; i < 2; i++) {
        match_noise(m, (Noise){.kind = NOISE_BLAST, .type = BLAST_BODY, .x = (int32_t)(v.x * 16) + 300, .y = (int32_t)(v.y * 16) + 300});
        listen(false);
        CHECK(heard.effect_count == 1);
        cries[i] = heard.effects[0].sound;
        CHECK(cries[i] >= SOUND_SCREAM && cries[i] <= SOUND_SCREAM_LAST);
    }
    CHECK(cries[0] != cries[1]);
    // More than are kept: the last ones are heard.
    for (int i = 0; i < 3 * NOISES; i++)
        shot(SHOT_BULLET, UNIT_TANK, 0);
    listen(false);
    CHECK(only(SOUND_CANNON, 1) && ears.heard == m->noise_count);
    return 0;
}

static void happens(NoiseKind kind, int player, int type, int by) {
    match_noise(game.match, (Noise){.kind = kind, .player = player, .type = type, .by = by});
}

static bool says(SoundId first, SoundId second, SoundId third) {
    const SoundId words[] = {first, second, third, SOUND_NONE};
    for (int i = 0; i < 4; i++) {
        listen(true); // still at the word before
        if (heard.word)
            return false;
        listen(false);
        if (heard.word != words[i])
            return false;
        if (!words[i])
            break;
    }
    return true;
}

static int voice(void) {
    start(false);
    Match *m = game.match; // Atreides, and against them Ordos and Harkonnen
    happens(NOISE_BUILT, 0, BUILDING_WINDTRAP, NOBODY);
    CHECK(says(WORD_CONSTRUCTED, 0, 0));
    happens(NOISE_BUILT, 1, BUILDING_WINDTRAP, NOBODY);
    CHECK(says(0, 0, 0));
    happens(NOISE_DEPLOYED, 0, UNIT_HARVESTER, NOBODY);
    CHECK(says(WORD_ATREIDES, WORD_HARVESTER, WORD_DEPLOYED));
    happens(NOISE_DEPLOYED, 0, UNIT_TANK, NOBODY);
    happens(NOISE_REPAIRED, 0, UNIT_TANK, NOBODY); // while the other one waits
    CHECK(says(WORD_ATREIDES, WORD_UNIT, WORD_DEPLOYED));
    happens(NOISE_DEPLOYED, 0, UNIT_QUAD, NOBODY); // the same so soon
    CHECK(says(0, 0, 0));
    m->tick += 10 * TICKS;
    happens(NOISE_DEPLOYED, 0, UNIT_QUAD, NOBODY);
    CHECK(says(WORD_ATREIDES, WORD_UNIT, WORD_DEPLOYED));
    // Who is lost: mine, and what I destroy; not what the others do to each other.
    happens(NOISE_UNIT_LOST, 0, UNIT_TANK, 1);
    CHECK(says(WORD_ATREIDES, WORD_UNIT, WORD_DESTROYED));
    happens(NOISE_UNIT_LOST, 1, UNIT_TANK, 2);
    CHECK(says(0, 0, 0));
    happens(NOISE_UNIT_LOST, 1, UNIT_TANK, 0);
    CHECK(says(WORD_ORDOS, WORD_UNIT, WORD_DESTROYED));
    happens(NOISE_BUILDING_LOST, 2, BUILDING_SILO, 0);
    CHECK(says(WORD_HARKONNEN, WORD_STRUCTURE, WORD_DESTROYED));
    happens(NOISE_UNIT_LOST, 1, UNIT_SABOTEUR, 0);
    CHECK(says(WORD_SABOTEUR, WORD_DESTROYED, 0));
    // A worm comes for somebody of the player.
    happens(NOISE_WORM, 1, 0, NOBODY);
    CHECK(says(0, 0, 0));
    happens(NOISE_WORM, 0, 0, NOBODY);
    CHECK(says(WORD_WARNING, WORD_WORM, 0));
    happens(NOISE_WORM, 0, 0, NOBODY); // said just now
    CHECK(says(0, 0, 0));
    match_noise(m, (Noise){.kind = NOISE_BLAST, .type = BLAST_SWALLOW, .x = (int32_t)(v.x * 16) + 300, .y = (int32_t)(v.y * 16) + 300});
    listen(true);
    CHECK(heard.effect_count == 1 && heard.effects[0].sound == SOUND_SWALLOW);
    // The radar, once for each change; not at the start, nor for who only watches.
    v.all = false;
    view_match(&v, m, 32 * 64 + 32);
    Player *me = m->players;
    view_step(&v, .1);
    CHECK(says(0, 0, 0));
    me->built |= 1u << BUILDING_OUTPOST;
    me->power_made = me->power_used = 30;
    view_step(&v, .1);
    listen(true);
    CHECK(only(SOUND_STATIC, 1) && !heard.word);
    CHECK(says(WORD_RADAR, WORD_ON, 0));
    view_step(&v, .1);
    CHECK(says(0, 0, 0));
    me->power_used++;
    view_step(&v, .1);
    CHECK(says(WORD_RADAR, WORD_OFF, 0));
    v.all = true;
    view_step(&v, .1);
    CHECK(says(0, 0, 0));
    me->built &= ~(1u << BUILDING_OUTPOST);
    // A building that I lose to somebody or take; the name is that of who had it.
    happens(NOISE_CAPTURED, 0, BUILDING_SILO, 1);
    CHECK(says(WORD_ATREIDES, WORD_STRUCTURE, WORD_CAPTURED));
    happens(NOISE_CAPTURED, 1, BUILDING_SILO, 0);
    CHECK(says(WORD_ORDOS, WORD_STRUCTURE, WORD_CAPTURED));
    happens(NOISE_CAPTURED, 1, BUILDING_SILO, 2);
    CHECK(says(0, 0, 0));
    // An attack comes before what waits, and is not told again for two minutes.
    m->tick += 10 * TICKS;
    happens(NOISE_UNIT_LOST, 0, UNIT_TANK, 1);
    listen(false);
    CHECK(heard.word == WORD_ATREIDES);
    happens(NOISE_ATTACKED, 0, BUILDING_SILO, 1);
    CHECK(says(WORD_ATTACKED, 0, 0));
    m->tick += 119 * TICKS;
    happens(NOISE_ATTACKED, 0, BUILDING_SILO, 1);
    CHECK(says(0, 0, 0));
    m->tick += TICKS;
    happens(NOISE_ATTACKED, 0, BUILDING_SILO, 1);
    CHECK(says(WORD_ATTACKED, 0, 0));
    happens(NOISE_NOTICE, 0, NOTICE_MISSILE, NOBODY);
    CHECK(says(WORD_WARNING, WORD_MISSILE, WORD_APPROACHING));
    happens(NOISE_NOTICE, 0, NOTICE_SABOTEUR, NOBODY);
    CHECK(says(WORD_WARNING, WORD_SABOTEUR, WORD_APPROACHING));
    happens(NOISE_NOTICE, 0, NOTICE_SABOTEUR, NOBODY); // a second one beside it
    CHECK(says(0, 0, 0));
    happens(NOISE_NOTICE, 0, NOTICE_DELIVERY, NOBODY);
    CHECK(says(WORD_FRIGATE, WORD_ARRIVED, 0));
    happens(NOISE_NOTICE, 0, NOTICE_PALACE, NOBODY);
    CHECK(says(0, 0, 0));
    ears_end(&ears, true);
    happens(NOISE_NOTICE, 0, NOTICE_MISSILE, NOBODY);
    CHECK(says(WORD_WON, 0, 0));
    return 0;
}

static int answers(void) {
    start(false);
    Match *m = game.match;
    view_select_all(&v);
    CHECK(v.selected.count == 3);
    listen(false);
    CHECK(heard.answer == ANSWER_VEHICLE);
    listen(false);
    CHECK(!heard.answer);
    view_stop(&v);
    listen(false);
    const SoundId first = heard.answer;
    view_stop(&v);
    listen(false);
    CHECK((first == ANSWER_AFFIRM && heard.answer == ANSWER_REPORT) || (first == ANSWER_REPORT && heard.answer == ANSWER_AFFIRM));
    // Not over the voice, and not later either.
    view_stop(&v);
    listen(true);
    CHECK(!heard.answer);
    listen(false);
    CHECK(!heard.answer);
    // Somebody on foot has other words.
    UnitId id = 0;
    for (int i = 0; i < 64 * 64 && !id; i++)
        id = match_place(m, UNIT_SOLDIER, 0, i % 64, i / 64, 0);
    v.selected.count = 1;
    v.selected.ids[0] = id;
    view_group(&v, 1, true);
    listen(false);
    CHECK(!heard.answer);
    view_group(&v, 1, false);
    listen(false);
    CHECK(heard.answer == ANSWER_FOOT);
    view_stop(&v);
    listen(false);
    CHECK(heard.answer == ANSWER_OVER_OUT);
    view_pointer(&v, 640, 360);
    view_button(&v, MOUSE_RIGHT, true, 0);
    listen(false);
    CHECK(heard.answer == ANSWER_MOVE_OUT);
    return 0;
}

// The counter runs after the credits, and ticks up or down until it is there.
static int credits(void) {
    start(false);
    int32_t *there = &game.match->players[0].credits;
    CHECK(v.credits == 2500 && *there == 2500);
    view_step(&v, .5);
    listen(false);
    CHECK(!heard.tick && v.credits == 2500);
    static const int changes[] = {-1, 1, -300, 700, -2900};
    for (int i = 0; i < 5; i++) {
        const int32_t from = v.credits;
        int ticks = 0, steps = 0;
        for (*there += changes[i]; v.credits != *there && steps < 600; steps++) {
            const int32_t before = v.credits;
            view_step(&v, 1 / 60.);
            listen(true); // also while somebody speaks
            CHECK(changes[i] < 0 ? v.credits <= before && v.credits >= *there : v.credits >= before && v.credits <= *there);
            CHECK(heard.tick == (v.credits == before ? SOUND_NONE : changes[i] < 0 ? SOUND_CREDIT_DOWN : SOUND_CREDIT_UP));
            ticks += heard.tick != SOUND_NONE;
        }
        CHECK(v.credits == *there && from + changes[i] == v.credits && ticks && steps < 60 * 6);
        CHECK(ticks == 1 || changes[i] * changes[i] > 1);
        view_step(&v, .5);
        listen(false);
        CHECK(!heard.tick);
    }
    return 0;
}

// A match of the computer for everybody: nothing in it changes when somebody
// listens, and the voice leaves time in between.
static int whole_match(void) {
    enum { MINUTES = 30, WORD_TICKS = 45 };
    seed = 5; // one in which the player is attacked
    start(true);
    for (int i = 0; i < MINUTES * 60 * TICKS; i++)
        skirmish_tick(&game);
    const uint64_t sum = match_sum(game.match);
    start(true);
    int many[SOUNDS] = {0}, spoken = 0, until = 0;
    for (int i = 0; i < MINUTES * 60 * TICKS; i++) {
        skirmish_tick(&game);
        listen(i < until);
        for (int k = 0; k < heard.effect_count; k++) {
            CHECK(heard.effects[k].sound > SOUND_NONE && heard.effects[k].sound < SOUNDS);
            CHECK(heard.effects[k].volume > 0 && heard.effects[k].volume <= 1 && fabs(heard.effects[k].side) <= 1);
            many[heard.effects[k].sound]++;
        }
        if (heard.word)
            many[heard.word]++, spoken++, until = i + WORD_TICKS;
    }
    CHECK(match_sum(game.match) == sum);
    printf("%d minutes: %d words, the voice speaks %d%% of the time; %d buildings ready, %d deployed, %d attacks, %d destroyed\n",
           MINUTES, spoken, 100 * spoken * WORD_TICKS / (MINUTES * 60 * TICKS), many[WORD_CONSTRUCTED], many[WORD_DEPLOYED],
           many[WORD_ATTACKED], many[WORD_DESTROYED]);
    CHECK(many[WORD_CONSTRUCTED] > 5 && many[WORD_DEPLOYED] > 5 && many[WORD_ATTACKED] && many[WORD_DESTROYED]);
    CHECK(many[WORD_ATTACKED] <= MINUTES / 2 && spoken * WORD_TICKS < MINUTES * 60 * TICKS / 3);
    return 0;
}

int main(int argc, char **argv) {
    char reason[STORE_REASON];
    if (argc < 2 || !settings_link(argv[1], false, reason)) {
        fprintf(stderr, "%s\n", argc < 2 ? "sounds FOLDER" : reason);
        return 2;
    }
    if (files() || effects() || voice() || answers() || credits() || whole_match())
        return 1;
    skirmish_free(&game);
    view_close(&v);
    puts("PASS");
    return 0;
}
