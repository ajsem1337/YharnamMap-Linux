# YharnamMap-Linux

![Made with AI](https://raw.githubusercontent.com/ajsem1337/ajsem1337/main/assets/made-with-ai.svg)
[![CI](https://img.shields.io/github/actions/workflow/status/ajsem1337/YharnamMap-Linux/ci.yml?branch=main&style=for-the-badge&logo=githubactions&logoColor=F2C9DC&label=CI&labelColor=161B22)](https://github.com/ajsem1337/YharnamMap-Linux/actions/workflows/ci.yml)

Native Vulkan map for Bloodborne on [bbport Linux](https://github.com/ayozetr/bloodborne_linux). Track your position, switch floors, travel to lit lamps, mark points of interest and find your way with an in-game compass.

Independent implementation using [ScarletWong’s Map of Yharnam](https://www.nexusmods.com/bloodborne/mods/899). Download the map data separately.

[YharnamMap-Linux on Nexus Mods](https://www.nexusmods.com/bloodborne/mods/903)

## Install

**Alpha** · Linux x86-64 · Bloodborne 1.09 · Vulkan with BC7 · Bash and unzip  
Tested on bbport 0.70-linux.13 with AMD RADV. Other builds may break compatibility.

The bbport AppImage bundles its own glibc. If your bbport build uses the system glibc, the prebuilt **0.2.0-alpha** library requires glibc **2.43** or newer. The current GitHub Actions workflow targets glibc **2.31** or newer.

1. Enable Hunter’s Atlas in bbport, generate its maps and enable lamp travel. Close the game.
2. Download [Map of Yharnam v1.2 (BB Port)](https://www.nexusmods.com/bloodborne/mods/899?tab=files). Keep the ZIP intact.
3. Extract the [x86_64 release](https://github.com/ajsem1337/YharnamMap-Linux/releases) and run this inside the extracted folder.

```sh
./install.sh "/path/to/your-map.zip"
```

If your AppImage is not at `~/Applications/Bloodborne-bbport-x86_64.AppImage`, set `BBPORT_APPIMAGE` to its full path before running the installer.

**Update** by repeating step 3. **Uninstall** with `./install.sh remove`. Both keep your markers.

## Controls

Open **Map** from the quick menu or tap **View** / **N**. Hold View for gestures.

| Action | Xbox | Keyboard / mouse |
|---|---|---|
| Pan / zoom | LS / RS | Drag / wheel |
| Centre on player | L3 | Space |
| Change floor | ↑ / ↓ | Q / E |
| Nightmare / Chalice Dungeons | RB / R3 | Tab |
| Travel to lamp or toggle beacon | A | Enter / click |
| Toggle marker | X | M / right-click |
| Lit lamps | Y | L |
| Points of interest | RT | G |
| Map settings | LB | O |
| Back / close | B | Esc |

Travel is disabled during boss fights. Some dungeon items have no completion flag.

### Compass

A strip at the top of the screen turns with the camera and hides in menus, dialogue, cutscenes and loading screens. Bloodborne 1.09 only. Switch it, or any part of it, in **Map settings** (LB / O):

| Setting | Shows | Default |
|---|---|---|
| Beacons | Your beacons, numbered | On |
| Markers | Your markers | On |
| Lost blood echoes | Where you left them | On |
| Points nearby | Up to 7 uncollected points around you, of the categories chosen in **Points of interest** | Off |

**Log** `~/.local/share/yharnam-map/map.log` · [GPL-3.0-or-later](LICENSE)

<details>
<summary>Credits and third-party licences</summary>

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

</details>

---

<p align="center"><sub>Built by <a href="https://github.com/ajsem1337">ajsem</a> with AI assistance.</sub></p>
