// The music of a match without a sound card: every tune is there and is heard,
// each mood has its own, none comes twice in a row, and the notes are those that
// they were. Run with the folder of the game (tests/native/with_game.py). Prints
// a sum of the samples, which is the same on every system (windows_check.py).
#include "app/settings.h"
#include "music.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test)                                                                                \
    do {                                                                                           \
        if (!(test)) {                                                                             \
            fprintf(stderr, "Failed at %d: %s\n", __LINE__, #test);                                \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static uint64_t sum = 0xcbf29ce484222325u;

// So many seconds; gives the loudest sample.
static int hear(int seconds) {
    static int16_t samples[MUSIC_RATE];
    int most = 0;
    while (seconds--) {
        for (int at = 0, part = 1; at < MUSIC_RATE; at += part, part = part * 7 % 997 + 1) { // in uneven parts
            part = part > MUSIC_RATE - at ? MUSIC_RATE - at : part;
            music_render(samples + at, part);
        }
        for (int i = 0; i < MUSIC_RATE; i++) {
            most = abs(samples[i]) > most ? abs(samples[i]) : most;
            sum = (sum ^ (uint16_t)samples[i]) * 0x100000001b3u;
        }
    }
    return most;
}

static bool quiet(int tune) { return tune >= 8 && tune < 8 + QUIET_TUNES; }
static bool fight(int tune) { return tune >= 17 && tune < 17 + FIGHT_TUNES; }

static int run(void) {
    bool heard[32] = {0};
    CHECK(music_open(5) && quiet(music_tune()));
    // All of them come, and never the same one again at once.
    for (int i = 0, last = music_tune(); i < 60; i++, last = music_tune()) {
        CHECK(music_begin() && quiet(music_tune()) && music_tune() != last);
        if (!heard[music_tune()])
            CHECK(hear(3) > 500);
        heard[music_tune()] = true;
    }
    // A fight interrupts, once; its tune goes on when it is quiet again.
    CHECK(!music_mood(MOOD_QUIET, HOUSE_ATREIDES));
    for (int i = 0, before = 0; i < 60; i++) {
        CHECK(music_mood(MOOD_FIGHT, HOUSE_ATREIDES) && fight(music_tune()) && !music_mood(MOOD_FIGHT, HOUSE_ATREIDES));
        const int now = music_tune();
        CHECK(now != before && !music_mood(MOOD_QUIET, HOUSE_ATREIDES) && music_tune() == now);
        CHECK(!music_mood(MOOD_FIGHT, HOUSE_ATREIDES) && music_tune() == now);
        if (!heard[now])
            CHECK(hear(3) > 500);
        heard[now] = true;
        before = now;
        CHECK(music_begin() && quiet(music_tune()));
    }
    for (int i = 8; i < 17 + FIGHT_TUNES; i++)
        CHECK(heard[i]);
    // To its end: a quiet one follows, or another fight.
    CHECK(music_mood(MOOD_FIGHT, HOUSE_ORDOS));
    const int first = music_tune();
    CHECK(hear(95) > 500 && fight(music_tune()) && music_tune() != first);
    music_mood(MOOD_QUIET, HOUSE_ORDOS);
    CHECK(hear(95) > 500 && quiet(music_tune()));
    // The end, for each house its own.
    static const int won[] = {6, 7, 5}, lost[] = {3, 4, 2};
    static const House houses[] = {HOUSE_HARKONNEN, HOUSE_ATREIDES, HOUSE_ORDOS};
    for (int i = 0; i < 3; i++) {
        music_begin();
        CHECK(music_mood(MOOD_WON, houses[i]) && music_tune() == won[i] && hear(3) > 500);
        CHECK(hear(55) > 500 && music_tune() == won[i] && hear(3) > 0 && quiet(music_tune())); // it would go on for ever
        music_begin();
        CHECK(music_mood(MOOD_LOST, houses[i]) && music_tune() == lost[i] && hear(3) > 500);
        CHECK(hear(8) > 0 && quiet(music_tune())); // a short one
    }
    // When it is a fight.
    Player player = {.hit = NOWHERE};
    Match m = {.players = &player, .player_count = 1, .tick = 100};
    CHECK(music_listen(&m, 0) == MOOD_QUIET);
    player.hit = 7;
    player.hit_tick = 90;
    CHECK(music_listen(&m, 0) == MOOD_FIGHT);
    m.tick += 11 * TICKS;
    CHECK(music_listen(&m, 0) == MOOD_QUIET);
    printf("music: sum %016llx\n", (unsigned long long)sum);
    return 0;
}

int main(int argc, char **argv) {
    char reason[STORE_REASON];
    CHECK(!music_open(1) && !music_tune() && !music_begin() && !hear(1)); // without the files: silence
    CHECK(argc > 1 && settings_link(argv[1], false, reason));
    const int status = run();
    puts(status ? "FAIL" : "PASS");
    return status;
}
