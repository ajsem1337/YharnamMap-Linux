// SPDX-License-Identifier: GPL-3.0-or-later
// What the layer asks of the program it is loaded in: bbport's bb-probe, whose Hunter's Atlas has a guarded reader
// of event flags and a lamp travel that uses the game's own calls. Everything is found by symbol name; what is
// missing makes its function unavailable, nothing else. Nothing is written into the game's memory from here.
#pragma once
#include "compass.h"
#include <cstdint>
namespace ym {
int GameFlag(uint32_t id); // 1, 0, -1 cannot be read
bool GameBossFight();      // a boss's bar is on the screen
// Whether the compass may be seen: in the world, with no menu, dialogue, cutscene or loading. Then `heading` is where
// the camera looks (degrees clockwise from the map's top), and `lost` the blood echoes left behind.
bool GameLook(Look &l);
bool GameTravelSupported(); // Hunter's Atlas is on, with travel allowed
// bbport travels only from the game's open quick menu, so the map opens it beneath itself first.
class TravelRun {
public:
    enum class State { Idle, Press, Menu, Queued, Leaving, Back, Arrived, Failed };
    void Start(const Lamp &l, float wx, float wy, float wz, uint64_t now); // milliseconds
    State Step(uint64_t now); // each frame. Arrived: the map can close. Failed: `why`; both end the run
    bool Running() const { return s_ != State::Idle; }
    const char *why = "";

private:
    State Fail(const char *w, uint64_t now);
    State s_ = State::Idle;
    uint64_t since_ = 0;
    bool ours_ = false;  // the quick menu was opened by us
    struct Destination { // BbAtlasTravelDestination, bbport src/runtime_atlas_state.h
        int32_t return_point;
        uint32_t unlock_flag, on[8], off[8];
        uint8_t on_count, off_count;
        float arrival[3];
    } to_{};
};
} // namespace ym
