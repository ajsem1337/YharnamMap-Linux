# Changelog

## Unreleased

- Release archives are built by GitHub Actions in the Steam Runtime 3 SDK: the library needs glibc 2.31 instead of 2.43.
- The release is also there as a ZIP.

## 0.2.0-alpha - 2026-12-31

- Compass while playing, laid out as in the original and drawn with its artwork: directions by the camera, beacons,
  markers, lost blood echoes and nearby points (off at first). Each part has its switch in the map menu.
- It hides in menus, dialogue, cutscenes and loading screens. Game version 1.09 only; other versions show no compass.
- The map's data is read in the background when the game starts, and its sheets when the map is first opened.

Tested on the same computer. Not tested: the compass in the Hunter's Nightmare and the Chalice Dungeons and while locked
on to an enemy, and all that is listed as not tested below.

## 0.1.0-alpha - 2026-12-31

First public version. Tested on one computer with bbport 0.70-linux.13 and game version 1.09.

- Native Vulkan layer that draws the data of *Map of Yharnam* v1.2 (BB Port) by ScarletWong. The data is not included.
- Yharnam, the Hunter's Nightmare and the Chalice Dungeons, with floors and the hunter's position.
- Lit lamps and travel to them, through bbport's Hunter's Atlas.
- 100 markers, 5 beacons, and points of interest with their state.
- Gamepad, keyboard and mouse. View, N, M and the quick menu's *Map* tile open the map.
- Installer that takes the data out of the mod's archive, and removes everything but your markers again.

Not tested: HDR and 10-bit output, NVIDIA and Intel GPUs, Steam Deck, online play and Seamless Co-op, other bbport versions. The M
key and the replacement of Hunter's Atlas opened in other ways were tested only without the game. See the README for
all known limitations.
