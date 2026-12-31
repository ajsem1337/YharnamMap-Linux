// SPDX-License-Identifier: GPL-3.0-or-later
#include "game.h"
#include "block.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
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
template <class T> static bool Get(uintptr_t at, T &v) { return Read(at, &v, sizeof v); }
static uintptr_t Pointer(uintptr_t at) {
    uintptr_t p = 0;
    return at && Get(at, p) ? p : 0;
}
// The menu manager's open windows. The loading screen's is there until it has faded away, a second longer than
// the loading itself: the world runs under it already.
static bool LoadingScreen(uintptr_t man) {
    struct Windows {
        uint64_t at[8];
        uint32_t n;
        bool operator==(const Windows &) const = default;
    };
    static Windows seen{};
    static bool there = false;
    Windows w{};
    if (!Read(man + 0x1a78, &w, offsetof(Windows, n) + 4)) return true;
    w.n = std::min(w.n, 8u);
    std::fill(w.at + w.n, w.at + 8, 0);
    if (w == seen) return there; // looked into only when they change
    seen = w;
    there = false;
    for (uint32_t i = 0; i < w.n; ++i) there |= Pointer(w.at[i]) == 0x80539c460;
    return there;
}
// The same version: nothing of the game's own on the screen but its picture of the world. All of it is only read;
// what cannot be read counts as "no". Found in the game's code and compared with its screen.
static bool Playing() {
    if (BlockBusy() || BlockGameMenu()) return false;
    int32_t menu[10]{}; // the menu manager from +0x54: a menu's state; +0x58 a talk; +0x78 a question
    const uintptr_t man = Pointer(0x805562878);
    if (!man || !Get(man + 0x54, menu)) return false;
    if (menu[0] || menu[1] || menu[9]) return false;
    if (LoadingScreen(man)) return false;
    uint8_t in_save = 0;
    if (const uintptr_t flow = Pointer(0x805580e38);
        !flow || !Get(flow + 0xb11, in_save) || !in_save || Pointer(flow + 0xa88)) // the title; a menu's window
        return false;
    uint8_t loading = 1, in_game[2]{};
    if (!Get(0x80556286b, loading) || loading) return false; // CSNowLoadingHelper: the update of the world runs
    if (const uintptr_t h = Pointer(0x80553e8b8); !h || !Get(h + 0x50, in_game) || !(in_game[0] | in_game[1]))
        return false;
    uint8_t cutscene = 1; // SprjRemo's manager: one runs, or waits to
    const uintptr_t remo = Pointer(Pointer(0x805540058) + 8);
    return remo && Get(remo + 0x168, cutscene) && !(cutscene & 1) && !Pointer(remo + 0xf8);
}
static Echoes LostEchoes() {
    struct {
        float x, y, z, more[11];
        int32_t echoes;
        uint32_t block;
    } r;
    static_assert(offsetof(decltype(r), echoes) == 0x38);
    const uintptr_t data = Pointer(0x80553b130);
    uint8_t left = 0;
    if (!data || !Get(data + 0x28, left) || !left || !Get(Pointer(data + 0x30), r) || r.echoes <= 0 ||
        !std::isfinite(r.x + r.y + r.z))
        return {};
    return {true, r.block, r.x, r.y, r.z};
}
bool GameLook(Look &l) {
    static const auto where = Host<int (*)(BbMapLocation *)>("runtime_map_location");
    static bool known = false; // the version stays what it is
    if (!where || !(known = known || GameFlag(9401) >= 0) || !Playing()) return false;
    float to[3]; // where the camera looks, in the world
    const uintptr_t view = Pointer(Pointer(0x80553e8f8) + 8);
    if (!view || !Get(view + 0x30, to) || !std::isfinite(to[0]) || !std::isfinite(to[2]) ||
        std::hypot(to[0], to[2]) < 1e-3f)
        return false;
    BbMapLocation p{};
    if (!where(&p) || !p.valid) return false;
    l.me = {true, p.block, p.x, p.y, p.z, p.yaw};
    l.heading = Compass::Bearing(-to[2], -to[0]);
    static Echoes lost; // they stay where they are: four looks a second are enough
    static std::chrono::steady_clock::time_point looked;
    if (const auto now = std::chrono::steady_clock::now(); now - looked > std::chrono::milliseconds(250)) {
        looked = now;
        lost = LostEchoes();
    }
    l.echoes = lost;
    return true;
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
