/* Sound: spoken messages, sound effects and music by number. */
#ifndef DUNE2_SOUND_H
#define DUNE2_SOUND_H

/* The number of voice sample files (audio_voice_files) and the length
 * of the queue of a spoken message. */
#define VOICE_FILES 132
#define VOICE_QUEUE 5

/* Arguments of audio_voice_request that are not a message number. */
#define VOICE_NONE      (-1)        /* nothing happens */
#define VOICE_SILENCE   (-2)        /* stop what is spoken, empty the
                                     * queue */

/* Arguments of audio_effect_control that are not a house: the set of
 * voice files of the introduction and of the finale. */
#define VOICE_SET_INTRO     (-1)
#define VOICE_SET_FINALE    (-2)

/* Rows of the driver tables of sounddrv.c: values of
 * driver_selected_sample and driver_selected_music. */
#define SAMPLE_DRIVER_ALGDIG    4   /* ALGDIG.ADV */
#define DRIVER_PC_SPEAKER       4   /* PCSPKR.ADV */
#define DRIVER_TANDY            5
#define DRIVER_MT32             6   /* MT32MPU.ADV */

#define VOLUME_FULL 255

/* VOC_: the sample files, rows of audio_voice_files (audio.c), which is
 * what audio_voice_play takes and what the queue of a message and
 * audio_effect_samples hold. The name is that of the file without its
 * mark, %c and extension; the second file of a name gets _2 (the
 * --check of the text table tool compares the list with audio.c).
 * The marks are explained at struct audio_voice_file. */
