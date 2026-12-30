# Second Harvest: Enhanced

Design document. Status: the first playable version is there: a match on a random
map against one to three computer opponents, which can be won or lost. The
hi-tech building does nothing yet, and there are no aircraft, sandworms or fog.

Points marked **(decided)** are settled. Points marked *(proposed)* are a
starting point and can still change. The answers to the first questions are
listed at the end, with the points that are still open.

## What Enhanced is

Enhanced is a new game with the units, buildings, houses and rules of Dune 2.
It is a recreation, not a port:

* It is an engine of its own, heavily inspired by Classic 1.0.7+. It does not
  have to behave exactly like the original. **(decided)**
* The first goal is Skirmish. **(decided)**
* It does not have the original campaign. That belongs to Classic. **(decided)**

| | Classic | Enhanced |
|---|---|---|
| Purpose | The original game, as it was | A new game built on its rules |
| Versions | 1.0.0, 1.0.7 and 1.0.7+ | One, which keeps growing |
| Plays | The campaign | Skirmish |
| Compared with DOS | Must be the same | Measured; differences are chosen |

## Features

* Better use of high-resolution screens: the battle map can be shown at 1x, 2x
  and 3x by zooming.
* A more minimalistic battle interface, drawn over the map.
* Configurable unit and building caps.
* Larger battle maps.
* Skirmish with custom maps, several computer opponents and a configurable AI.
* Selecting several units at once by dragging, and giving orders with the right
  mouse button.
* Production queues, as in Total Annihilation.

**Selectable campaign missions** were on this list too. They become a feature
of Classic instead **(decided)**; see "Mission selection in Classic" below.

## The first playable version

The first version worth playing is one skirmish from start to finish:

* one map of up to 128 by 128 tiles, made by the random map generator;
* one human player against one computer opponent, each with any of the three
  houses;
* build a base, harvest spice, produce units, fight;
* zoom and the minimal interface;
* selecting by dragging, orders with the right mouse button, and production
  queues;
* the match ends when one side has no buildings left. *(proposed; built this way)*

Left out on purpose: alliances, maps larger than 128 by 128, a map
editor and network play.

## Order of work

1. **One map, one player.** Build, harvest, move and fight, already with zoom,
   the minimal interface, the new controls and production queues.
2. **One computer opponent.** A simple one, and a match that can be won or
   lost. This is the first playable version.
3. **A full match.** More opponents, alliances, difficulty settings, unit and
   building caps, and saved games.
4. **More maps.** Custom maps, and sizes beyond 128 by 128. (256 by 256 is there.)

Caps and the largest sizes come later as *settings*, but the engine is made
without fixed limits from step 1, so that nothing has to be rebuilt for them.

## Rules taken from 1.0.7+

These make the game feel like Dune 2. All of them can be read in the recovered
source, so each can be taken over on purpose:

* movement: speeds, turning, terrain, units on foot being crushed;
* combat: range, damage, rate of fire, how a unit picks its target;
* economy: harvesting, refining, storage, credits, power;
* building: costs, build times, required buildings, upgrades, concrete;
* sandworms, spice blooms, the starport and the palace weapons;
* the corrections that make 1.0.7 into 1.0.7+.

The tables with the values of units, buildings and houses are the starting
point. Artwork, sounds and texts are read from the player's own copy of the
game. **Nothing of the original may be shipped with Second Harvest.**

## Rules that change

This is the list of deliberate changes. A difference from 1.0.7+ that is not on
it counts as a mistake. That way small deviations cannot add up unnoticed until
it no longer feels like Dune 2.

