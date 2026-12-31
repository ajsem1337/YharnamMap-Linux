// SPDX-License-Identifier: GPL-3.0-or-later
#include "game.h"
#include "block.h"
#include <dlfcn.h>
namespace ym {
template <class F> static F Host(const char *name) { return reinterpret_cast<F>(dlsym(RTLD_DEFAULT, name)); }
struct BbMapMenu {
    int supported, top_level, selected;
}; // bbport src/runtime_map.h
struct BbMapLocation {
    float x, y, z, yaw;
    uint32_t block;
    int valid;
};
int GameFlag(uint32_t id) {
    static const auto f = Host<int (*)(uint32_t)>("runtime_atlas_flag");
    return f ? f(id) : -1;
}
static bool Read(uintptr_t at, void *out, uint64_t n) {
    static const auto f = Host<int (*)(uintptr_t, void *, uint64_t)>("runtime_map_read"); // fails, never faults
    return f && f(at, out, n);
}
// Game version 1.09, image at 0x800000000: the menu manager holds the foe of each of the three boss bars, -1 for none.
bool GameBossFight() {
    if (GameFlag(9401) < 0) return false; // another version of the game: the addresses mean nothing
    uintptr_t man = 0;
    if (!Read(0x805562878, &man, sizeof man) || !man) return false;
    for (const uintptr_t bar : {0x165c, 0x1670, 0x1684})
        if (int32_t foe = -1; Read(man + bar, &foe, 4) && foe != -1) return true;
    return false;
}
bool GameTravelSupported() {
    static const auto f = Host<int (*)()>("runtime_atlas_travel_supported");
    static const bool all = Host<void *>("runtime_atlas_travel_request") &&
                            Host<void *>("runtime_atlas_travel_status") && Host<void *>("runtime_map_menu_state");
    return f && all && f();
}
static bool QuickMenu() {
    static const auto f = Host<int (*)(BbMapMenu *)>("runtime_map_menu_state");
    BbMapMenu m{};
    return f && f(&m) && m.top_level;
}
static int Status() {
    static const auto f = Host<int (*)()>("runtime_atlas_travel_status");
    return f ? f() : -1;
}
static bool InWorld() {
    static const auto f = Host<int (*)(BbMapLocation *)>("runtime_map_location");
    BbMapLocation l{};
    return f && f(&l) && l.valid;
}
void TravelRun::Start(const Lamp &l, float wx, float wy, float wz, uint64_t now) {
    to_ = {};
    to_.return_point = l.rp;
    to_.unlock_flag = l.flag;
    for (const uint32_t f : l.on) to_.on[to_.on_count++] = f;
    for (const uint32_t f : l.off) to_.off[to_.off_count++] = f;
    to_.arrival[0] = wx;
    to_.arrival[1] = wy;
    to_.arrival[2] = wz;
    since_ = now;
    why = "";
    ours_ = !QuickMenu();
    if (ours_) BlockPress(Press::Menu);
    s_ = ours_ ? State::Press : State::Menu;
}
TravelRun::State TravelRun::Fail(const char *w, uint64_t now) {
    why = w;
    BlockPress(Press::None);
    if (ours_ && QuickMenu()) { // what we opened, we close
        BlockPress(Press::Back);
        since_ = now;
        return s_ = State::Back;
    }
    s_ = State::Idle;
    return State::Failed;
}
TravelRun::State TravelRun::Step(uint64_t now) {
    const uint64_t t = now - since_;
    switch (s_) {
    case State::Press:
        if (t < 120) break;
        BlockPress(Press::None);
        s_ = State::Menu;
        [[fallthrough]];
    case State::Menu:
        if (QuickMenu()) {
            static const auto request = Host<int (*)(const Destination *)>("runtime_atlas_travel_request");
            if (!request || !request(&to_)) return Fail("refused", now);
            s_ = State::Queued;
            since_ = now;
        } else if (t > 2500)
            return Fail("menu", now);
        break;
    case State::Queued:
        if (const int q = Status(); q < 0 || t > 5000)
            return Fail("refused", now);
        else if (q >= 2) {
            s_ = State::Leaving;
            since_ = now;
        }
        break;
    case State::Leaving: // the map stays until the game's own loading screen takes over
        if (InWorld() && t < 900) break;
        s_ = State::Idle;
        return State::Arrived;
    case State::Back:
        if (t < 120) break;
        BlockPress(Press::None);
        s_ = State::Idle;
        return State::Failed;
    default: break;
    }
    return s_;
}
} // namespace ym
