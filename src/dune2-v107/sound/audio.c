/* The sounds of the game: effects at a place on the map, spoken messages
 * and music, and the samples that are kept in memory for them.
 *
 * Overlay with the stub segment 3282 (directory row 180), 0000..0869. One
 * original source file; the names are assigned, not historical. The two
 * switch tables of audio_effect_control lie at 0771..0798.
 *
 * Main data
 *   audio_voice_files       the sample files, with a priority
 *   audio_voice_cached      the samples in memory, by the same numbers
 *   audio_voice_buffer      one buffer for the sample that plays; it is
 *                           used for other things as well
 *   audio_voice_priority    the priority of the sample that plays
 *   audio_effect_samples    the sample for each effect, if it has one
 *   audio_voice_messages    the spoken messages (VoiceMessage, sound.h)
 *   audio_voice_queue       the samples of the message still to be spoken
 *   audio_sequence_entries  the music: a file and the number in it
 *
 * How the routines relate
 *   audio_effect_play plays the sample of an effect, or else the effect of
 *   the sound driver. audio_voice_request puts a message into the queue,
 *   and audio_voice_pump, called again and again from the loops of the
 *   game, starts the next sample through audio_voice_play. Without a
 *   sample driver a message is an effect and a line of text instead.
 *   audio_effect_control decides which samples are in memory and loads
 *   them with audio_effect_load. audio_sequence_select starts the music.
 *   The routines that reach the drivers are in sounddrv.c.
 *
 * Build: bcc -ml -d. */
#include <stdio.h>
#include "dune2.h"

/* EXACT: the public routines are declared here, in front of the declaration
 * headers, in the order of the entries of the overlay. */
void far audio_effect_play(int index, unsigned long position);
void far audio_sequence_select(int index);
void far audio_voice_request(int index);
int far audio_voice_pump(void);
void far audio_effect_control(int owner);
void far audio_voice_play(int index);
void far *far audio_effect_load(const char far *name);

#define MUSIC_TRACKS 38

/* A sample file, 6 bytes. The first character of the name says when the
 * sample is in memory (audio_effect_control) and is not part of the file
 * name, except for "%":
 *   %  with a set of a house; %c is the voice letter of the house
 *   +  always, except in the introduction
 *   -  in the introduction
 *   /  in the finale
 *   ?  never: audio_voice_play reads the file each time it is needed.
 *      A %c in the name is the voice letter of the player's house.
 * A sample without a mark is loaded once and stays. */
struct audio_voice_file {
    const char far *name;
    int priority; /* +04 a lower one does not interrupt */
};

/* Defined further down. */
extern struct audio_voice_file audio_voice_files[];

/* The initialized data of this file, DS:01AA..129D. The strings of its
 * tables come last, from DS:0BC6 on. */
/* clang-format off */

/* [DS:01AA] The samples still to be spoken, the next one first; -1 is an
 * empty place. */
int audio_voice_queue[VOICE_QUEUE] = {-1, -1, -1, -1, -1};

#define AUDIO_EFFECT_SAMPLE_COUNT 120

/* [DS:01B4] The sample for each effect number (EFFECT_, sound.h), a row
 * of audio_voice_files (VOC_), or -1 for an effect that only the sound
 * driver can play. Ten effects to a line, or to two lines under their
 * number. */
int audio_effect_samples[AUDIO_EFFECT_SAMPLE_COUNT] = {
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,      /*   0 */
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,      /*  10 */
    /* 20 */
    VOC_EXDUD,    -1,           -1,           -1,           VOC_DROPEQ2P,
    -1,           -1,           -1,           -1,           -1,
    /* 30 */
    VOC_VSCREAM1, VOC_VSCREAM5, VOC_VSCREAM2, VOC_VSCREAM3, VOC_VSCREAM4,
    VOC_SQUISH2,  -1,           -1,           VOC_BUTTON,   VOC_EXGAS,
    /* 40 */
    VOC_EXSAND,   VOC_EXMED,    VOC_ROCKET,   -1,           VOC_CRUMBLE,
    -1,           -1,           -1,           -1,           VOC_EXMED,
    /* 50 */
    VOC_EXSMALL,  VOC_EXLARGE,  -1,           -1,           VOC_EXTINY,
    -1,           VOC_EXCANNON, VOC_EXCANNON, VOC_GUN,      VOC_GUNMULTI,
    /* 60 */
    VOC_CONST,    -1,           VOC_STATICP,  VOC_WORMET3P, VOC_MISLTINP,
    VOC_BLASTER,  VOC_GLASS6,   VOC_LIZARD1,  VOC_FLESH,    VOC_CLICK,
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,      /*  70 */
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,      /*  80 */
     -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1,      /*  90 */
    /* 100 */
    -1,           -1,           -1,           -1,           -1,
    -1,           -1,           -1,           VOC_WIND2BP,  -1,
    /* 110 */
    VOC_BRAKES2P, -1,           VOC_GUNSHOT,  VOC_GLASS,    VOC_MISSLE8,
    -1,           -1,           VOC_CLANK,    VOC_BLOWUP1,  VOC_BLOWUP2
};