| Subject | Original | Enhanced |
|---|---|---|
| Alliances | All computer houses are allies against the human player; only the Fremen side with Atreides | Set per match: every house for itself, or teams |
| Computer opponent | Repairs, rebuilds what it lost, produces units and sends the teams that the mission file describes | Builds a base, expands, harvests and attacks on its own |
| Units | 102 places for all units together, shots and sandworms included, divided by type; a limit per house in the mission file | No fixed number; a cap per player as a match setting |
| Buildings | 80 places for all houses together | No fixed number; a cap per player as a match setting |
| Map | 64 by 64 tiles | Size as a match setting, up to 256 by 256 |
| View | 15 by 10 tiles | As many as fit on the screen, with zoom |
| Interface | Panels around the map | Small panels over the map |
| Selecting | One unit at a time | Several units, by dragging |
| Orders | A button in the panel, then a place on the map | The right mouse button |
| Routes | Straight at the goal and along the edge of what is in the way | The quickest way, turns included; units go around each other, wait or make room |
| Groups | Every unit is sent by itself | Each unit of a group gets a place of its own around the goal |
| Driving | In small jumps, with a stop on every tile | The same time for each tile, at an even pace |
| Units outside the view | Their scripts run much slower | The same everywhere on the map |
| Production | One order at a time for each building | A queue for each building |
| Prices | Up to 2 percent less or more is taken, by rounding | Exactly the price |
| Repairs | A palace is repaired for nothing, by rounding | Two fifths of the price for all hit points, for every building |
| Without credits | Production, upgrades and repairs stop | They wait and go on by themselves |
| New harvesters | A carryall brings them | They come out of the refinery |
| Harvesters | Often carried by a carryall | They drive, until there are carryalls |
| Houses | Not made to fight each other on equal terms | Equal footing |
| Wear of buildings | Each house has its own; by a mistake also on concrete | One hit point in three minutes, down to half, for a building that does not stand on concrete completely. On concrete, none **(decided)**. A construction yard cannot stand on concrete and does not wear either |
| Too little power | Costs all buildings hit points | The same, also on concrete |
| Orders to fight | Attack, move, guard and retreat are buttons | The right button on an enemy attacks; Q and then the left button sends units somewhere to fight on the way **(decided)** |
| Guarding | Units look around now and then, and turn to the target first | They look twice a second and fire as soon as they can |
| Shot at from out of reach | Depends on the order the unit has | It goes after the attacker, up to 10 tiles from its place, and comes back |
| A building is shot at | The units beside it stay where they are | Idle units within 10 tiles go after the attacker and come back **(decided)** |
| Weapons that turn | Look for a target when the unit stands still | Also while it drives |
| Reach | To the middle of a building; a turret reaches less far on some sides | To the nearest tile of a building, and the same on all sides |
| Turrets | Take the last enemy in the list, by mistake | Take the nearest one |
| Deviators | The chance depends on the house of the target, and Ordos gets the unit | One in two for every house, and the player who fired gets the unit |
| Squads on foot | What is left of a squad can flee, with a chance that differs by house | They stay |
| Lost buildings | A computer house gets the price back | Nobody does |
| Wrecks | In the way until they are gone | Only to be seen |
| New spice | From spice blooms on the map, until those are used up | When less than half of the spice is left, new spice blooms come up on the sand **(decided)** |
| Spice blooms | Open under any unit that drives over them, or by a shot | The same, but units go around them unless they are sent onto one, and units with a weapon can be told to shoot at one |
| Repair facility | A carryall can bring units; a unit is whole at once and then waits; a damaged facility asks more for the same work | The right button on it sends damaged vehicles there, one after the other. The hit points come back during the same time, for the same price, also when the facility is damaged. One that is sent away earlier keeps what it has. Then they go to the rally point *(proposed)* |
| Starport | The human player has one order at a time, in a screen of its own | A panel like that of a factory, with the price of the minute (40 to 160 percent, the same for everybody) and the stock, which all players share. What is ordered until the ship lands comes with it, 30 seconds after the first order. Until then it can be taken back for what was paid *(proposed)* |
| Lost starport | What is on its way waits until there is another one | It is paid back |
| Palace, Harkonnen | Some seconds to choose a target, or it goes somewhere | A click on the panel and one on the map or the small map; there is no hurry. Like in the original it can land up to 10 tiles away |
| Palace, Atreides | Fremen, of a house of their own | Fremen in the colour of the player. They still take no orders |
| Palace, Ordos | A saboteur can enter a building or blow itself up beside it | It always blows itself up beside its target, which can also be a unit or a wall. It cannot go through walls |
| Start | A construction yard or a base, as the mission file says | A construction yard, a tank, two quads and 2500 credits for everybody *(proposed)* |
| Peace | None | Nobody can fire in the first minutes, as a match setting |
| Sounds | One at a time; the more important one is heard | Several at once, from the side where they happen. What is in the window is as loud, and nothing is heard from more than 20 tiles outside it *(proposed)* |
| Messages of the voice | Every unit and building that is lost, whoever it belonged to | Those of the player and those that the player destroyed; the same one not again within 10 seconds *(proposed)* |
| Warnings of the voice | An enemy, a saboteur or a worm comes near | Only a missile and an attack on the base: without fog, the enemies can be seen all the time |
| Music | Another tune when an enemy is seen, then the quiet ones again | A tune for a fight when something of the player is hit, for as long as that goes on: without fog the enemies can be seen all the time *(proposed)* |
| Menu | Buttons for the options and the mentat; the game waits | One menu that looks like that of the launcher, with Esc, F10 or its button: save, load, options, help, restart, leave. The match waits *(proposed)* |
| Text on the screen | A line about what happens | Only short messages. F2 or the options add a line about the match and one about what is selected *(proposed)* |
| What is selected | A frame around the building | Corners, hit points and the wrench on the building itself, so that they do not lie over what is beside it *(proposed)* |
| Counter of the credits | Runs after what there is, with a tick up or down; a slow fall ticks twice for each credit, by mistake | The same, but one tick for each step. The options have the sound of coins in its place *(proposed)* |

