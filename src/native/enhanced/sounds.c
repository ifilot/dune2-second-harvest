#include "sounds.h"
#include "music.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---- The files ----

// %c: the letter of the house whose voice it is.
static const char *const files[SOUNDS] = {
    [SOUND_SCREAM] = "VSCREAM1.VOC",
    [SOUND_SCREAM + 1] = "VSCREAM2.VOC",
    [SOUND_SCREAM + 2] = "VSCREAM3.VOC",
    [SOUND_SCREAM + 3] = "VSCREAM4.VOC",
    [SOUND_SCREAM + 4] = "VSCREAM5.VOC",
    [SOUND_CRUSHED] = "SQUISH2.VOC",
    [SOUND_GUN] = "GUN.VOC",
    [SOUND_GUNS] = "GUNMULTI.VOC",
    [SOUND_CANNON] = "EXCANNON.VOC",
    [SOUND_ROCKET] = "ROCKET.VOC",
    [SOUND_SMALL_ROCKET] = "MISLTINP.VOC",
    [SOUND_BLAST_SMALL] = "EXSMALL.VOC",
    [SOUND_BLAST_MEDIUM] = "EXMED.VOC",
    [SOUND_BLAST_LARGE] = "EXLARGE.VOC",
    [SOUND_BLAST_SAND] = "EXSAND.VOC",
    [SOUND_BLAST_GAS] = "EXGAS.VOC",
    [SOUND_CRUMBLE] = "CRUMBLE.VOC",
    [SOUND_PLACED] = "EXDUD.VOC",
    [SOUND_SET_DOWN] = "DROPEQ2P.VOC",
    [SOUND_SWALLOW] = "WORMET3P.VOC",
    [SOUND_STATIC] = "STATICP.VOC",
    [ANSWER_FOOT] = "REPORT1.VOC",
    [ANSWER_VEHICLE] = "REPORT2.VOC",
    [ANSWER_AFFIRM] = "AFFIRM.VOC",
    [ANSWER_REPORT] = "REPORT3.VOC",
    [ANSWER_MOVE_OUT] = "MOVEOUT.VOC",
    [ANSWER_OVER_OUT] = "OVEROUT.VOC",
    [WORD_HARKONNEN] = "%cHARK.VOC",
    [WORD_ATREIDES] = "%cATRE.VOC",
    [WORD_ORDOS] = "%cORDOS.VOC",
    [WORD_FREMEN] = "%cFREMEN.VOC",
    [WORD_SABOTEUR] = "%cSABOT.VOC",
    [WORD_UNIT] = "%cUNIT.VOC",
    [WORD_HARVESTER] = "%cHARVEST.VOC",
    [WORD_VEHICLE] = "%cVEHICLE.VOC",
    [WORD_STRUCTURE] = "%cSTRUCT.VOC",
    [WORD_MISSILE] = "%cMISSILE.VOC",
    [WORD_FRIGATE] = "%cFRIGATE.VOC",
    [WORD_WARNING] = "%cWARNING.VOC",
    [WORD_DEPLOYED] = "%cDEPLOY.VOC",
    [WORD_DESTROYED] = "%cDESTROY.VOC",
    [WORD_CAPTURED] = "%cCAPTURE.VOC",
    [WORD_REPAIRED] = "%cREPAIR.VOC",
    [WORD_LAUNCHED] = "%cLAUNCH.VOC",
    [WORD_ARRIVED] = "%cARRIVE.VOC",
    [WORD_APPROACHING] = "%cAPPRCH.VOC",
    [WORD_WORM] = "%cWORMY.VOC",
    [WORD_RADAR] = "%cRADAR.VOC",
    [WORD_ON] = "%cON.VOC",
    [WORD_OFF] = "%cOFF.VOC",
    [WORD_CONSTRUCTED] = "%cCONST.VOC",
    [WORD_ATTACKED] = "%cATTACK.VOC",
    [WORD_WON] = "%cWIN.VOC",
    [WORD_LOST] = "%cLOSE.VOC"};

static struct {
    Sound sounds[SOUNDS];
    bool read;
} voices[HOUSES];

static void read_voice(void *of) {
    static const char letters[HOUSES] = {[HOUSE_HARKONNEN] = 'H', [HOUSE_ATREIDES] = 'A', [HOUSE_ORDOS] = 'O'};
    const int house = *(const int *)of;
    for (int i = SOUND_NONE + 1; i < SOUNDS; i++) {
        char name[16];
        if (!files[i])
            continue;
        snprintf(name, sizeof name, files[i], letters[house]);
        const Span file = game_file(name);
        if (file.data)
            voices[house].sounds[i] = voc_decode(file);
    }
}

