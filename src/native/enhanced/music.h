// The music of a match: the tunes for the AdLib card in the files of the player,
// with the driver of the game (sound/alfx.h) and an emulated chip, as in Classic.
// Which tune follows Classic too (gameloop.c and audio.c in src/dune2-v107): quiet
// ones one after the other, one for a fight when somebody is hit, and one for the
// end. It plays nothing itself (speaker.h does), so the checks can listen too.
#pragma once
#include "assets/decode.h"
#include "match.h"

typedef enum { MOOD_QUIET, MOOD_FIGHT, MOOD_WON, MOOD_LOST } Mood;
enum { MUSIC_RATE = 48000, QUIET_TUNES = 9, FIGHT_TUNES = 6 };

// False when the files have no music that can be played. seed: which tunes come.
bool music_open(uint32_t seed);
// True when another tune has begun: what was rendered before is out of date. A
// quiet mood, or the one that there is already, lets the tune go on to its end.
bool music_mood(Mood mood, House house);
bool music_begin(void); // of another match: a quiet tune; true, as above
// Which mood that is, as often as somebody asks: a fight from a hit on
// something of the player on, until there has been none for a while.
Mood music_listen(const Match *m, int player);
void music_render(int16_t *samples, int frames); // one channel
int music_tune(void);   // the number in Classic, 0 for none
// One of the short effects that the driver makes, by its number in Classic; empty
// when the files do not have it. The tune goes on.
Sound music_effect(int number);