#define AUDIO_VOICE_MESSAGE_COUNT 94

/* [DS:02A4] The spoken messages: the samples, played one after the other,
 * then the number of the text and the effect that take their place when
 * samples cannot be played (an EFFECT_ number); text 0 and effect -1 are
 * none. The comment gives the number of the message, which has a VOICE_
 * name in sound.h.
 * The messages from 74 on are those of the introduction (titles.c):
 * their text is 0 or 1, which the sequence player only tests (with 1
 * the caption is drawn although the voice speaks). */
VoiceMessage audio_voice_messages[AUDIO_VOICE_MESSAGE_COUNT] = {
    {{VOC_CONST, -1, -1, -1, -1},
     STR_CONSTRUCTION_COMPLETE, EFFECT_CONSTRUCTION_DONE}, /* 0 */
    {{VOC_WARNING, VOC_ENEMY, VOC_UNIT, VOC_APPRCH, -1},
     STR_ENEMY_UNIT_APPROACHING, -1}, /* 1 */
    {{VOC_WARNING, VOC_ENEMY, VOC_UNIT, VOC_APPRCH, VOC_NORTH},
     STR_ENEMY_UNIT_APPROACHING, -1}, /* 2 */
    {{VOC_WARNING, VOC_ENEMY, VOC_UNIT, VOC_APPRCH, VOC_EAST},
     STR_ENEMY_UNIT_APPROACHING, -1}, /* 3 */
    {{VOC_WARNING, VOC_ENEMY, VOC_UNIT, VOC_APPRCH, VOC_SOUTH},
     STR_ENEMY_UNIT_APPROACHING, -1}, /* 4 */
    {{VOC_WARNING, VOC_ENEMY, VOC_UNIT, VOC_APPRCH, VOC_WEST},
     STR_ENEMY_UNIT_APPROACHING, -1}, /* 5 */
    {{VOC_WARNING, VOC_HARK, VOC_UNIT, VOC_APPRCH, -1},
     STR_HARKONNEN_APPROACHING, -1}, /* 6 */
    {{VOC_WARNING, VOC_ATRE, VOC_UNIT, VOC_APPRCH, -1},
     STR_ATREIDES_APPROACHING, -1}, /* 7 */
    {{VOC_WARNING, VOC_ORDOS, VOC_UNIT, VOC_APPRCH, -1},
     STR_ORDOS_APPROACHING, -1}, /* 8 */
    {{VOC_WARNING, VOC_FREMEN, VOC_UNIT, VOC_APPRCH, -1},
     STR_FREMEN_APPROACHING, -1}, /* 9 */
    {{VOC_WARNING, VOC_SARD, VOC_APPRCH, -1, -1},
     STR_SARDAUKAR_APPROACHING, -1}, /* 10 */
    {{VOC_WARNING, VOC_FILLER, VOC_UNIT, VOC_APPRCH, -1},
     STR_MERCENARY_APPROACHING, -1}, /* 11 */
    {{VOC_WARNING, VOC_SABOT, VOC_APPRCH, -1, -1},
     STR_SABOTEUR_APPROACHING, -1}, /* 12 */
    {{VOC_ENEMY, VOC_UNIT, VOC_DESTROY, -1, -1}, 0, -1}, /* 13 */
    {{VOC_HARK, VOC_UNIT, VOC_DESTROY, -1, -1},
     STR_HARKONNEN_UNIT_DESTROYED, -1}, /* 14 */
    {{VOC_ATRE, VOC_UNIT, VOC_DESTROY, -1, -1},
     STR_ATREIDES_UNIT_DESTROYED, -1}, /* 15 */
    {{VOC_ORDOS, VOC_UNIT, VOC_DESTROY, -1, -1},
     STR_ORDOS_UNIT_DESTROYED, -1}, /* 16 */
    {{VOC_FREMEN, VOC_UNIT, VOC_DESTROY, -1, -1},
     STR_FREMEN_UNIT_DESTROYED, -1}, /* 17 */
    {{VOC_SARD, VOC_DESTROY, -1, -1, -1},
     STR_SARDAUKAR_UNIT_DESTROYED, -1}, /* 18 */
    {{VOC_FILLER, VOC_UNIT, VOC_DESTROY, -1, -1},
     STR_MERCENARY_UNIT_DESTROYED, -1}, /* 19 */
    {{VOC_SABOT, VOC_DESTROY, -1, -1, -1}, 0, -1}, /* 20 */
    {{VOC_ENEMY, VOC_STRUCT, VOC_DESTROY, -1, -1}, 0, -1}, /* 21 */
    {{VOC_HARK, VOC_STRUCT, VOC_DESTROY, -1, -1},
     STR_HARKONNEN_STRUCTURE, -1}, /* 22 */
    {{VOC_ATRE, VOC_STRUCT, VOC_DESTROY, -1, -1},
     STR_ATREIDES_STRUCTURE, -1}, /* 23 */
    {{VOC_ORDOS, VOC_STRUCT, VOC_DESTROY, -1, -1},
     STR_ORDOS_STRUCTURE_DESTROYED, -1}, /* 24 */
    {{VOC_FREMEN, VOC_STRUCT, VOC_DESTROY, -1, -1},
     STR_FREMEN_STRUCTURE_DESTROYED, -1}, /* 25 */
    {{VOC_SARD, VOC_DESTROY, -1, -1, -1},
     STR_SARDAUKAR_STRUCTURE, -1}, /* 26 */
    {{VOC_FILLER, VOC_STRUCT, VOC_DESTROY, -1, -1},
     STR_MERCENARY_STRUCTURE, -1}, /* 27 */
    {{VOC_RADAR, VOC_ON, -1, -1, -1}, 0, -1}, /* 28 */
    {{VOC_RADAR, VOC_OFF, -1, -1, -1}, 0, -1}, /* 29 */
    {{VOC_HARK, VOC_UNIT, VOC_DEPLOY, -1, -1},
     STR_HARKONNEN_UNIT_DEPLOYED, -1}, /* 30 */
    {{VOC_ATRE, VOC_UNIT, VOC_DEPLOY, -1, -1},
     STR_ATREIDES_UNIT_DEPLOYED, -1}, /* 31 */
    {{VOC_ORDOS, VOC_UNIT, VOC_DEPLOY, -1, -1},
     STR_ORDOS_UNIT_DEPLOYED, -1}, /* 32 */
    {{VOC_FREMEN, VOC_UNIT, VOC_DEPLOY, -1, -1},
     STR_FREMEN_UNIT_DEPLOYED, -1}, /* 33 */
    {{VOC_SARD, VOC_DEPLOY, -1, -1, -1},
     STR_SARDAUKAR_UNIT_DEPLOYED, -1}, /* 34 */
    {{VOC_FILLER, VOC_UNIT, VOC_DEPLOY, -1, -1},
     STR_MERCENARY_UNIT_DEPLOYED, -1}, /* 35 */
    {{VOC_BLOOM, VOC_LOCATED, -1, -1, -1}, 0, -1}, /* 36 */
    {{VOC_WARNING, VOC_WORMY, -1, -1, -1},
     STR_WORMSIGN, EFFECT_WARNING}, /* 37 */
    {{VOC_FRIGATE, VOC_ARRIVE, -1, -1, -1}, STR_FRIGATE_ARRIVED, -1}, /* 38 */
    {{VOC_WARNING, VOC_MISSILE, VOC_APPRCH, -1, -1},
     STR_MISSILE_APPROACHING, -1}, /* 39 */
    {{VOC_WIN, -1, -1, -1, -1}, 0, -1}, /* 40 */
    {{VOC_LOSE, -1, -1, -1, -1}, 0, -1}, /* 41 */
    {{VOC_MISSILE, VOC_LAUNCH, -1, -1, -1}, 0, -1}, /* 42 */
    {{VOC_ONE, -1, -1, -1, -1}, 0, EFFECT_COUNTDOWN}, /* 43 */
    {{VOC_TWO, -1, -1, -1, -1}, 0, EFFECT_COUNTDOWN}, /* 44 */
    {{VOC_THREE, -1, -1, -1, -1}, 0, EFFECT_COUNTDOWN}, /* 45 */
    {{VOC_FOUR, -1, -1, -1, -1}, 0, EFFECT_COUNTDOWN}, /* 46 */
    {{VOC_FIVE, -1, -1, -1, -1}, 0, EFFECT_COUNTDOWN}, /* 47 */
    {{VOC_ATTACK, -1, -1, -1, -1},
     STR_BASE_IS_UNDER_ATTACK, EFFECT_WARNING}, /* 48 */
    {{VOC_HARK, VOC_UNIT, VOC_LAUNCH, -1, -1},
     STR_HARKONNEN_UNIT_LAUNCHED, -1}, /* 49 */
    {{VOC_ATRE, VOC_UNIT, VOC_LAUNCH, -1, -1},
     STR_ATREIDES_UNIT_LAUNCHED, -1}, /* 50 */
    {{VOC_ORDOS, VOC_UNIT, VOC_LAUNCH, -1, -1},
     STR_ORDOS_UNIT_LAUNCHED, -1}, /* 51 */
    {{VOC_FREMEN, VOC_UNIT, VOC_LAUNCH, -1, -1},
     STR_FREMEN_UNIT_LAUNCHED, -1}, /* 52 */
    {{VOC_SARD, VOC_UNIT, VOC_LAUNCH, -1, -1},
     STR_SARDAUKAR_UNIT_LAUNCHED, -1}, /* 53 */
    {{VOC_FILLER, VOC_UNIT, VOC_LAUNCH, -1, -1},
     STR_MERCENARY_UNIT_LAUNCHED, -1}, /* 54 */
    {{VOC_HARK, VOC_VEHICLE, VOC_REPAIR, -1, -1},
     STR_HARKONNEN_VEHICLE_REPAIRED, -1}, /* 55 */
    {{VOC_ATRE, VOC_VEHICLE, VOC_REPAIR, -1, -1},
     STR_ATREIDES_VEHICLE_REPAIRED, -1}, /* 56 */
    {{VOC_ORDOS, VOC_VEHICLE, VOC_REPAIR, -1, -1},
     STR_ORDOS_VEHICLE_REPAIRED, -1}, /* 57 */
    {{VOC_FREMEN, VOC_VEHICLE, VOC_REPAIR, -1, -1},
     STR_FREMEN_VEHICLE_REPAIRED, -1}, /* 58 */
    {{VOC_SARD, VOC_VEHICLE, VOC_REPAIR, -1, -1},
     STR_SARDAUKAR_VEHICLE_REPAIRED, -1}, /* 59 */
    {{VOC_FILLER, VOC_VEHICLE, VOC_REPAIR, -1, -1},
     STR_MERCENARY_VEHICLE_REPAIRED, -1}, /* 60 */
    {{VOC_NEXT, VOC_NEXT2, -1, -1, -1}, 0, -1}, /* 61 */
    {{VOC_HARK, -1, -1, -1, -1}, 0, -1}, /* 62 */
    {{VOC_ATRE, -1, -1, -1, -1}, 0, -1}, /* 63 */
    {{VOC_ORDOS, -1, -1, -1, -1}, 0, -1}, /* 64 */
    {{VOC_FREMEN, -1, -1, -1, -1}, 0, -1}, /* 65 */
    {{VOC_SARD, -1, -1, -1, -1}, 0, -1}, /* 66 */
    {{VOC_FILLER, -1, -1, -1, -1}, 0, -1}, /* 67 */
    {{VOC_HARK, VOC_HARVEST, VOC_DEPLOY, -1, -1},
     STR_HARKONNEN_HARVESTER, -1}, /* 68 */
    {{VOC_ATRE, VOC_HARVEST, VOC_DEPLOY, -1, -1},
     STR_ATREIDES_HARVESTER_DEPLOYED, -1}, /* 69 */
    {{VOC_ORDOS, VOC_HARVEST, VOC_DEPLOY, -1, -1},
     STR_ORDOS_HARVESTER_DEPLOYED, -1}, /* 70 */
    {{VOC_FREMEN, VOC_HARVEST, VOC_DEPLOY, -1, -1},
     STR_FREMEN_HARVESTER_DEPLOYED, -1}, /* 71 */
    {{VOC_SARD, VOC_HARVEST, VOC_DEPLOY, -1, -1},
     STR_SARDAUKAR_HARVESTER, -1}, /* 72 */
    {{VOC_FILLER, VOC_HARVEST, VOC_DEPLOY, -1, -1},
     STR_MERCENARY_HARVESTER, -1}, /* 73 */
    {{-1, -1, -1, -1, -1}, 1, -1}, /* 74 */
    {{VOC_DUNE, -1, -1, -1, -1}, 0, -1}, /* 75 */
    {{VOC_BLDING, VOC_DYNASTY, -1, -1, -1}, 1, -1}, /* 76 */
    {{VOC_PLANET, VOC_KNOWN, -1, -1, -1}, 0, -1}, /* 77 */
    {{VOC_SANDLAND, -1, -1, -1, -1}, 0, -1}, /* 78 */
    {{VOC_HOME, VOC_SPICE, VOC_MELANGE, -1, -1}, 0, -1}, /* 79 */
    {{VOC_SPICE2, VOC_CONTROLS, VOC_EMPIRE, -1, -1}, 0, -1}, /* 80 */
    {{VOC_WHOEVER, VOC_CONTROL2, VOC_CONTROL3, -1, -1}, 0, -1}, /* 81 */
    {{VOC_KING, VOC_PROPOSED, VOC_EACHHOME, -1, -1}, 0, -1}, /* 82 */
    {{VOC_EHOUSE, VOC_EPRODUCE, VOC_EMOST, VOC_ECONTROL, -1}, 0, -1}, /* 83 */
    {{VOC_ENOSET, VOC_ETERRIT, VOC_EANDNO, VOC_ERULES, -1}, 0, -1}, /* 84 */
    {{VOC_EANDNO, VOC_ERULES, -1, -1, -1}, 0, -1}, /* 85 */
    {{VOC_VAST, VOC_ARRIVED, -1, -1, -1}, 0, -1}, /* 86 */
    {{VOC_ANDNOW, VOC_3HOUSES, VOC_CONTROL4, VOC_OFDUNE, -1}, 1, -1}, /* 87 */
    {{VOC_NOBLE, -1, -1, -1, -1}, 0, -1}, /* 88 */
    {{VOC_INSID, VOC_ORD, -1, -1, -1}, 0, -1}, /* 89 */
    {{VOC_EVIL, VOC_HARK_2, -1, -1, -1}, 0, -1}, /* 90 */
    {{VOC_HOUSE2, VOC_PREVAIL, -1, -1, -1}, 0, -1}, /* 91 */
    {{VOC_YOUR, VOC_BATTLE, VOC_BEGINS, -1, -1}, 1, -1}, /* 92 */
    {{VOC_NOW, -1, -1, -1, -1}, 1, -1} /* 93 */
};