// A coin that is put on a stack of them: some tones that do not go together, as of
// a piece of metal, gone almost at once because the others hold it, and the touch.
static Sound coin(double high) {
    enum { RATE = 24000, SIZE = RATE * 6 / 100, RISE = RATE / 1250, FALL = RATE / 50 };
    static const struct {
        double tone, level, time; // Hz, and seconds until about a third is left
    } parts[] = {{1450, 1, .007}, {2204, .58, .0049}, {3350, .26, .0032}, {4249, .11, .0021}};
    double made[SIZE], loudest = 0, fast = 0, slow = 0;
    uint32_t dice = 1;
    for (int i = 0; i < SIZE; i++) {
        const double at = (double)i / RATE;
        dice = dice * 1664525u + 1013904223u;
        fast += (((dice >> 16) / 32768. - 1) - fast) * .55; // of the noise what lies between two pitches
        slow += (fast - slow) * .2;
        made[i] = .45 * (fast - slow) * exp(-at / .004);
        for (int k = 0; k < (int)(sizeof parts / sizeof *parts); k++)
            made[i] += parts[k].level * sin(2 * 3.14159265358979 * parts[k].tone * high * at + k) * exp(-at / parts[k].time);
        made[i] *= (i < RISE ? (double)i / RISE : 1) * (SIZE - i < FALL ? (double)(SIZE - i) / FALL : 1);
        loudest = fmax(loudest, fabs(made[i]));
    }
    Sound sound = {match_room(NULL, SIZE, 1), SIZE, RATE};
    for (int i = 0; i < SIZE; i++)
        sound.samples[i] = (uint8_t)lround(128 + 120 * made[i] / loudest);
    return sound;
}

const Sound *sounds_of(House house) {
    char reason[STORE_REASON];
    int number = (int)house;
    if (!voices[house].read && !game_read(read_voice, &number, reason))
        fprintf(stderr, "%s\n", reason); // the game goes on with those that are there
    if (!voices[house].read) {
        voices[house].sounds[SOUND_SONIC] = music_effect(43);     // EFFECT_FIRE_SONIC
        voices[house].sounds[SOUND_CREDIT_UP] = music_effect(52); // EFFECT_CREDIT_UP and _DOWN
        voices[house].sounds[SOUND_CREDIT_DOWN] = music_effect(53);
        voices[house].sounds[SOUND_COIN_UP] = coin(1.26);
        voices[house].sounds[SOUND_COIN_DOWN] = coin(1);
    }
    voices[house].read = true;
    return voices[house].sounds;
}

// ---- What goes with it ----

static SoundId of_shot(const Noise *n) {
    if (n->type == SHOT_MINIROCKET)
        return SOUND_SMALL_ROCKET;
    if (n->type == SHOT_SONIC)
        return SOUND_SONIC;
    if (n->type != SHOT_BULLET)
        return SOUND_ROCKET;
    switch (n->by) {
    case UNIT_INFANTRY:
    case UNIT_SOLDIER: return SOUND_GUN;
    case UNIT_TROOPERS:
    case UNIT_TROOPER:
    case UNIT_TRIKE:
    case UNIT_RAIDER_TRIKE:
    case UNIT_QUAD: return SOUND_GUNS;
    case UNIT_TANK:
    case UNIT_SIEGE_TANK:
    case UNIT_DEVASTATOR: return SOUND_CANNON;
    default: return SOUND_NONE; // a turret is not heard in Classic either
    }
}

static const SoundId of_blast[BLAST_KINDS] = {[BLAST_SMALL] = SOUND_BLAST_SMALL,
                                              [BLAST_SMALL_FAST] = SOUND_BLAST_MEDIUM,
                                              [BLAST_GAS] = SOUND_BLAST_GAS,
                                              [BLAST_SAND] = SOUND_BLAST_SAND,
                                              [BLAST_LARGE] = SOUND_BLAST_LARGE,
                                              [BLAST_VEHICLE] = SOUND_BLAST_LARGE,
                                              [BLAST_VEHICLE_SMOKE] = SOUND_BLAST_MEDIUM,
                                              [BLAST_WHEELED] = SOUND_BLAST_MEDIUM,
                                              [BLAST_BARRAGE] = SOUND_BLAST_LARGE,
                                              [BLAST_AIRCRAFT] = SOUND_BLAST_MEDIUM,
                                              [BLAST_SWALLOW] = SOUND_SWALLOW,
                                              [BLAST_COLLAPSE] = SOUND_BLAST_LARGE,
                                              [BLAST_BUILDING_SMOKE] = SOUND_BLAST_MEDIUM,
                                              [BLAST_BODY] = SOUND_SCREAM,
                                              [BLAST_CRUSHED] = SOUND_CRUSHED,
                                              [BLAST_RUBBLE] = SOUND_CRUMBLE};

