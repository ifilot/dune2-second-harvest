// What the player hears of a match: which sound of the game goes with what
// happened, how loud it is, and what the voice of the house says. Which one it is
// follows Classic (audio.c, explosn.c and unitdata.c in src/dune2-v107). It plays
// nothing itself (speaker.h does), so the checks can listen too.
#pragma once
#include "assets/decode.h"
#include "view.h"

typedef enum {
    SOUND_NONE,
    SOUND_SCREAM, // the first of SCREAMS
    SOUND_SCREAM_LAST = SOUND_SCREAM + 4,
    SOUND_CRUSHED,
    SOUND_GUN,
    SOUND_GUNS,
    SOUND_CANNON,
    SOUND_ROCKET,
    SOUND_SMALL_ROCKET,
    SOUND_BLAST_SMALL,
    SOUND_BLAST_MEDIUM,
    SOUND_BLAST_LARGE,
    SOUND_BLAST_SAND,
    SOUND_BLAST_GAS,
    SOUND_SWALLOW, // a sandworm
    SOUND_CRUMBLE,
    SOUND_PLACED,
    SOUND_SET_DOWN,
    SOUND_STATIC, // the radar goes on or off
    SOUND_SONIC, // these three come from the music driver
    SOUND_CREDIT_UP,
    SOUND_CREDIT_DOWN,
    SOUND_COIN_UP, // in their place, for who likes that better
    SOUND_COIN_DOWN,
    ANSWER_FOOT, // units that are selected, or get an order
    ANSWER_VEHICLE,
    ANSWER_AFFIRM,
    ANSWER_REPORT,
    ANSWER_MOVE_OUT,
    ANSWER_OVER_OUT,
    WORD_HARKONNEN, // from here on each house has a voice of its own; the first three like House
    WORD_ATREIDES,
    WORD_ORDOS,
    WORD_FREMEN,
    WORD_SABOTEUR,
    WORD_UNIT,
    WORD_HARVESTER,
    WORD_VEHICLE,
    WORD_STRUCTURE,
    WORD_MISSILE,
    WORD_FRIGATE,
    WORD_WARNING,
    WORD_WORM,
    WORD_DEPLOYED,
    WORD_DESTROYED,
    WORD_CAPTURED,
    WORD_REPAIRED,
    WORD_LAUNCHED,
    WORD_ARRIVED,
    WORD_APPROACHING,
    WORD_RADAR,
    WORD_ON,
    WORD_OFF,
    WORD_CONSTRUCTED, // these are whole sentences
    WORD_ATTACKED,
    WORD_WON,
    WORD_LOST,
    SOUNDS
} SoundId;
enum { SCREAMS = 5, WORDS_MOST = 3 };

// All of them, with the voice of a house; one that the files do not have is
// empty. They are read once and stay until the end of the program.
const Sound *sounds_of(House house);

// What somebody has heard already, and what is still to come.
typedef struct {
    uint32_t heard; // of Match.noise_count
    uint32_t turn;  // one after the other, where there are several to choose from
    struct {
        SoundId sound;
        int32_t x, y;
        uint32_t due;
    } late[64]; // explosions that begin later than they were
    int late_count;
    SoundId words[WORDS_MOST]; // of the message that is spoken
    int word, word_count;
    struct {
        SoundId words[WORDS_MOST];
        uint32_t tick;
    } said[16]; // not again so soon
    uint32_t said_count;
    bool ended; // nothing more to say
} Ears;

enum { EFFECTS_MOST = 12 };
typedef struct {
    struct {
        SoundId sound;
        float volume, side; // up to 1; -1 left to 1 right
    } effects[EFFECTS_MOST];
    int effect_count;
    SoundId answer, word, tick; // or SOUND_NONE; tick: of the credits
} Heard;

// Since the last time. speaking: a word is still being spoken, and the next one
// has to wait. Answers View.ask and View.counted, and takes them back.
void ears_listen(Ears *e, View *v, bool speaking, Heard *heard);
void ears_end(Ears *e, bool won); // the match is decided