/* [DS:07C8] The sample files and their priorities. */
struct audio_voice_file audio_voice_files[VOICE_FILES] = {
    {"+VSCREAM1.VOC", 11},      {"+EXSAND.VOC", 10},        /*   0 */
    {"+ROCKET.VOC", 11},        {"+BUTTON.VOC", 10},        /*   2 */
    {"+VSCREAM5.VOC", 11},      {"+CRUMBLE.VOC", 15},       /*   4 */
    {"+EXSMALL.VOC", 9},        {"+EXMED.VOC", 10},         /*   6 */
    {"+EXLARGE.VOC", 14},       {"+EXCANNON.VOC", 11},      /*   8 */
    {"+GUNMULTI.VOC", 9},       {"+GUN.VOC", 10},           /*  10 */
    {"+EXGAS.VOC", 10},         {"+EXDUD.VOC", 10},         /*  12 */
    {"+VSCREAM2.VOC", 11},      {"+VSCREAM3.VOC", 11},      /*  14 */
    {"+VSCREAM4.VOC", 11},      {"+AFFIRM.VOC", 15},        /*  16 */
    {"+REPORT1.VOC", 15},       {"+REPORT2.VOC", 15},       /*  18 */
    {"+REPORT3.VOC", 15},       {"+OVEROUT.VOC", 15},       /*  20 */
    {"+MOVEOUT.VOC", 15},       {"+OK.VOC", 15},            /*  22 */
    {"?POPPA.VOC", 15},         {"?SANDBUG.VOC", 15},       /*  24 */
    {"+STATICP.VOC", 10},       {"+WORMET3P.VOC", 16},      /*  26 */
    {"+MISLTINP.VOC", 10},      {"+SQUISH2.VOC", 12},       /*  28 */
    {"%cENEMY.VOC", 20},        {"%cHARK.VOC", 20},         /*  30 */
    {"%cATRE.VOC", 20},         {"%cORDOS.VOC", 20},        /*  32 */
    {"%cFREMEN.VOC", 20},       {"%cSARD.VOC", 20},         /*  34 */
    {"FILLER.VOC", 20},         {"%cUNIT.VOC", 20},         /*  36 */
    {"%cSTRUCT.VOC", 20},       {"%cONE.VOC", 19},          /*  38 */
    {"%cTWO.VOC", 19},          {"%cTHREE.VOC", 19},        /*  40 */
    {"%cFOUR.VOC", 19},         {"%cFIVE.VOC", 19},         /*  42 */
    {"%cCONST.VOC", 20},        {"%cRADAR.VOC", 20},        /*  44 */
    {"%cOFF.VOC", 20},          {"%cON.VOC", 20},           /*  46 */
    {"%cFRIGATE.VOC", 20},      {"?%cARRIVE.VOC", 20},      /*  48 */
    {"%cWARNING.VOC", 20},      {"%cSABOT.VOC", 20},        /*  50 */
    {"%cMISSILE.VOC", 20},      {"%cBLOOM.VOC", 20},        /*  52 */
    {"%cDESTROY.VOC", 20},      {"%cDEPLOY.VOC", 20},       /*  54 */
    {"%cAPPRCH.VOC", 20},       {"%cLOCATED.VOC", 20},      /*  56 */
    {"%cNORTH.VOC", 20},        {"%cEAST.VOC", 20},         /*  58 */
    {"%cSOUTH.VOC", 20},        {"%cWEST.VOC", 20},         /*  60 */
    {"?%cWIN.VOC", 20},         {"?%cLOSE.VOC", 20},        /*  62 */
    {"%cLAUNCH.VOC", 20},       {"%cATTACK.VOC", 20},       /*  64 */
    {"%cVEHICLE.VOC", 20},      {"%cREPAIR.VOC", 20},       /*  66 */
    {"%cHARVEST.VOC", 20},      {"%cWORMY.VOC", 20},        /*  68 */
    {"%cCAPTURE.VOC", 20},      {"%cNEXT.VOC", 20},         /*  70 */
    {"%cNEXT2.VOC", 20},        {"/BLASTER.VOC", 10},       /*  72 */
    {"/GLASS6.VOC", 10},        {"/LIZARD1.VOC", 10},       /*  74 */
    {"/FLESH.VOC", 10},         {"/CLICK.VOC", 10},         /*  76 */
    {"-3HOUSES.VOC", 12},       {"-ANDNOW.VOC", 12},        /*  78 */
    {"-ARRIVED.VOC", 12},       {"-BATTLE.VOC", 12},        /*  80 */
    {"-BEGINS.VOC", 12},        {"-BLDING.VOC", 12},        /*  82 */
    {"-CONTROL2.VOC", 12},      {"-CONTROL3.VOC", 12},      /*  84 */
    {"-CONTROL4.VOC", 12},      {"-CONTROLS.VOC", 12},      /*  86 */
    {"-DUNE.VOC", 12},          {"-DYNASTY.VOC", 12},       /*  88 */
    {"-EACHHOME.VOC", 12},      {"-EANDNO.VOC", 12},        /*  90 */
    {"-ECONTROL.VOC", 12},      {"-EHOUSE.VOC", 12},        /*  92 */
    {"-EMPIRE.VOC", 12},        {"-EPRODUCE.VOC", 12},      /*  94 */
    {"-ERULES.VOC", 12},        {"-ETERRIT.VOC", 12},       /*  96 */
    {"-EMOST.VOC", 12},         {"-ENOSET.VOC", 12},        /*  98 */
    {"-EVIL.VOC", 12},          {"-HARK.VOC", 12},          /* 100 */
    {"-HOME.VOC", 12},          {"-HOUSE2.VOC", 12},        /* 102 */
    {"-INSID.VOC", 12},         {"-KING.VOC", 12},          /* 104 */
    {"-KNOWN.VOC", 12},         {"-MELANGE.VOC", 12},       /* 106 */
    {"-NOBLE.VOC", 12},         {"?NOW.VOC", 12},           /* 108 */
    {"-OFDUNE.VOC", 12},        {"-ORD.VOC", 12},           /* 110 */
    {"-PLANET.VOC", 12},        {"-PREVAIL.VOC", 12},       /* 112 */
    {"-PROPOSED.VOC", 12},      {"-SANDLAND.VOC", 12},      /* 114 */
    {"-SPICE.VOC", 12},         {"-SPICE2.VOC", 12},        /* 116 */
    {"-VAST.VOC", 12},          {"-WHOEVER.VOC", 12},       /* 118 */
    {"?YOUR.VOC", 12},          {"?FILLER.VOC", 12},        /* 120 */
    {"-DROPEQ2P.VOC", 10},      {"/EXTINY.VOC", 10},        /* 122 */
    {"-WIND2BP.VOC", 10},       {"-BRAKES2P.VOC", 11},      /* 124 */
    {"-GUNSHOT.VOC", 10},       {"-GLASS.VOC", 11},         /* 126 */
    {"-MISSLE8.VOC", 10},       {"-CLANK.VOC", 10},         /* 128 */
    {"-BLOWUP1.VOC", 10},       {"-BLOWUP2.VOC", 11}        /* 130 */
};