## The main parts

### Match settings *(proposed)*

* number of players, and for each: human or computer, house, team and
  difficulty;
* map: random (number and size) or a custom map;
* starting credits, and whether a player starts with a base or only with a
  construction yard;
* unit cap and building cap per player;
* sandworms on or off;
* the time at the start in which nobody can fire.

"Multiple players" means one human player and several computer opponents.
Network play is not planned for now **(decided)**.

### Houses

The houses play on an equal footing **(decided)**. In the first version that
means: the same start, the same credits, and the same costs and values for the
units and buildings that they share. Each house keeps its own special units and
palace weapon, because they are what makes it that house **(decided)**.

Fremen, Sardaukar and Mercenaries are only helpers in the first version
**(decided)**. Whether they can be played later is not decided, so the engine
treats all houses alike and does not count on there being three.

### Maps

The original makes its landscapes from a single number: the same number always
gives the same landscape. We have that code. Enhanced starts with random maps
made this way *(proposed)* and extends the method to larger maps: 64, 96, 128 or
256 tiles on each side. The wish is to go further **(decided)**, so nothing in the
engine may depend on a largest size.

A skirmish map also needs things the original generator does not take care of:
a starting place for each player, with enough rock to build on and spice within
reach.

Custom maps come after that. They need a file format and an editor.

### Computer opponent

This is the largest new part, because the original has no opponent that can
play a match by itself. It is built in steps:

1. a fixed building order, harvesting, and attacks with whatever it has;
2. choices: what to build next, when to attack and where, how to defend;
3. difficulty levels and styles as settings.

The first step is there. The opponent looks at the match once a second. It

* builds up its base, keeps lanes free in it, repairs it and builds again what it
  lost;
* keeps two harvesters for each refinery and makes units from what is left;
* sends its idle units to an enemy who comes near its buildings;
* sends a unit to shoot at a spice bloom on its side of the map;
* attacks when it has as many units as the opponent has in units and turrets, and
  otherwise at least every five minutes. The attack gathers outside the enemy base
  first, then fights the defenders, the turrets and the other buildings, in this
  order.

There are three difficulties, the same for all opponents of a match. They change
how well the computer plays, and give it nothing for free *(proposed)*:

| | Easy | Normal | Hard |
|---|---|---|---|
| Refineries, at most | 2 | 3 | 5 |
| Harvesters for each | 1 | 2 | 3 |
| Units with a weapon, at most | 15 | 60 | 60 |
| Credits' worth of units in the first attack | 1000 | 1500 | 1000 |
| First attack | not before 12 minutes | when it is ready | when it is ready |
| Between two attacks | at least 4 minutes | when it is ready | when it is ready |

Of 112 matches of computers on maps of 64 by 64, each of at most an hour, Hard won
84 against Normal and lost 14; Normal won 88 against Easy and lost 9.

The computer plays by the same rules as the player: the same costs, the same
build times and only what it has scouted *(proposed)*. There is no fog yet, so for
now both see the whole map. Anything it gets as an
advantage is a visible difficulty setting.

### Screen and zoom

The map is drawn directly from the state of the match, not from the picture of
320 by 200 points that the original makes. Zoom is in whole steps, so the
pixels stay sharp. What a screen of 1920 by 1080 shows, with tiles of 16
pixels:

| Zoom | Tiles on the screen |
|---|---|
| 1x | 120 by 67 |
| 2x | 60 by 33 |
| 3x | 40 by 22 |

At 1x a map of 64 by 64 fits on such a screen as a whole. That is one more
reason for larger maps, and for a smallest zoom that depends on the size of the
map.

### Interface

The mockups in `output/minimal640` are the starting point: the map fills the
whole screen, and only small panels lie on top of it.

* top right: credits and power, and below them what the selected building can
  produce **(decided)**: two columns of pictures, each with the number in the
  queue, the price and a bar for the one in work, and below them a button to
  repeat the queue and one for the upgrade;
* bottom right: the map overview;
* bottom centre: the selected unit and its orders;
* on the map itself: damage, the load of harvesters, repairs, rally points and
  the sign of a sandworm.

`output/viewport640` keeps the panels of the original around a larger map. It
could stay as a second choice later.

### Controls