static void effect(Heard *h, SoundId sound, float volume, float side) {
    for (int i = 0; i < h->effect_count; i++)
        if (h->effects[i].sound == sound) { // several at once are one, the loudest
            if (volume > h->effects[i].volume)
                h->effects[i].volume = volume, h->effects[i].side = side;
            return;
        }
    if (h->effect_count == EFFECTS_MOST)
        return;
    h->effects[h->effect_count].sound = sound;
    h->effects[h->effect_count].volume = volume;
    h->effects[h->effect_count++].side = side;
}

// All that is in the window is as loud, and what is outside less with each tile.
static void effect_at(Heard *h, const View *v, SoundId sound, int32_t to_x, int32_t to_y) {
    enum { FADED = 20 }; // tiles from the window: nothing any more
    const double x = (double)to_x * TILE_DOTS / TILE - v->x, y = (double)to_y * TILE_DOTS / TILE - v->y;
    const double width = (double)v->width / v->zoom, height = (double)v->height / v->zoom;
    const double off_x = x < 0 ? -x : x > width ? x - width : 0, off_y = y < 0 ? -y : y > height ? y - height : 0;
    const double volume = 1 - (off_x > off_y ? off_x : off_y) / (FADED * TILE_DOTS), side = 2 * x / width - 1;
    if (volume > 0)
        effect(h, sound, (float)volume, (float)(side < -1 ? -1 : side > 1 ? 1 : side));
}

// ---- The voice ----

// As in Classic, a message is left out while words of another one wait. An
// urgent one comes in their place. seconds: until the same is said again.
static void say(Ears *e, uint32_t tick, bool urgent, int seconds, SoundId first, SoundId second, SoundId third) {
    enum { SAID = sizeof e->said / sizeof *e->said };
    const SoundId words[WORDS_MOST] = {first, second, third};
    if (e->word < e->word_count && !urgent)
        return;
    for (uint32_t i = 0; i < SAID && i < e->said_count; i++)
        if (!memcmp(e->said[i].words, words, sizeof words) && tick - e->said[i].tick < (uint32_t)(seconds * TICKS))
            return;
    memcpy(e->said[e->said_count % SAID].words, words, sizeof words);
    e->said[e->said_count++ % SAID].tick = tick;
    memcpy(e->words, words, sizeof words);
    e->word = 0;
    e->word_count = third ? 3 : second ? 2 : 1;
}

static void tell(Ears *e, const View *v, const Noise *n) {
    enum { SOON = 10, LATE = 120 }; // the last one is that of Classic
    const bool mine = n->player == v->player;
    const SoundId house = (SoundId)(WORD_HARKONNEN + v->match->players[n->player].house);
    if (n->kind == NOISE_UNIT_LOST && (mine || n->by == v->player)) {
        if (n->type == UNIT_SABOTEUR)
            say(e, n->tick, false, SOON, WORD_SABOTEUR, WORD_DESTROYED, SOUND_NONE);
        else
            say(e, n->tick, false, SOON, n->wild ? WORD_FREMEN : house, WORD_UNIT, WORD_DESTROYED);
    } else if (n->kind == NOISE_BUILDING_LOST && (mine || n->by == v->player))
        say(e, n->tick, false, SOON, house, WORD_STRUCTURE, WORD_DESTROYED);
    else if (n->kind == NOISE_CAPTURED && (mine || n->by == v->player))
        say(e, n->tick, false, SOON, house, WORD_STRUCTURE, WORD_CAPTURED);
    if (!mine)
        return;
    switch (n->kind) {
    case NOISE_BUILT: say(e, n->tick, false, 0, WORD_CONSTRUCTED, SOUND_NONE, SOUND_NONE); break;
    case NOISE_DEPLOYED:
        say(e, n->tick, false, SOON, house, n->type == UNIT_HARVESTER ? WORD_HARVESTER : WORD_UNIT,
            unit_flies((UnitType)n->type) ? WORD_LAUNCHED : WORD_DEPLOYED);
        break;
    case NOISE_REPAIRED: say(e, n->tick, false, SOON, house, WORD_VEHICLE, WORD_REPAIRED); break;
    case NOISE_LAUNCHED: say(e, n->tick, false, 0, WORD_MISSILE, WORD_LAUNCHED, SOUND_NONE); break;
    case NOISE_ATTACKED: say(e, n->tick, true, LATE, WORD_ATTACKED, SOUND_NONE, SOUND_NONE); break;
    case NOISE_WORM: say(e, n->tick, true, LATE, WORD_WARNING, WORD_WORM, SOUND_NONE); break;
    case NOISE_NOTICE:
        if (n->type == NOTICE_DELIVERY)
            say(e, n->tick, false, 0, WORD_FRIGATE, WORD_ARRIVED, SOUND_NONE);
        else if (n->type == NOTICE_FREMEN)
            say(e, n->tick, false, 0, WORD_FREMEN, WORD_UNIT, WORD_DEPLOYED);
        else if (n->type == NOTICE_MISSILE)
            say(e, n->tick, true, 0, WORD_WARNING, WORD_MISSILE, WORD_APPROACHING);
        else if (n->type == NOTICE_SABOTEUR)
            say(e, n->tick, true, SOON, WORD_WARNING, WORD_SABOTEUR, WORD_APPROACHING);
        break;
    default: break;
    }
}

