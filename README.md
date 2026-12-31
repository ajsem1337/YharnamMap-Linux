# Map of Yharnam for bbport on Linux

A native Linux renderer for the data of the Bloodborne mod *Map of Yharnam*, drawn over the game by a Vulkan
layer. It works with [bbport](https://github.com/ayozetr/bloodborne_linux) (game version 1.09) and starts with the
game from Steam, the desktop or a terminal.

- the whole of Yharnam, the Hunter's Nightmare and the Chalice Dungeons, with floors and the hunter's position
- the lamps you have lit, and travel to them
- 100 markers and 5 beacons of your own
- points of interest, with those already collected, beaten or opened ticked off

The map only reads the game's memory. Travel uses bbport's own Hunter's Atlas, which calls the game's functions.
No game file, save or port file is changed.

## Needed

- bbport with **Hunter's Atlas** switched on (position, flags and letters come from it) and, for travel, its travel option
- a GPU with BC7 textures
- the archive *Map Of Yharnam v1.2 (BB Port)* from Nexus Mods. Its data is not in this repository.
- to build: a C++20 compiler, make, glslang, the Vulkan headers and loader, SDL3, nlohmann-json, stb

## Install

    make
    ./install.sh "path/to/Map Of Yharnam v1.2 (BB Port) ....zip"

`./install.sh remove` takes it away again; your markers stay.

## Controls

| Gamepad (Xbox) | Keyboard, mouse | |
|---|---|---|
| View, tapped | N | open and close; View held is the game's. M and the Map tile of the game's quick menu open it too, in place of Hunter's Atlas |
| left stick | drag, arrows | move |
| right stick | wheel | zoom |
| A | Enter, click | on a lit lamp: travel; elsewhere: place or remove a beacon |
| X | M, right click | place or remove a marker |
| Y | L | lit lamps |
| RT | G | points of interest |
| LB | O | map menu |
| RB, R3 | Tab | Nightmare, Chalice Dungeons |
| d-pad up, down | Q, E | floors |
| L3 | Space | to the hunter |
| B | Esc | back, close |

The game sees none of these while the map is open. Button bindings in `bbport.ini` are not changed.

For a travel the map presses the game's own menu button once, because bbport travels only from the open quick menu.
It does not travel during a boss fight or when the game does not open its menu.

## Settings

Variables, for example in `<AppImage>.env`:

| | |
|---|---|
| `YHARNAM_MAP_KEY` | the key that opens and closes the map (`N`) |
| `YHARNAM_MAP_PAD=0` | View stays the game's |
| `YHARNAM_MAP_LANG` | `engus`, `polpl`, `deude`, ...; otherwise the system's language. The map's own words are English or Polish |
| `YHARNAM_MAP_STATE` | the file of markers and settings |
| `DISABLE_YHARNAM_MAP=1` | the layer is not loaded |

## Limits

- What the game keeps no flag for, mostly in the Chalice Dungeons, is shown without a state.
- Mods that move items or change event flags make points wrong. Bloodborne Enhanced 0.11.7 keeps all item, lamp and
  boss flags used here (compared file by file).
- HDR output is not tested.

## Tests

`make test` runs without the game: a stand-in for bbport, a virtual gamepad, a headless swapchain. It needs the map
data in `data/`. `VVL=<unpacked validation layers> make test` adds Vulkan validation.

## Credits and licence

GPL-3.0-or-later, see [LICENSE](LICENSE). The map, its drawings and its data are the work of the author of *Map of
Yharnam*. Position, flags, travel and the table of lamp conditions come from
[Hunter's Atlas](https://github.com/MikeTat1988/HuntersAtlas) by MikeTat1988, as built into bbport.
Included: [Dear ImGui](https://github.com/ocornut/imgui) (MIT) and [bcdec](https://github.com/iOrange/bcdec) (MIT or
public domain).

A fan work, not connected with Sony Interactive Entertainment or FromSoftware.