#define VOC_VSCREAM1                      0 /* "+VSCREAM1.VOC" */
#define VOC_EXSAND                        1 /* "+EXSAND.VOC" */
#define VOC_ROCKET                        2 /* "+ROCKET.VOC" */
#define VOC_BUTTON                        3 /* "+BUTTON.VOC" */
#define VOC_VSCREAM5                      4 /* "+VSCREAM5.VOC" */
#define VOC_CRUMBLE                       5 /* "+CRUMBLE.VOC" */
#define VOC_EXSMALL                       6 /* "+EXSMALL.VOC" */
#define VOC_EXMED                         7 /* "+EXMED.VOC" */
#define VOC_EXLARGE                       8 /* "+EXLARGE.VOC" */
#define VOC_EXCANNON                      9 /* "+EXCANNON.VOC" */
#define VOC_GUNMULTI                     10 /* "+GUNMULTI.VOC" */
#define VOC_GUN                          11 /* "+GUN.VOC" */
#define VOC_EXGAS                        12 /* "+EXGAS.VOC" */
#define VOC_EXDUD                        13 /* "+EXDUD.VOC" */
#define VOC_VSCREAM2                     14 /* "+VSCREAM2.VOC" */
#define VOC_VSCREAM3                     15 /* "+VSCREAM3.VOC" */
#define VOC_VSCREAM4                     16 /* "+VSCREAM4.VOC" */
#define VOC_AFFIRM                       17 /* "+AFFIRM.VOC" */
#define VOC_REPORT1                      18 /* "+REPORT1.VOC" */
#define VOC_REPORT2                      19 /* "+REPORT2.VOC" */
#define VOC_REPORT3                      20 /* "+REPORT3.VOC" */
#define VOC_OVEROUT                      21 /* "+OVEROUT.VOC" */
#define VOC_MOVEOUT                      22 /* "+MOVEOUT.VOC" */
#define VOC_OK                           23 /* "+OK.VOC" */
#define VOC_POPPA                        24 /* "?POPPA.VOC" */
#define VOC_SANDBUG                      25 /* "?SANDBUG.VOC" */
#define VOC_STATICP                      26 /* "+STATICP.VOC" */
#define VOC_WORMET3P                     27 /* "+WORMET3P.VOC" */
#define VOC_MISLTINP                     28 /* "+MISLTINP.VOC" */
#define VOC_SQUISH2                      29 /* "+SQUISH2.VOC" */
#define VOC_ENEMY                        30 /* "%cENEMY.VOC" */
#define VOC_HARK                         31 /* "%cHARK.VOC" */
#define VOC_ATRE                         32 /* "%cATRE.VOC" */
#define VOC_ORDOS                        33 /* "%cORDOS.VOC" */
#define VOC_FREMEN                       34 /* "%cFREMEN.VOC" */
#define VOC_SARD                         35 /* "%cSARD.VOC" */
#define VOC_FILLER                       36 /* "FILLER.VOC" */
#define VOC_UNIT                         37 /* "%cUNIT.VOC" */
#define VOC_STRUCT                       38 /* "%cSTRUCT.VOC" */
#define VOC_ONE                          39 /* "%cONE.VOC" */
#define VOC_TWO                          40 /* "%cTWO.VOC" */
#define VOC_THREE                        41 /* "%cTHREE.VOC" */
#define VOC_FOUR                         42 /* "%cFOUR.VOC" */
#define VOC_FIVE                         43 /* "%cFIVE.VOC" */
#define VOC_CONST                        44 /* "%cCONST.VOC" */
#define VOC_RADAR                        45 /* "%cRADAR.VOC" */
#define VOC_OFF                          46 /* "%cOFF.VOC" */
#define VOC_ON                           47 /* "%cON.VOC" */
#define VOC_FRIGATE                      48 /* "%cFRIGATE.VOC" */
#define VOC_ARRIVE                       49 /* "?%cARRIVE.VOC" */
#define VOC_WARNING                      50 /* "%cWARNING.VOC" */
#define VOC_SABOT                        51 /* "%cSABOT.VOC" */
#define VOC_MISSILE                      52 /* "%cMISSILE.VOC" */
#define VOC_BLOOM                        53 /* "%cBLOOM.VOC" */
#define VOC_DESTROY                      54 /* "%cDESTROY.VOC" */
#define VOC_DEPLOY                       55 /* "%cDEPLOY.VOC" */
#define VOC_APPRCH                       56 /* "%cAPPRCH.VOC" */
#define VOC_LOCATED                      57 /* "%cLOCATED.VOC" */
#define VOC_NORTH                        58 /* "%cNORTH.VOC" */
#define VOC_EAST                         59 /* "%cEAST.VOC" */
#define VOC_SOUTH                        60 /* "%cSOUTH.VOC" */
#define VOC_WEST                         61 /* "%cWEST.VOC" */
#define VOC_WIN                          62 /* "?%cWIN.VOC" */
#define VOC_LOSE                         63 /* "?%cLOSE.VOC" */
#define VOC_LAUNCH                       64 /* "%cLAUNCH.VOC" */
#define VOC_ATTACK                       65 /* "%cATTACK.VOC" */
#define VOC_VEHICLE                      66 /* "%cVEHICLE.VOC" */
#define VOC_REPAIR                       67 /* "%cREPAIR.VOC" */
#define VOC_HARVEST                      68 /* "%cHARVEST.VOC" */
#define VOC_WORMY                        69 /* "%cWORMY.VOC" */
#define VOC_CAPTURE                      70 /* "%cCAPTURE.VOC" */
#define VOC_NEXT                         71 /* "%cNEXT.VOC" */
#define VOC_NEXT2                        72 /* "%cNEXT2.VOC" */
#define VOC_BLASTER                      73 /* "/BLASTER.VOC" */
#define VOC_GLASS6                       74 /* "/GLASS6.VOC" */
#define VOC_LIZARD1                      75 /* "/LIZARD1.VOC" */
#define VOC_FLESH                        76 /* "/FLESH.VOC" */
#define VOC_CLICK                        77 /* "/CLICK.VOC" */
#define VOC_3HOUSES                      78 /* "-3HOUSES.VOC" */
#define VOC_ANDNOW                       79 /* "-ANDNOW.VOC" */
#define VOC_ARRIVED                      80 /* "-ARRIVED.VOC" */
#define VOC_BATTLE                       81 /* "-BATTLE.VOC" */
#define VOC_BEGINS                       82 /* "-BEGINS.VOC" */
#define VOC_BLDING                       83 /* "-BLDING.VOC" */
#define VOC_CONTROL2                     84 /* "-CONTROL2.VOC" */
#define VOC_CONTROL3                     85 /* "-CONTROL3.VOC" */
#define VOC_CONTROL4                     86 /* "-CONTROL4.VOC" */
#define VOC_CONTROLS                     87 /* "-CONTROLS.VOC" */
#define VOC_DUNE                         88 /* "-DUNE.VOC" */
#define VOC_DYNASTY                      89 /* "-DYNASTY.VOC" */
#define VOC_EACHHOME                     90 /* "-EACHHOME.VOC" */
#define VOC_EANDNO                       91 /* "-EANDNO.VOC" */
#define VOC_ECONTROL                     92 /* "-ECONTROL.VOC" */
#define VOC_EHOUSE                       93 /* "-EHOUSE.VOC" */
#define VOC_EMPIRE                       94 /* "-EMPIRE.VOC" */
#define VOC_EPRODUCE                     95 /* "-EPRODUCE.VOC" */
#define VOC_ERULES                       96 /* "-ERULES.VOC" */
#define VOC_ETERRIT                      97 /* "-ETERRIT.VOC" */
#define VOC_EMOST                        98 /* "-EMOST.VOC" */
#define VOC_ENOSET                       99 /* "-ENOSET.VOC" */
#define VOC_EVIL                        100 /* "-EVIL.VOC" */
#define VOC_HARK_2                      101 /* "-HARK.VOC" */
#define VOC_HOME                        102 /* "-HOME.VOC" */
#define VOC_HOUSE2                      103 /* "-HOUSE2.VOC" */
#define VOC_INSID                       104 /* "-INSID.VOC" */
#define VOC_KING                        105 /* "-KING.VOC" */
#define VOC_KNOWN                       106 /* "-KNOWN.VOC" */
#define VOC_MELANGE                     107 /* "-MELANGE.VOC" */
#define VOC_NOBLE                       108 /* "-NOBLE.VOC" */
#define VOC_NOW                         109 /* "?NOW.VOC" */
#define VOC_OFDUNE                      110 /* "-OFDUNE.VOC" */
#define VOC_ORD                         111 /* "-ORD.VOC" */
#define VOC_PLANET                      112 /* "-PLANET.VOC" */
#define VOC_PREVAIL                     113 /* "-PREVAIL.VOC" */
#define VOC_PROPOSED                    114 /* "-PROPOSED.VOC" */
#define VOC_SANDLAND                    115 /* "-SANDLAND.VOC" */
#define VOC_SPICE                       116 /* "-SPICE.VOC" */
#define VOC_SPICE2                      117 /* "-SPICE2.VOC" */
#define VOC_VAST                        118 /* "-VAST.VOC" */
#define VOC_WHOEVER                     119 /* "-WHOEVER.VOC" */
#define VOC_YOUR                        120 /* "?YOUR.VOC" */
#define VOC_FILLER_2                    121 /* "?FILLER.VOC" */
#define VOC_DROPEQ2P                    122 /* "-DROPEQ2P.VOC" */
#define VOC_EXTINY                      123 /* "/EXTINY.VOC" */
#define VOC_WIND2BP                     124 /* "-WIND2BP.VOC" */
#define VOC_BRAKES2P                    125 /* "-BRAKES2P.VOC" */
#define VOC_GUNSHOT                     126 /* "-GUNSHOT.VOC" */
#define VOC_GLASS                       127 /* "-GLASS.VOC" */
#define VOC_MISSLE8                     128 /* "-MISSLE8.VOC" */
#define VOC_CLANK                       129 /* "-CLANK.VOC" */
#define VOC_BLOWUP1                     130 /* "-BLOWUP1.VOC" */
#define VOC_BLOWUP2                     131 /* "-BLOWUP2.VOC" */

