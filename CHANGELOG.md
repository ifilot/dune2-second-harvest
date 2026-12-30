# Changelog

What is new for players in each version of Second Harvest. The newest is at the
top.

## 0.3.0 (30 December 2026)

This version is about Enhanced. Classic plays as in 0.2.0.

### Added

- **Fog of war.** As in the original game the map is black until your units and
  buildings have seen it, and stays visible after that. It is the same for the
  computer players: they send out scouts to find you.
- **Explored map.** On the setup page you choose what happens to ground that you have
  seen: it stays visible, or it turns grey where none of your units and buildings are
  near. On grey ground you do not see enemy units, nor what was built there since.
- **Carryalls.** The hi-tech factory makes them, and the starport sells them. They
  work by themselves: they fetch full harvesters, bring them back to the spice, and
  take damaged vehicles to the repair facility when you send those there.
- **Ornithopters.** From the hi-tech factory after an upgrade and a House of IX, or
  from the starport; Harkonnen can only buy them. They take orders like your other
  units, fly over everything and fire two rockets in each attack. With H they hunt by
  themselves, where you have seen the map, until you give them another order.
- **Defence against aircraft.** Troopers, launchers and both turrets shoot at them.
  Other units cannot.
- The computer players use both. Their ornithopters go for your harvesters.
- **Capturing buildings.** Infantry and troopers can walk into an enemy building, which
  uses them up. When it has less than a quarter of its hit points left it is yours:
  select only units on foot and use the right button on it. With C and then the left
  button they go into a stronger one too, and damage it. A captured factory makes the
  units of the house that built it. The computer players do it too.
- **Sandworms.** They live in the sand and swallow units that stand or drive on it. On
  rock you are safe. You see them by the trembling sand, and the voice warns you when one
  comes for a unit of yours. Units and turrets can drive them away. After three units one
  has had enough, and some minutes later another comes. Turn them on or off on the setup
  page.
- **Harvesters call for help.** A harvester that feels a sandworm warns you, with a sign
  above it, and calls a free carryall that takes it to the refinery. Then it looks for
  spice without a worm.
- **Results.** When a match is over, a page shows the score, the spice, and the units and
  buildings that every player destroyed and lost. You can look around on the map after it,
  and find it again in the menu.
- **Saboteurs.** The voice warns you when an enemy saboteur comes into sight, and Space
  shows where it is.
- **Dust.** A harvester at work on spice raises dust behind it, as in the original game.

### Changed

- **Radar.** As in the original game the small map needs an outpost and enough power.
  Without them it shows only your own buildings. You see and hear it go on and off.
- The computer players lay concrete below their buildings, at every difficulty.
- The Ordos computer player spends less on foot soldiers and more on tanks, so that it is a
  better match for the other two.
- Power has a new emblem beside the coin, and a bar that shows how much of it is in
  use: green, yellow when a tenth or less is left, and red when there is too little.

### Fixed

- A match that was saved at the moment when a vehicle came free from foreign control
  could not be loaded again.
- A computer player that lost its construction yard early never built a new one, and
  its own waiting units could shut in a vehicle that had just been built.
- The voice did not tell you of what a unit of yours destroyed with its last shot, or a
  saboteur with its explosion.

### Known limits

- Matches saved with 0.2.0 cannot be loaded.

## 0.2.0 (30 December 2026)

This version is about Enhanced. Classic plays as in 0.1.0.

### Added

- **Match setup.** ENHANCED in the launcher opens a page to choose your house, one
  to three opponents, their difficulty, the size of the map (64 to 256 tiles) and
  the credits at the start. Your choices are remembered.
- **Difficulty levels.** Easy, Normal and Hard. They change how well the computer
  plays; it never gets credits or units for free. Normal plays as in 0.1.0.
- **Saving and loading.** Eight places for saved matches. F5 saves and F9 loads
  during a match, and LOAD on the setup page goes on with one from the launcher.
- **Sound.** Weapons, explosions, the answers of your units and the voice of your
  house, from the files of your own game. You hear a sound from the side where it
  happens.
- **Music.** Quiet tunes, another one when you are attacked, and one for winning
  and one for losing.
- **Match menu.** F10, the MENU button, or Esc when nothing is selected opens it, and
  the match waits. It has save, load, options, help, restart and leave.
- **Options.** The volume of the music and the sound, the speed of the match, the
  sound of the credits (the original tick, or coins being stacked), and text on the
  screen.

### Changed

- The credits have a new icon, a coin with a lion, and count up and down with a
  tick, as in the original.
- The text at the left of the screen is off. F2 or the options bring it back.
- The corners, hit points and wrench of a selected building stay on the building
  itself and no longer lie over the one beside it.
- F10 opens the match menu. It used to go back to the launcher.

### Removed

- The keys H, O and M, which changed the house, the opponents and the map during a
  match. The setup page takes their place. N starts another match only when one is
  over.

### Known limits

- The hi-tech factory can be built but does nothing yet: there are no aircraft.
- There are no sandworms and no fog of war.

## 0.1.0 (30 December 2026)

The first release.

- **Launcher** for Linux and Windows. It asks once for the folder with your own
  copy of Dune II, English version 1.0 or 1.07.
- **Classic**: the original game as version 1.0.0 and 1.0.7, and as 1.0.7+ with a
  number of its bugs corrected. Either version of the game files is enough for all
  three.
- **Enhanced**, in development: a new engine with skirmish against one to three
  computer opponents on random maps, zoom, selecting several units, orders with the
  right mouse button and production queues.
- A `.zip` for Windows x64. On Linux it is built from source.