/* A piece of music, 6 bytes. */
struct audio_sequence_entry {
    const char far *bank_name;
    unsigned int track;     /* +04 its number in the file */
};
extern struct audio_sequence_entry audio_sequence_entries[];

/* [DS:0AE0] The music by number (MUSIC_, sound.h). The name of a file
 * gets its suffix from the sound driver. */
struct audio_sequence_entry audio_sequence_entries[MUSIC_TRACKS] = {
    {0, 0},          {"dune1", 2},    {"dune1", 3},     /*  0 */
    {"dune1", 4},    {"dune1", 5},    {"dune17", 4},    /*  3 */
    {"dune8", 3},    {"dune8", 2},    {"dune1", 6},     /*  6 */
    {"dune2", 6},    {"dune3", 6},    {"dune4", 6},     /*  9 */
    {"dune5", 6},    {"dune6", 6},    {"dune9", 4},     /* 12 */
    {"dune9", 5},    {"dune18", 6},   {"dune10", 7},    /* 15 */
    {"dune11", 7},   {"dune12", 7},   {"dune13", 7},    /* 18 */
    {"dune14", 7},   {"dune15", 7},   {"dune1", 8},     /* 21 */
    {"dune7", 2},    {"dune7", 3},    {"dune7", 4},     /* 24 */
    {"dune0", 2},    {"dune7", 6},    {"dune16", 7},    /* 27 */
    {"dune19", 4},   {"dune19", 2},   {"dune19", 3},    /* 30 */
    {"dune20", 2},   {"dune16", 8},   {"dune0", 3},     /* 33 */
    {"dune0", 4},    {"dune0", 5}                       /* 36 */
};