/* VOICE_: the spoken messages, rows of audio_voice_messages (audio.c),
 * which is what audio_voice_request takes. The name is made of the
 * names of the samples of the message, by the three rules of text.h.
 * Messages 74 to 93 are those of the introduction: caption n of
 * titles.c is spoken with message VOICE_INTRO_FIRST + n, and message
 * 74 itself has no samples. Runs that the code reaches by adding a
 * house (in the order of HOUSE_HARKONNEN and the others; FILLER is the
 * sample of the Mercenaries): 6..11, 14..19, 30..35, 49..54, 55..60,
 * 62..67 and 68..73. Of 22..27 only the first three are asked for, by a
 * switch (structure_damage).
 * By hand: VOICE_ENEMY_UNIT_APPRCH_NORTH, VOICE_ENEMY_UNIT_APPRCH_EAST,
 * VOICE_ENEMY_UNIT_APPRCH_SOUTH, VOICE_ENEMY_UNIT_APPRCH_WEST,
 * VOICE_INTRO_FIRST */
#define VOICE_CONST                       0 /* "CONST" */
#define VOICE_WARNING_ENEMY_UNIT_APPRCH   1 /* "WARNING ENEMY UNIT APPRCH" */
#define VOICE_ENEMY_UNIT_APPRCH_NORTH     2
    /* "WARNING ENEMY UNIT APPRCH NORTH" */
#define VOICE_ENEMY_UNIT_APPRCH_EAST      3
    /* "WARNING ENEMY UNIT APPRCH EAST" */
#define VOICE_ENEMY_UNIT_APPRCH_SOUTH     4
    /* "WARNING ENEMY UNIT APPRCH SOUTH" */
#define VOICE_ENEMY_UNIT_APPRCH_WEST      5
    /* "WARNING ENEMY UNIT APPRCH WEST" */
