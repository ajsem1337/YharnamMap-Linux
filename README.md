# YharnamMap-Linux

A native Linux map screen for *Bloodborne* running on [bbport](https://github.com/ayozetr/bloodborne_linux). It draws
the data of the mod [Map of Yharnam](https://www.nexusmods.com/bloodborne/mods/899) by **ScarletWong** over the game,
through a Vulkan layer.

> **This is an independent Linux implementation, not a release of Map of Yharnam.** It is not made, endorsed or
> supported by ScarletWong. The artwork, map geometry and texts belong to the original mod. They are **not** in this
> repository or its releases: you download the original archive yourself, and the installer takes the data out of it.
> Please do not report problems with this project to the mod's author.

**Status: alpha.** It has been used on one computer. See [what has been tested](#what-has-been-tested).

## Features

- Yharnam, the Hunter's Nightmare and the Chalice Dungeons, with floors and the hunter's position
- the lamps you have lit, and travel to them
- up to 100 markers and 5 beacons of your own
- points of interest, ticked off when the game's flags say they are collected, beaten or opened
- full gamepad, keyboard and mouse control; the game gets no input while the map is open
- opens from the *Map* tile of the game's quick menu, in place of Hunter's Atlas
- starts with bbport from Steam, the desktop or a terminal

The map's own words are in English and Polish. Place names follow the languages in the mod's data.

The layer reads the game's state through functions bbport already has. It does not write to game files, saves or the
AppImage. Travel goes through bbport's Hunter's Atlas, which calls the game's own functions.

## Requirements and compatibility

| | |
|---|---|
| System | Linux, x86-64 |
| Port | the bbport Linux AppImage by ayozetr. Tested with **0.70-linux.13** only |
| Game | your own copy of Bloodborne, version **1.09** |
| Map data | the archive **Map Of Yharnam v1.2 (BB Port)** from [Nexus Mods](https://www.nexusmods.com/bloodborne/mods/899?tab=files). Other versions of it are not tested |
| Hunter's Atlas | switched on in bbport's launcher (*Map (Hunter's Atlas)*), with its maps prepared. Position, flags and lettering come from it. Travel also needs its lamp travel option |
| GPU | Vulkan with BC7 textures |
| Installer | `bash`, `unzip` |

bbport's functions are found by name when the game starts. If a new bbport version renames one, the feature that needs
it stops working, or the map stays off. Windows, other ports and emulators are not supported.

## Installation

1. Download **Map Of Yharnam v1.2 (BB Port)** from Nexus Mods. Do not unpack it.
2. In bbport's launcher, switch on Hunter's Atlas and let it prepare its maps. Close the game.
3. Download `YharnamMap-Linux-<version>-x86_64.tar.gz` from
   [Releases](https://github.com/ajsem1337/YharnamMap-Linux/releases) and run:

```sh
tar xzf YharnamMap-Linux-*-x86_64.tar.gz
cd YharnamMap-Linux-*-x86_64
./install.sh "/path/to/Map Of Yharnam v1.2 (BB Port) ....zip"
```

The installer expects the AppImage at `~/Applications/Bloodborne-bbport-x86_64.AppImage`. If yours is elsewhere, name it,
also when updating or uninstalling:

```sh
BBPORT_APPIMAGE="/path/to/bbport.AppImage" ./install.sh "/path/to/Map Of Yharnam....zip"
```

It writes to three places:

| | |
|---|---|
| `~/.local/share/yharnam-map/` | the library, the map data, `map.log`, your markers (`pins.json`) |
| `~/.local/share/vulkan/implicit_layer.d/yharnam_map.json` | the layer's manifest; the layer is idle unless `YHARNAM_MAP=1` |
| `<AppImage>.env` | the `YHARNAM_MAP*` variables; other lines are kept |

The archive's Windows programs are neither extracted nor run.

### Update

Close the game, unpack the new release and run its `install.sh` with the same archive again. Markers are kept.
From a git clone: `git pull && make && ./install.sh`.

### Uninstall

```sh
./install.sh remove
```

Your markers stay in `~/.local/share/yharnam-map/pins.json`. Delete that folder to remove them too.

## Controls

| Gamepad (Xbox names) | Keyboard, mouse | |
|---|---|---|
| View, tapped | N | open and close the map. View held stays the game's gesture button |
| *Map* tile in the quick menu | M | open the map |
| left stick | drag, arrows | move |
| right stick | wheel | zoom |
| A | Enter, click | on a lit lamp: travel; elsewhere: place or remove a beacon |
| X | M, right click | place or remove a marker |
| Y | L | lit lamps |
| RT | G | points of interest |
| LB | O | map menu |
| RB, R3 | Tab | Nightmare, Chalice Dungeons |
| d-pad up, down | Q, E | floors |
| L3 | Space | centre on the hunter |
| B | Esc | back, close |

Button bindings in `bbport.ini` are not changed.

To travel, the map presses the game's own menu button once, because bbport travels only from the open quick menu.
Travel is refused during a boss fight.

### Settings

Variables in `<AppImage>.env`. The installer rewrites every line that starts with `YHARNAM_MAP`, so set these again
after an update.

| | |
|---|---|
| `YHARNAM_MAP_KEY` | the key that opens and closes the map (default `N`) |
| `YHARNAM_MAP_PAD=0` | leave View to the game |
| `YHARNAM_MAP_LANG` | `engus`, `polpl`, `deude`, ...; otherwise the system's language |
| `DISABLE_YHARNAM_MAP=1` | do not load the layer |

## What has been tested

On one computer: CachyOS, Radeon RX 7900 GRE (RADV), bbport 0.70-linux.13, game 1.09.

| | |
|---|---|
| In the game | opening with View and from the *Map* tile, going back to the quick menu, the list of lit lamps against the save, travel to a lamp |
| By automated tests only, without the game | the M key, replacing Hunter's Atlas when it is opened in another way, SDR output at 1920×1080 and 3440×1440 |
| Not tested | HDR and 10-bit output, NVIDIA and Intel GPUs, Steam Deck, online play and Seamless Co-op, other bbport versions |

## Known limitations

- Whether each tick on a point of interest agrees with the save has not been checked one by one.
- Where the game keeps no flag, mostly in the Chalice Dungeons, points are shown without a state.
- Mods that move items or change event flags can make points wrong. The item, lamp and boss flags used here are
  unchanged in Bloodborne Enhanced 0.11.7; this was checked by comparing files, not by playing it through.
- Not everything in the original mod is here. For example, controls cannot be rebound inside the map, and there is no
  fog and no clock.

If the map does not open, look at `~/.local/share/yharnam-map/map.log`.

## Building from source

Needed: a C++20 compiler, `make`, `glslangValidator`, SDL3, the Vulkan headers, nlohmann-json and stb.
The tests also need the Vulkan loader, Python 3 and Pillow. On Arch Linux:

```sh
sudo pacman -S --needed base-devel glslang sdl3 vulkan-headers vulkan-icd-loader nlohmann-json stb unzip python-pillow
git clone https://github.com/ajsem1337/YharnamMap-Linux.git
cd YharnamMap-Linux
make
./install.sh "/path/to/Map Of Yharnam v1.2 (BB Port) ....zip"
```

- `make test` runs the layer in a stand-in for bbport, with a virtual gamepad and no window. It needs a GPU and the map
  data, which `install.sh` leaves in `data/`. `VVL=<unpacked validation layers> make test` adds Vulkan validation.
- `make dist VERSION=x` packs the release archive into `out/`.
- `out/yharnam-preview` shows the map without the game.

## Credits

- **[ScarletWong](https://www.nexusmods.com/bloodborne/mods/899)**: *Map of Yharnam*, the original mod: its design,
  artwork, map data and texts (GPL-3.0-or-later). This project exists because of that work.
- **[MikeTat1988](https://github.com/MikeTat1988/HuntersAtlas)**: *Hunter's Atlas* (GPL-2.0-or-later). Its version
  inside bbport supplies position, event flags and lamp travel; the table of lamp conditions here is taken from it.
- **[deadinside28](https://github.com/deadinside28/bloodborne_pc)** and the bbport contributors: *bbport*
  (GPL-2.0-or-later), the native port.
- **[ayozetr](https://github.com/ayozetr/bloodborne_linux)** and contributors: the Linux fork and AppImage
  (GPL-3.0-or-later as a whole) this layer runs in.
- **[Dear ImGui](https://github.com/ocornut/imgui)** by Omar Cornut and contributors (MIT), included.
- **[bcdec](https://github.com/iOrange/bcdec)** by Sergii Kudlai (MIT or Unlicense), included.
- **[JSON for Modern C++](https://github.com/nlohmann/json)** by Niels Lohmann (MIT), compiled in.
- **[stb](https://github.com/nothings/stb)** by Sean Barrett (MIT or public domain) and
  **[SDL](https://github.com/libsdl-org/SDL)** (zlib), used by the preview program and the tests.

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE). Notices of the included libraries are in `third_party/`, and in
`licenses/` in the release archive.

A fan work, not connected with Sony Interactive Entertainment or FromSoftware. *Bloodborne* is a trademark of Sony
Interactive Entertainment. No game files are included.
