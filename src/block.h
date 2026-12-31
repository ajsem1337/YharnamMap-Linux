// SPDX-License-Identifier: GPL-3.0-or-later
// bbport reads keys, mouse buttons and the gamepad by polling SDL, which an event filter cannot stop.
// The main program's own pointers to those SDL functions (found by symbol name) are led through here:
// neutral while the map is open, and what is held when it closes stays unseen until it is let go.
// In memory only; no file and no setting of the controller is changed.
#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <vector>
namespace ym {
bool BlockInstall(void *sdl, bool view); // view: a tap of View opens the map, a hold is the game's
bool BlockAtlas(void (*open)());         // the Map tile of the game's quick menu calls this instead of opening Atlas
void BlockSet(bool open);
bool BlockIsOpen();
bool BlockGameMenu(); // one of the game's menus or lists is open, as bbport sees it
bool BlockBusy();     // bbport's own menu, text prompt or Atlas has the input
// Every gamepad event. pass: the game's own event handling may see it. fired: View was tapped just now.
struct PadEvent {
    bool pass, fired;
};
PadEvent BlockPad(const SDL_Event &e);
struct PadNow {
    SDL_JoystickID id;
    uint32_t down;
    float axes[6];
};
std::vector<PadNow> BlockPads();
// While the map is open the game can still be given one button, held until None: its menu button or its "back",
// on whichever of gamepad and keyboard bbport reads, wherever the player's own bindings put it.
enum class Press { None, Menu, Back };
void BlockPress(Press p);
} // namespace ym