#define VOICE_WARNING_HARK_UNIT_APPRCH    6 /* "WARNING HARK UNIT APPRCH" */
#define VOICE_WARNING_ATRE_UNIT_APPRCH    7 /* "WARNING ATRE UNIT APPRCH" */
#define VOICE_WARNING_ORDOS_UNIT_APPRCH   8 /* "WARNING ORDOS UNIT APPRCH" */
#define VOICE_WARNING_FREMEN_UNIT         9 /* "WARNING FREMEN UNIT APPRCH" */
#define VOICE_WARNING_SARD_APPRCH        10 /* "WARNING SARD APPRCH" */
#define VOICE_WARNING_FILLER_UNIT        11 /* "WARNING FILLER UNIT APPRCH" */
#define VOICE_WARNING_SABOT_APPRCH       12 /* "WARNING SABOT APPRCH" */
#define VOICE_ENEMY_UNIT_DESTROY         13 /* "ENEMY UNIT DESTROY" */
#define VOICE_HARK_UNIT_DESTROY          14 /* "HARK UNIT DESTROY" */
#define VOICE_ATRE_UNIT_DESTROY          15 /* "ATRE UNIT DESTROY" */
#define VOICE_ORDOS_UNIT_DESTROY         16 /* "ORDOS UNIT DESTROY" */
#define VOICE_FREMEN_UNIT_DESTROY        17 /* "FREMEN UNIT DESTROY" */
#define VOICE_SARD_DESTROY               18 /* "SARD DESTROY" */
#define VOICE_FILLER_UNIT_DESTROY        19 /* "FILLER UNIT DESTROY" */
#define VOICE_SABOT_DESTROY              20 /* "SABOT DESTROY" */
#define VOICE_ENEMY_STRUCT_DESTROY       21 /* "ENEMY STRUCT DESTROY" */
#define VOICE_HARK_STRUCT_DESTROY        22 /* "HARK STRUCT DESTROY" */
#define VOICE_ATRE_STRUCT_DESTROY        23 /* "ATRE STRUCT DESTROY" */
#define VOICE_ORDOS_STRUCT_DESTROY       24 /* "ORDOS STRUCT DESTROY" */
#define VOICE_FREMEN_STRUCT_DESTROY      25 /* "FREMEN STRUCT DESTROY" */
#define VOICE_SARD_DESTROY_2             26 /* "SARD DESTROY" */
#define VOICE_FILLER_STRUCT_DESTROY      27 /* "FILLER STRUCT DESTROY" */
#define VOICE_RADAR_ON                   28 /* "RADAR ON" */
#define VOICE_RADAR_OFF                  29 /* "RADAR OFF" */
#define VOICE_HARK_UNIT_DEPLOY           30 /* "HARK UNIT DEPLOY" */
#define VOICE_ATRE_UNIT_DEPLOY           31 /* "ATRE UNIT DEPLOY" */
#define VOICE_ORDOS_UNIT_DEPLOY          32 /* "ORDOS UNIT DEPLOY" */
#define VOICE_FREMEN_UNIT_DEPLOY         33 /* "FREMEN UNIT DEPLOY" */
#define VOICE_SARD_DEPLOY                34 /* "SARD DEPLOY" */
#define VOICE_FILLER_UNIT_DEPLOY         35 /* "FILLER UNIT DEPLOY" */
#define VOICE_BLOOM_LOCATED              36 /* "BLOOM LOCATED" */
#define VOICE_WARNING_WORMY              37 /* "WARNING WORMY" */
#define VOICE_FRIGATE_ARRIVE             38 /* "FRIGATE ARRIVE" */
#define VOICE_WARNING_MISSILE_APPRCH     39 /* "WARNING MISSILE APPRCH" */
#define VOICE_WIN                        40 /* "WIN" */
#define VOICE_LOSE                       41 /* "LOSE" */
#define VOICE_MISSILE_LAUNCH             42 /* "MISSILE LAUNCH" */
#define VOICE_ONE                        43 /* "ONE" */
#define VOICE_TWO                        44 /* "TWO" */
#define VOICE_THREE                      45 /* "THREE" */
#define VOICE_FOUR                       46 /* "FOUR" */
#define VOICE_FIVE                       47 /* "FIVE" */
#define VOICE_ATTACK                     48 /* "ATTACK" */
#define VOICE_HARK_UNIT_LAUNCH           49 /* "HARK UNIT LAUNCH" */
#define VOICE_ATRE_UNIT_LAUNCH           50 /* "ATRE UNIT LAUNCH" */
#define VOICE_ORDOS_UNIT_LAUNCH          51 /* "ORDOS UNIT LAUNCH" */
#define VOICE_FREMEN_UNIT_LAUNCH         52 /* "FREMEN UNIT LAUNCH" */
#define VOICE_SARD_UNIT_LAUNCH           53 /* "SARD UNIT LAUNCH" */
#define VOICE_FILLER_UNIT_LAUNCH         54 /* "FILLER UNIT LAUNCH" */
#define VOICE_HARK_VEHICLE_REPAIR        55 /* "HARK VEHICLE REPAIR" */
#define VOICE_ATRE_VEHICLE_REPAIR        56 /* "ATRE VEHICLE REPAIR" */
#define VOICE_ORDOS_VEHICLE_REPAIR       57 /* "ORDOS VEHICLE REPAIR" */
#define VOICE_FREMEN_VEHICLE_REPAIR      58 /* "FREMEN VEHICLE REPAIR" */
#define VOICE_SARD_VEHICLE_REPAIR        59 /* "SARD VEHICLE REPAIR" */
#define VOICE_FILLER_VEHICLE_REPAIR      60 /* "FILLER VEHICLE REPAIR" */
#define VOICE_NEXT_NEXT2                 61 /* "NEXT NEXT2" */
#define VOICE_HARK                       62 /* "HARK" */
#define VOICE_ATRE                       63 /* "ATRE" */
#define VOICE_ORDOS                      64 /* "ORDOS" */
#define VOICE_FREMEN                     65 /* "FREMEN" */
#define VOICE_SARD                       66 /* "SARD" */
#define VOICE_FILLER                     67 /* "FILLER" */
#define VOICE_HARK_HARVEST_DEPLOY        68 /* "HARK HARVEST DEPLOY" */
#define VOICE_ATRE_HARVEST_DEPLOY        69 /* "ATRE HARVEST DEPLOY" */
#define VOICE_ORDOS_HARVEST_DEPLOY       70 /* "ORDOS HARVEST DEPLOY" */
#define VOICE_FREMEN_HARVEST_DEPLOY      71 /* "FREMEN HARVEST DEPLOY" */
#define VOICE_SARD_HARVEST_DEPLOY        72 /* "SARD HARVEST DEPLOY" */
#define VOICE_FILLER_HARVEST_DEPLOY      73 /* "FILLER HARVEST DEPLOY" */
#define VOICE_INTRO_FIRST                74 /* "" */
#define VOICE_DUNE                       75 /* "DUNE" */
#define VOICE_BLDING_DYNASTY             76 /* "BLDING DYNASTY" */
#define VOICE_PLANET_KNOWN               77 /* "PLANET KNOWN" */
#define VOICE_SANDLAND                   78 /* "SANDLAND" */
#define VOICE_HOME_SPICE_MELANGE         79 /* "HOME SPICE MELANGE" */
#define VOICE_SPICE2_CONTROLS_EMPIRE     80 /* "SPICE2 CONTROLS EMPIRE" */
#define VOICE_WHOEVER_CONTROL2_CONTROL3  81 /* "WHOEVER CONTROL2 CONTROL3" */
#define VOICE_KING_PROPOSED_EACHHOME     82 /* "KING PROPOSED EACHHOME" */
#define VOICE_EHOUSE_EPRODUCE_EMOST      83
    /* "EHOUSE EPRODUCE EMOST ECONTROL" */