/* [DS:0BC4] The set of samples that is in memory: a house number or one of
 * the two VOICE_SET_ values. At the start of the program nothing is loaded
 * although this says otherwise. */
int audio_effect_owner = VOICE_SET_FINALE;
/* clang-format on */

#include "g_data.h"
#include "g_tiles.h"
#include "g_menus.h"
#include "g_sounds.h"
#include "e_data.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"

/* [3282:0000] Play an effect.
 *
 *   index     its number; a negative one is ignored
 *   position  where on the map it is heard, or 0 for full volume
 *
 * The volume falls with the distance from the corner of the view, from 255
 * there to 52 at 64 tiles or more. The effect has a sample only when that
 * is in memory and its priority is not below that of the sample that
 * plays; in any other case the sound driver plays the effect. */
void far audio_effect_play(register int index, unsigned long position)
{
    int sample;
    unsigned long size;
    void far *cached;
    register unsigned volume;
    if (index < 0 || effects_enabled == 0) return;
    volume = VOLUME_FULL;
    if (position) {
        volume = tile_distance(position_tile(position), view_origin);
        volume = volume < 64 ? volume : 64; /* tiles */
        volume = Cardinal_To_Fixed(80, volume);
        volume = Fixed_To_Cardinal(255, volume);
        volume ^= 255;
    }
    sample = audio_effect_samples[index];
    /* EXACT: the map is read again although sample has the number. */
    if (driver_selected_sample != 0 && audio_effect_samples[index] != -1 &&
        audio_voice_cached[sample] != 0 &&
        audio_voice_files[sample].priority >= audio_voice_priority) {
        audio_voice_priority = audio_voice_files[sample].priority;
        cached = audio_voice_cached[sample];
        /* Only a block of the extended memory pool knows its size. */
        if (pool_contains(cached))
            size = pool_block_size(cached);
        else
            size = audio_voice_capacity;
        memory_copy(cached, audio_voice_buffer, size);
        driver_sample_priority(audio_voice_buffer, audio_voice_priority,
                               volume);
    } else {
        driver_sequence_volume(index, volume);
    }
}