void ears_end(Ears *e, bool won) {
    say(e, 0, true, 0, won ? WORD_WON : WORD_LOST, SOUND_NONE, SOUND_NONE);
    e->ended = true;
}

static SoundId answer(Ears *e, const View *v) {
    const Unit *u = v->selected.count ? match_unit(v->match, v->selected.ids[0]) : NULL;
    const bool foot = u && unit_rules[u->type].movement == MOVE_FOOT;
    switch (v->ask) {
    case ASK_WHO: return foot ? ANSWER_FOOT : ANSWER_VEHICLE;
    case ASK_MOVE:
    case ASK_FIGHT:
    case ASK_OTHER:
        return !foot                  ? (e->turn++ & 1 ? ANSWER_REPORT : ANSWER_AFFIRM)
               : v->ask == ASK_MOVE  ? ANSWER_MOVE_OUT
               : v->ask == ASK_FIGHT ? ANSWER_OVER_OUT
                                     : ANSWER_REPORT;
    default: return SOUND_NONE;
    }
}

void ears_listen(Ears *e, View *v, bool speaking, Heard *h) {
    enum { LATE_MOST = sizeof e->late / sizeof *e->late };
    const Match *m = v->match;
    *h = (Heard){0};
    if (m->noise_count - e->heard > NOISES) // too many since then
        e->heard = m->noise_count - NOISES;
    for (; e->heard != m->noise_count; e->heard++) {
        const Noise *n = m->noises + e->heard % NOISES;
        if (n->kind != NOISE_SHOT && n->kind != NOISE_BLAST && n->kind != NOISE_SET_DOWN) {
            if (!e->ended)
                tell(e, v, n);
            continue;
        }
        // The end of a barrel can be beside the map. Nothing comes out of the fog.
        const int column = n->x / TILE < m->width ? n->x / TILE : m->width - 1, row = n->y / TILE < m->height ? n->y / TILE : m->height - 1;
        if (!view_watches(v, row * m->width + column))
            continue;
        SoundId sound = n->kind == NOISE_SHOT ? of_shot(n) : n->kind == NOISE_BLAST ? of_blast[n->type] : SOUND_SET_DOWN;
        if (sound == SOUND_SCREAM)
            sound += e->turn++ % SCREAMS;
        const int late = n->kind == NOISE_BLAST ? blast_late((BlastKind)n->type, n->x, n->y, n->tick) : 0;
        if (!sound || e->late_count == LATE_MOST)
            continue;
        e->late[e->late_count].sound = sound;
        e->late[e->late_count].x = n->x;
        e->late[e->late_count].y = n->y;
        e->late[e->late_count++].due = n->tick + (uint32_t)late;
    }
    if (v->radar_told) {
        effect(h, SOUND_STATIC, 1, 0);
        if (!e->ended)
            say(e, m->tick, false, 0, WORD_RADAR, v->radar_told > 0 ? WORD_ON : WORD_OFF, SOUND_NONE);
    }
    v->radar_told = 0;
    int left = 0;
    for (int i = 0; i < e->late_count; i++)
        if (e->late[i].due > m->tick)
            e->late[left++] = e->late[i];
        else
            effect_at(h, v, e->late[i].sound, e->late[i].x, e->late[i].y);
    e->late_count = left;
    if (v->ask == ASK_PLACED)
        effect(h, SOUND_PLACED, 1, 0);
    else if (!speaking && e->word == e->word_count) // they do not talk over the voice
        h->answer = answer(e, v);
    v->ask = ASK_NOTHING;
    h->tick = v->counted > 0 ? SOUND_CREDIT_UP : v->counted < 0 ? SOUND_CREDIT_DOWN : SOUND_NONE;
    v->counted = 0;
    if (!speaking && e->word < e->word_count)
        h->word = e->words[e->word++];
}