#define VOICE_ENOSET_ETERRIT_EANDNO      84
    /* "ENOSET ETERRIT EANDNO ERULES" */
#define VOICE_EANDNO_ERULES              85 /* "EANDNO ERULES" */
#define VOICE_VAST_ARRIVED               86 /* "VAST ARRIVED" */
#define VOICE_ANDNOW_3HOUSES_CONTROL4    87
    /* "ANDNOW 3HOUSES CONTROL4 OFDUNE" */
#define VOICE_NOBLE                      88 /* "NOBLE" */
#define VOICE_INSID_ORD                  89 /* "INSID ORD" */
#define VOICE_EVIL_HARK                  90 /* "EVIL HARK" */
#define VOICE_HOUSE2_PREVAIL             91 /* "HOUSE2 PREVAIL" */
#define VOICE_YOUR_BATTLE_BEGINS         92 /* "YOUR BATTLE BEGINS" */
#define VOICE_NOW                        93 /* "NOW" */

/* The two sequences of a bank that are not sounds: driver_stop_a and _b
 * start the first on a callable driver, driver_fade_a and _b the second
 * (sounddrv.c); help_run (uimode.c) starts the second by its number. */
#define SEQUENCE_STOP 0
#define SEQUENCE_FADE 1

/* EFFECT_: the sound effects, which is what audio_effect_play,
 * driver_sequence_play and driver_sequence_volume take and what
 * UnitType.fire_sound, VoiceMessage.sequence, SequenceSound.id and the
 * SOUND commands of the explosion and tile animation streams hold. The
 * number is that of a sequence in the bank of the sound driver, 20 to
 * 119 (below 20 are the music and the two sequences above);
 * audio_effect_samples (audio.c) gives 39 of the numbers a sample too.
 * No file names an effect, so the name says where the program plays it:
 *   1. EFFECT_, then the use, in words of the code that plays it;
 *   2. effects with one use are told apart by the word of their sample
 *      file (EXPLOSION_SMALL has EXSMALL.VOC, SCREAM_5 VSCREAM5.VOC);
 *      the second effect with one sample gets _2;
 *   3. an effect of the introduction or of a finale, for which the
 *      table gives a scene and a step only, is INTRO_ or FINALE_ and
 *      the word of its sample file; without a sample it has its
 *      number (EFFECT_INTRO_105): what it sounds like is not known.
 * The comment begins with the sample of the effect, the name of the
 * file without mark and extension, or with "-" for an effect that only
 * the sound driver can play (the --check of the sound table tool
 * compares that and the number with audio.c and the files of the
 * game). A sample marked "-" or "/" in audio_voice_files is in memory
 * in the introduction or the finale only: elsewhere the driver plays
 * such an effect. A number that the program plays nowhere has no name;
 * the next line lists those for which the files of the game have a
 * sample or a sequence all the same. */