/* [3282:0156] Play a sample at full volume, unless one of a higher priority
 * plays.
 *
 *   index  a row of audio_voice_files, or -1 for none
 *
 * A sample that is neither in memory nor marked "?" is not played, and
 * none is while the effects are switched off. */
void far audio_voice_play(register int index)
{
    void far *cached;
    unsigned long size;
    if (index == -1 || effects_enabled == 0) return;
    if (audio_voice_files[index].priority < audio_voice_priority) return;
    audio_voice_priority = audio_voice_files[index].priority;
    cached = audio_voice_cached[index];
    if (cached != 0) {
        if (pool_contains(cached))
            size = pool_block_size(cached);
        else
            size = audio_voice_capacity;
        memory_copy(cached, audio_voice_buffer, size);
        driver_sample_play(audio_voice_buffer);
    } else if (audio_voice_files[index].name[0] == '?') {
        sprintf(text_buffer, audio_voice_files[index].name + 1,
                house_info[player_house].voice_letter);
        driver_sample_load(text_buffer, audio_voice_buffer,
                           audio_voice_capacity);
        driver_sample_play(audio_voice_buffer);
    }
}

/* [3282:0283] Start a piece of music.
 *
 *   index  a row of audio_sequence_entries, or -1 to change nothing
 *
 * When it is in another file than the last one, that file becomes the bank
 * of both the music and the effects. Row 0 has no file, so it stops
 * the music and releases the banks. The names are compared as pointers:
 * equal strings are one string in this file. */