* **Selecting.** A click selects one unit or building. Dragging a rectangle
  selects all units of the player in it. **(decided)**
* **Orders.** A click with the right mouse button on the ground sends the
  selected units there **(decided)**. On an enemy it means attack, and with a
  harvester on spice it means harvest *(proposed)*. With Ctrl the units fight
  what they meet on the way *(proposed)*. The X key blows up a devastator, as
  its own order does in the original.
* **Left hand on the keys, right hand on the mouse (decided).** W, A, S and D
  scroll. The orders lie around them: Q and then a click with the left button
  sends units to fight on the way, E stops, F deploys an MCV. Ctrl+A selects
  everything.
* **Jumps, as in StarCraft (decided).** Pressing the number of a group twice shows
  the group, and Space shows the place where an enemy hit the player last. That
  place also blinks on the small map for five seconds.
* **The pointer tells what a click does (decided).** It has a sign of its own for
  moving, attacking, fighting on the way, harvesting, unloading, a
  rally point, repairs and scrolling. Move is yellow where the units can only come
  near. The sign takes the place of the arrow **(decided)**. Over what a click
  selects it stays the arrow, because the map marks that with corners, which grow
  with the zoom; the pointer always has the same size *(a try)*. The signs are drawn
  for Enhanced and are not from the game.
* **Groups.** Units that are sent to one place together need a place each around
  it, and must not block each other on the way. The original has nothing for
  this, so it is new work in step 1.

### Production queues

As in Total Annihilation, each factory has a queue of its own **(decided)**. It
can hold different units, and the factory makes them one after another. The
details: **(decided)**

* a click on a unit adds one to the queue, a click with the right mouse button
  takes one away; with Shift held it is five at a time;
* a number on the picture of the unit shows how many are waiting, as the mockup
  already does;
* credits are taken bit by bit while a unit is being made, as in the original;
  without credits the queue waits;
* finished units go to the rally point of the factory;
* a queue can be set to repeat: what is finished goes to its end again;
* taking away the unit in work gives back what has been paid for it;
* the construction yard has a queue too. A finished building must be placed
  before the next one starts.

### Engine

These points cost little at the start and a great deal later: *(proposed)*

* **Repeatable.** The same start and the same orders always give the same
  match. It uses whole numbers only and its own random generator. This gives us
  replays and simple tests. It would also make network play possible, should that
  ever be wanted.
* **Rules apart from the screen.** The rules know nothing of drawing, sound or
  mouse. Orders go in, a new state comes out. The computer opponent gives its
  orders the same way as the player.
* **No fixed limits.** The original stores a unit or building on the map in one
  byte, and its distances overflow on maps larger than about 128 tiles.
  Enhanced uses wider numbers from the start.
* **Saved games** have a format of their own, with a version number: all that
  decides how the match goes on, so that it goes on as if it had not been saved.
  A file of another version is refused. (`enhanced/record.c`, `app/saved.c`)

Enhanced becomes another engine in the same executable, next to the Classic
ones, and is chosen in the menu. It shares the files of the game, the window,
the sound output and the settings with them, but no game rules. Classic does
not change because of Enhanced.

## Testing

The tests of Classic ask for identical results. Enhanced is tested in three
other ways:

* **Measured against Classic.** The same situation is played in both engines,
  and the outcome is compared: how long a tank takes to cross the map, what a
  harvester brings in, how a fight ends. A difference is either on the list of
  changes or a mistake.
* **Against itself.** Recorded matches must give the same result again, on
  every system.
* **Computer against computer.** Whole matches without a screen show crashes,
  matches that never end, and houses that win too often. Two equal opponents hold
  each other off for long: about half of their matches on a small map are decided
  within an hour. A player who does nothing is beaten in about a quarter of an
  hour.

## Mission selection in Classic

This is not part of Enhanced, but it comes from the same list of wishes. All 22
missions of each house can be started directly, in all three versions, without
having to reach them first. It is an option next to the one for the manual
questions. The mission itself plays exactly as in the original, and winning it
continues the campaign as usual.

## Answered questions

1. **Multiple players** are computer opponents. No network play for now.
2. **The houses** are on an equal footing for now, and each keeps its own units.
3. **Fremen, Sardaukar and Mercenaries** are only helpers in the first version.
4. **Controls:** selecting several units by dragging, moving with the right mouse
   button, and production queues as in Total Annihilation: one for each building,
   a click adds, a click with the right button takes away, and it can be set to
   repeat.
5. **The largest map** was to be 128 by 128 tiles at first, with the wish to go
   further. It is 256 by 256 now.

## Still open

* Can Fremen, Sardaukar or Mercenaries be played in a later version?
* The points marked *(proposed)* in this document.