/* Effects without a caller: 22 56 61 71 72 73 89 90 91 94 96 97 98 99 */
#define EFFECT_PLACEMENT                 20
    /* EXDUD: a structure is placed (ui_map_input) */
#define EFFECT_WARNING                   23
    /* -: stands for the spoken warnings VOICE_WARNING_WORMY and
     * VOICE_ATTACK when no sample can be played */
#define EFFECT_DROP                      24
    /* DROPEQ2P: a carrier sets its load down (vm_unload) */
#define EFFECT_SCREAM_1                  30
    /* VSCREAM1: infantry, troopers, a soldier or a trooper dies; the
     * unit script plays one of the five at random, 30 plus 0 to 4 */
#define EFFECT_SCREAM_5                  31 /* VSCREAM5: the same */
#define EFFECT_SCREAM_2                  32 /* VSCREAM2: the same */
#define EFFECT_SCREAM_3                  33 /* VSCREAM3: the same */
#define EFFECT_SCREAM_4                  34 /* VSCREAM4: the same */
#define EFFECT_CRUSHED                   35
    /* SQUISH2: a foot unit is run over (tileanim.c) */
#define EFFECT_ACKNOWLEDGE               36
    /* -: a unit takes an order, when there is no sample driver
     * (ui_map_input) */
#define EFFECT_SCORE_BAR_END             38
    /* BUTTON: a bar of the results has grown to its length
     * (fame_results) */
#define EFFECT_EXPLOSION_GAS             39 /* EXGAS: explosion 7 */
#define EFFECT_EXPLOSION_SAND            40 /* EXSAND: explosions 8, 19 */
#define EFFECT_EXPLOSION_MEDIUM          41 /* EXMED: explosions 5, 9 */
#define EFFECT_FIRE_ROCKET               42
    /* ROCKET: fire_sound of the rocket types and of the ornithopter,
     * played when a shot is made (projectile_create, vm_fire); the
     * carryall has it too, but never fires */
#define EFFECT_FIRE_SONIC                43
    /* -: fire_sound of the sonic tank */
#define EFFECT_STRUCTURE_DEATH           44
    /* CRUMBLE: a structure starts to fall (structure_death) */
#define EFFECT_COUNTDOWN                 46
    /* -: stands for the spoken numbers VOICE_ONE to VOICE_FIVE when no
     * sample can be played */
#define EFFECT_PLACEMENT_REFUSED         47
    /* -: a structure cannot be placed there (ui_map_input) */
#define EFFECT_EXPLOSION_MEDIUM_2        49
    /* EXMED: explosions 3, 10, 15, 16, 17 */
#define EFFECT_EXPLOSION_SMALL           50 /* EXSMALL: explosion 2 */
#define EFFECT_EXPLOSION_LARGE           51
    /* EXLARGE: explosions 4, 6, 11, 14 */
#define EFFECT_CREDIT_UP                 52
    /* -: the credits counter steps up (credit_draw); also each step of
     * a bar of the results (fame_results) */
#define EFFECT_CREDIT_DOWN               53
    /* -: the credits counter steps down (credit_draw) */
#define EFFECT_EXPLOSION_TINY            54 /* EXTINY: explosion 18 */
#define EFFECT_FIRE_CANNON               57
    /* EXCANNON: fire_sound of the tank, siege tank and devastator */
#define EFFECT_FIRE_GUN                  58
    /* GUN: fire_sound of infantry, soldier and saboteur */
#define EFFECT_FIRE_GUN_MULTI            59
    /* GUNMULTI: fire_sound of troopers, trooper, trikes and quad */
#define EFFECT_CONSTRUCTION_DONE         60
    /* CONST: stands for the spoken message VOICE_CONST when no sample
     * can be played */
#define EFFECT_RADAR_STATIC              62
    /* STATICP: the radar goes on or off (Toggle_Radar) */
#define EFFECT_WORM_SWALLOW              63
    /* WORMET3P: a sandworm swallows a unit (vm_fire; fire_sound of the
     * sandworm) */
#define EFFECT_FIRE_MINIROCKET           64
    /* MISLTINP: fire_sound of the minirocket (projectile_create) */
#define EFFECT_FINALE_BLASTER            65
    /* BLASTER: finale of Harkonnen, scenes 8 and 9 */
#define EFFECT_FINALE_GLASS              66
    /* GLASS6: finale of Harkonnen, scene 9 */
#define EFFECT_FINALE_LIZARD             67
    /* LIZARD1: finale of Ordos, scenes 2 and 6 */
#define EFFECT_FINALE_FLESH              68
    /* FLESH: finale of Harkonnen, scenes 8 and 9 */