void far audio_sequence_select(int index)
{
    if (index == -1 || index >= MUSIC_TRACKS) return;
    if (audio_sequence_entries[index].bank_name != audio_current_bank) {
        audio_current_bank = audio_sequence_entries[index].bank_name;
        driver_stop_b();
        driver_sample_play(0);
        driver_bank_load_b(0, 0, 0);
        driver_bank_load_a(0, 0, 0);
        driver_bank_load_b(audio_current_bank, 0, 0);
        driver_bank_load_a(audio_current_bank, 0, 0);
    }
    driver_sequence_b_play(audio_sequence_entries[index].track);
}

/* [3282:0363] Speak a message, or silence the one that is spoken.
 *
 *   index  a row of audio_voice_messages, VOICE_SILENCE or VOICE_NONE
 *
 * A message that comes while another one waits in the queue is dropped.
 * Without samples the message is an effect and a text over the map. */
void far audio_voice_request(register int index)
{
    register int i;
    switch (index) {
    case VOICE_SILENCE:
        for (i = 0; i < VOICE_QUEUE; i++)
            audio_voice_queue[i] = -1;
        driver_sample_stop();
        audio_voice_text = 0;
        if (view_text_blinks & 1) {
            view_redraw_all = 1;
            view_text_blinks = 0;
        }
        audio_voice_priority = 0;
        break;
    case VOICE_NONE: break; /* EXACT: a case of its own */
    default:
        if (driver_selected_sample == 0 || effects_enabled == 0 ||
            (ui_mode == UI_MODE_INTRO &&
             driver_selected_sample == SAMPLE_DRIVER_ALGDIG)) {
            driver_sequence_play(audio_voice_messages[index].sequence);
            audio_voice_text = text_string(audio_voice_messages[index].text);
            if (view_text_blinks & 1) view_redraw_all = 1;
            /* The text shows while the count is odd (mapview.c), so it
             * appears twice. */
            view_text_blinks = 4;
        } else {
            if (audio_voice_queue[0] == -1) {
                for (i = 0; i < VOICE_QUEUE; i++)
                    audio_voice_queue[i] =
                        audio_voice_messages[index].queue[i];
            }
            audio_voice_pump();
        }
        break;
    }
}

