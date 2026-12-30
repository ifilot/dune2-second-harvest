# What 1.0.7+ corrects

1.0.7+ is version 1.07 with corrections of its files and two changes of its
program. The list of faults is that of MrFlibble's
["Dune 2 v1.07 Fix"](https://forum.dune2k.com/topic/20168-dune-2-v107-fix/) (2009);
the two changes of the program are those of the later fixed executables by
TrueBrain and Segra. We worked from a description. Nothing of those patches is
used, and the implementation is ours.

The corrections of files are rules in `src/native/patches/classic107plus.json`.
The launcher applies them in memory (`app/rules.c`); each names the text it
expects and is refused where the file holds something else. The changes of the
program are the adaptations H2 and H3, off without their options.
`classic107plus_check.py` tests both against the original.

## Missions

The numbers are those of the scenario files: Atreides 5 is `SCENA005.INI`.

| Where | What was wrong | Now |
|---|---|---|
| Teams, all houses | the files say "Track" and "Wheel", the program knows "Tracked" and "Wheeled": the computer got no teams of vehicles | 258 lines corrected |
| `MaxUnits`, Atreides 5, and 17 to 19 of each house | the program reads "MaxUnit" and took 39 | their own limit, 20 or 25. This makes those houses weaker |
| Atreides 2 to 4, Harkonnen 4 | old reinforcements behind `;`, which 1.07 reads | removed |
| Harkonnen 17 to 19 | "Devistator" is no unit | the Devastator comes |
| 20 to 22 of each house | the starport offers "Thopter", which is no name of a unit | Ornithopters are in stock |
| Atreides opponents in Harkonnen 11 to 13 and 20 to 22, Ordos 8 to 10 and 20 to 22 | reinforced with Troopers, which Atreides does not have | Infantry |
| Atreides opponents in Harkonnen 22, Ordos 14 to 16 and 22 | have a WOR | Barracks |
| Atreides 5 | a spice bloom on rock | removed |
| Ordos 21 | limits of the computer houses, 22 and 17 | 25 |
| Ordos 22 | 1500 credits at the start | 1000 |

For the bloom, the Ornithopters and the limits of Ordos 21 the list says only
that something was fixed; the correction is our reading.

## Texts

The mentat's articles give the power that Barracks (10) and Starport (50) really
need. Three misspelled words are corrected.

## Program

**Repeating reinforcements** (`--repeating-reinforcements`, H2). 86 lines of the
missions end in `+`: the reinforcement should come again after the same time. The
original looks for the `+` in the wrong word. The correction shows in the last
mission of each house only (22); the other lines are for Sardaukar, who hold nothing
there and are refused when the mission is read.

**Slabs stop decay** (`--slabs-stop-decay`, H3). In the original every building
decays. With the option a building that stands on slabs entirely does not, as the
game's own texts say. Buildings of the computer decay as before.

## Not corrected

Faults of the French and German files, and "clicks removed from some effects",
which the list does not explain. The other entries of the list need nothing in
1.07: the program does not read those lines or already deals with them.

Nobody has judged yet how much harder the missions have become.