#define EFFECT_FINALE_CLICK              69
    /* CLICK: finale of Harkonnen, scene 8 */
#define EFFECT_INTRO_105                105
    /* -: introduction, scene 12 (INTRO4) step 2 */
#define EFFECT_INTRO_106                106
    /* -: introduction, scene 12 steps 4, 20 and 37 */
#define EFFECT_INTRO_WIND               108
    /* WIND2BP: introduction, scene 5 (INTRO3) */
#define EFFECT_INTRO_109                109
    /* -: introduction, scene 7 (INTRO9) step 33 */
#define EFFECT_INTRO_BRAKES             110
    /* BRAKES2P: introduction, scene 7 step 52 */
#define EFFECT_INTRO_111                111
    /* -: introduction, scene 12 step 22 */
#define EFFECT_INTRO_GUNSHOT            112
    /* GUNSHOT: introduction, scenes 14 and 17 to 19 */
#define EFFECT_INTRO_GLASS              113
    /* GLASS: introduction, scene 14 (INTRO6) */
#define EFFECT_INTRO_MISSILE            114
    /* MISSLE8: introduction, scenes 15 and 16 (INTRO7a, INTRO7b) */
#define EFFECT_INTRO_115                115
    /* -: introduction, scenes 17 and 18 (INTRO8a, INTRO8b) */
#define EFFECT_INTRO_116                116
    /* -: introduction, scene 15 step 19 */
#define EFFECT_INTRO_CLANK              117
    /* CLANK: introduction, scenes 7 and 12 */
#define EFFECT_INTRO_BLOWUP_1           118
    /* BLOWUP1: introduction, scene 19 (INTRO8c) step 18 */
#define EFFECT_INTRO_BLOWUP_2           119
    /* BLOWUP2: introduction, scene 19 step 28 */

/* MUSIC_: the pieces of music, rows of audio_sequence_entries
 * (audio.c), which is what audio_sequence_select takes and what the
 * members win, loss and brief of a HouseType hold. The name says where
 * the program plays the piece; a piece that it plays nowhere is
 * MUSIC_UNUSED_ and its number. The comment begins with the file and
 * the track of the row and the length of one pass of the track in the
 * Roland bank (the file with the suffix XMI; 120 ticks to the second),
 * with "loop" for a track that repeats for ever and "empty" for one
 * without a note; the --check of the sound table tool compares that
 * with audio.c and the files of the game. Other banks have other
 * lengths, and no length is known for the AdLib bank.
 * A title in quotation marks, with its length, is from the track list
 * of the composer's soundtrack, which says neither where a piece plays
 * nor on which device it was recorded. "Matched by use and length":
 * the title names the screen and the recording is 0 to 5 seconds
 * longer than one pass. The 15 pieces of a mission and the unused
 * piece 1 have no title here: the list has 16 titles that name no
 * screen, with lengths that fit these 16 pieces as a set, but the
 * lengths do not tell all of them apart. */
#define MUSIC_NONE                        0
    /* none; stops the music and releases the banks */
#define MUSIC_UNUSED_1                    1
    /* dune1:2, 48.0 s, loop; no caller. Soundtrack title: (not
     * matched) */
#define MUSIC_LOSE_ORDOS                  2
    /* dune1:3, 4.3 s; mission lost, Ordos. Also selected for its bank
     * when the music is off (game_run). Soundtrack title: (not
     * matched) */
#define MUSIC_LOSE_HARKONNEN              3
    /* dune1:4, 5.7 s; mission lost, Harkonnen. Soundtrack title: (not
     * matched) */
#define MUSIC_LOSE_ATREIDES               4
    /* dune1:5, 5.7 s; mission lost, Atreides. Soundtrack title: (not
     * matched) */
#define MUSIC_WIN_ORDOS                   5
    /* dune17:4, 48.0 s, loop; mission won, Ordos. "Abuse - Ordos
     * Victory" 0:50 (title from the composer's soundtrack list;
     * matched by use and length) */
#define MUSIC_WIN_HARKONNEN               6
    /* dune8:3, 43.3 s, loop; mission won, Harkonnen. "Harkonnen Win
     * Theme" 0:46 (title from the composer's soundtrack list; matched
     * by use and length) */
#define MUSIC_WIN_ATREIDES                7
    /* dune8:2, 23.3 s, loop; mission won, Atreides. "Atredies Victory"
     * 0:26, so spelled (title from the composer's soundtrack list;
     * matched by use and length) */
#define MUSIC_IDLE_1                      8
    /* dune1:6, 221.9 s; during a mission while nothing happens, one of
     * the nine 8 to 16 at random (game_run), but when that routine
     * starts and after the help screen only 8 to 13. Soundtrack title: (not
     * matched) */
#define MUSIC_IDLE_2                      9
    /* dune2:6, 136.9 s; the same */