/* [3282:0454] Start the next sample of the message when the last one has
 * ended.
 *
 *   returns  nonzero while a sample plays or waits */
int far audio_voice_pump(void)
{
    if (effects_enabled == 0) return 0;
    /* EXACT: the nested tests; early returns give other code. */
    if (!driver_sample_active()) {
        audio_voice_priority = 0;
        if (audio_voice_queue[0] != -1) {
            audio_voice_play(audio_voice_queue[0]);
            memory_copy(audio_voice_queue + 1, audio_voice_queue,
                        sizeof(int) * (VOICE_QUEUE - 1));
            audio_voice_queue[VOICE_QUEUE - 1] = -1;
            return 1;
        } else
            return 0;
    } else
        return 1;
}

/* [3282:04AF] Change the set of samples in memory: release those that the
 * new set does not need, then load what is missing.
 *
 *   owner  a house, whose voice speaks the messages; VOICE_SET_INTRO or
 *          VOICE_SET_FINALE
 *
 * The mark in front of each file name decides (struct audio_voice_file).
 * Without a sample driver nothing is loaded.
 *
 * DEFECT: for the finale the samples with a voice letter are asked for
 * as well, and the letter is read in front of the table of the houses. */
void far audio_effect_control(register int owner)
{
    register int i;
    /* v1.07: new; v1.0 also dropped the samples without a driver. */
    if (driver_selected_sample == 0) return;
    /* Release what the new set does not need. */
    for (i = 0; i < VOICE_FILES; i++) {
        switch (audio_voice_files[i].name[0]) {
        case '%':
            if (audio_effect_owner != owner || owner == VOICE_SET_INTRO ||
                owner == VOICE_SET_FINALE) {
                driver_release(audio_voice_cached[i]);
                audio_voice_cached[i] = 0;
            }
            break;
        case '-':
            if (owner != VOICE_SET_INTRO) {
                driver_release(audio_voice_cached[i]);
                audio_voice_cached[i] = 0;
            }
            break;
        case '?':
            /* No sample of this kind is ever stored here. */
            if (owner != VOICE_SET_INTRO) audio_voice_cached[i] = 0;
            break;
        case '+':
            if (owner == VOICE_SET_INTRO || owner == VOICE_SET_FINALE) {
                driver_release(audio_voice_cached[i]);
                audio_voice_cached[i] = 0;
            }
            break;
        case '/':
            if (owner != VOICE_SET_FINALE) {
                driver_release(audio_voice_cached[i]);
                audio_voice_cached[i] = 0;
            }
            break;
        default: break; /* EXACT */
        }
    }
    if (owner == audio_effect_owner) return;
    /* Load what is missing. */
    if (driver_selected_sample != 0) {
        for (i = 0; i < VOICE_FILES; i++) {
            switch (audio_voice_files[i].name[0]) {
            case '%':
                if (audio_effect_owner != owner && owner != VOICE_SET_INTRO) {
                    sprintf(text_buffer, audio_voice_files[i].name,
                            house_info[owner].voice_letter);
                    audio_voice_cached[i] = audio_effect_load(text_buffer);
                }
                break;
            case '-':
                if (owner == VOICE_SET_INTRO && audio_voice_cached[i] == 0)
                    audio_voice_cached[i] = audio_effect_load(
                        audio_voice_files[i].name + 1);
                break;
            case '?': break; /* EXACT */
            case '+':
                if (owner != VOICE_SET_INTRO && audio_voice_cached[i] == 0)
                    audio_voice_cached[i] = audio_effect_load(
                        audio_voice_files[i].name + 1);
                break;
            case '/':
                if (owner == VOICE_SET_FINALE)
                    audio_voice_cached[i] = audio_effect_load(
                        audio_voice_files[i].name + 1);
                break;
            default:
                if (audio_voice_cached[i] == 0)
                    audio_voice_cached[i] = audio_effect_load(
                        audio_voice_files[i].name);
                break;
            }
        }
    }
    audio_effect_owner = owner;
}

/* [3282:0799] Load a sample file into a block of extended memory of its own,
 * by way of audio_voice_buffer.
 *
 *   returns  the block, or null when there is no such file or no room
 *
 * DEFECT: a file larger than the buffer is cut when it is read, but its
 * whole size is copied. */
void far *far audio_effect_load(const char far *name)
{
    unsigned long size;
    void far *buffer;
    register int handle;
    if (name == 0) return 0;
    if (!file_find(name)) return 0;
    handle = file_open(name, FILE_READ);
    size = file_size(handle);
    file_close(handle);
    size = (size + 1) & ~1UL;
    driver_sample_load(name, audio_voice_buffer, audio_voice_capacity);
    buffer = memory_allocate(size, MEMORY_EXTENDED);
    if (buffer != 0) memory_copy(audio_voice_buffer, buffer, size);
    return buffer;
}