#define MUSIC_IDLE_3                     10
    /* dune3:6, 88.5 s; the same */
#define MUSIC_IDLE_4                     11
    /* dune4:6, 103.3 s; the same */
#define MUSIC_IDLE_5                     12
    /* dune5:6, 169.3 s; the same */
#define MUSIC_IDLE_6                     13
    /* dune6:6, 176.0 s; the same */
#define MUSIC_IDLE_7                     14
    /* dune9:4, 168.9 s; the same */
#define MUSIC_IDLE_8                     15
    /* dune9:5, 102.8 s; the same */
#define MUSIC_IDLE_9                     16
    /* dune18:6, 120.0 s; the same */
#define MUSIC_BATTLE_1                   17
    /* dune10:7, 62.5 s; during a mission after an enemy was reported,
     * one of the six 17 to 22 at random (game_run), and on the results
     * screen (fame_results). Soundtrack title: (not matched) */
#define MUSIC_BATTLE_2                   18
    /* dune11:7, 84.8 s; the same */
#define MUSIC_BATTLE_3                   19
    /* dune12:7, 63.7 s; the same */
#define MUSIC_BATTLE_4                   20
    /* dune13:7, 60.0 s; the same */
#define MUSIC_BATTLE_5                   21
    /* dune14:7, 60.0 s; the same */
#define MUSIC_BATTLE_6                   22
    /* dune15:7, 63.3 s; the same */
#define MUSIC_UNUSED_23                  23
    /* dune1:8, empty; no caller, and no bank has the track */
#define MUSIC_MENTAT_HARKONNEN           24
    /* dune7:2, 60.0 s, loop; briefing and help of the mentat,
     * Harkonnen. "Harkonnen Mentat" 1:02 (title from the composer's
     * soundtrack list; matched by use and length) */
#define MUSIC_MENTAT_ATREIDES            25
    /* dune7:3, 48.0 s, loop; briefing and help of the mentat,
     * Atreides. "The Council - Atredies Mentat" 0:50 (title from the
     * composer's soundtrack list; matched by use and length) */
#define MUSIC_MENTAT_ORDOS               26
    /* dune7:4, 131.9 s, loop; briefing and help of the mentat, Ordos.
     * "Disturbed Thoughts - Ordos Mentat" 2:29 (title from the
     * composer's soundtrack list; matched by use, but 17 seconds
     * longer than one pass) */
#define MUSIC_INTRO                      27
    /* dune0:2, 147.2 s; the introduction (intro). "Introduction" 2:32
     * (title from the composer's soundtrack list; matched by use and
     * length) */
#define MUSIC_MENU                       28
    /* dune7:6, 60.0 s, loop; main menu and choice of a house. "Hope
     * Fades - Menu" 1:04 (title from the composer's soundtrack list;
     * matched by use and length) */
#define MUSIC_MAP                        29
    /* dune16:7, 42.0 s, loop; the map of the regions
     * (region_map_show). "Map Theme" 2:50 (title from the composer's
     * soundtrack list; matched by use; the length is that of four
     * passes and 2 seconds) */
#define MUSIC_FINALE_HARKONNEN           30
    /* dune19:4, 40.9 s; finale of Harkonnen. Soundtrack title: (not
     * matched) */
#define MUSIC_FINALE_ATREIDES            31
    /* dune19:2, 28.1 s; finale of Atreides. Soundtrack title: (not
     * matched) */
#define MUSIC_FINALE_ORDOS               32
    /* dune19:3, 40.8 s, loop; finale of Ordos. Soundtrack title: (not
     * matched) */
#define MUSIC_CREDITS                    33
    /* dune20:2, 125.9 s, loop; the end credits. Soundtrack title: (not
     * matched; the list has "Credits Theme Unreleased Funk Jazz
     * Version" 3:13) */
#define MUSIC_MEANWHILE                  34
    /* dune16:8, 24.9 s; the scenes at the Emperor's palace after
     * levels 4 and 8 (meanwhile_show). Soundtrack title: (not
     * matched) */
#define MUSIC_UNUSED_35                  35
    /* dune0:3, empty; no caller, and no bank has the track */
#define MUSIC_LOGO                       36
    /* dune0:4, 8.0 s; the Westwood animation in front of the
     * introduction (intro_logos). Soundtrack title: (not matched) */
#define MUSIC_UNUSED_37                  37
    /* dune0:5, empty; no caller, and no bank has the track */

/* A spoken message, 14 bytes: up to five voice samples played in a
 * row, and the text and the effect that take their place when samples
 * cannot be played. */
typedef struct VoiceMessage {
    int queue[VOICE_QUEUE];         /* +00 VOC_ rows, -1 empty */
    int text;                       /* +0A STR_ number, 0 none */
    int sequence;                   /* +0C EFFECT_ number, -1 none */
} VoiceMessage;

#endif
