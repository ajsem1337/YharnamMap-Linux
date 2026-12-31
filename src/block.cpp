// SPDX-License-Identifier: GPL-3.0-or-later
#include "block.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <elf.h>
#include <fstream>
#include <string>
#include <link.h>
#include <mutex>
#include <sys/mman.h>
#include <unistd.h>
namespace ym {
static std::atomic<bool> open_{false}, drain_{false};
static std::atomic<uint32_t> mouse_drain_{0};
static bool view_on;
static decltype(&SDL_GetKeyboardState) keys;
static decltype(&SDL_GetMouseState) mouse;
static decltype(&SDL_GetGamepadButton) button;
static decltype(&SDL_GetGamepadAxis) axis;
static decltype(&SDL_GetGamepadID) pad_id;
static decltype(&SDL_GetTicks) ticks;
static bool none[SDL_SCANCODE_COUNT]{};     // what a poll of the keyboard gets while the map is open
static std::atomic<int> pressed_button{-1}; // BlockPress
static std::atomic<Uint64> pad_polled{0};   // when bbport last looked at a gamepad
// One gamepad, kept from its events. SDL holds its joystick lock while it sends them, and a poll takes the
// same lock: a poll never sees a press whose event was not handled here yet. So: never call SDL under `m`.
struct Slot {
    SDL_JoystickID id = 0;
    uint32_t down = 0, taken = 0, drain = 0;
    Sint16 ax[6]{};
    uint8_t drain_ax = 0;
    bool pending = false;
    Uint64 since = 0, tap = 0;
}; // View: down, not yet known to be a tap or a hold
static std::mutex m;
static std::vector<Slot> slots;
static constexpr uint32_t VIEW = 1u << SDL_GAMEPAD_BUTTON_BACK,
                          SIDES = 1u << SDL_GAMEPAD_BUTTON_DPAD_LEFT | 1u << SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
static constexpr Uint64 kHold = 350, kTap = 60; // ms: a View held this long is the game's; the least it is seen for
static Slot *Get(SDL_JoystickID id) {
    for (Slot &s : slots)
        if (s.id == id) return &s;
    return nullptr;
}
static bool Away(const Slot &s, int part) {
    return part < 2 ? std::hypot(float(s.ax[part * 2]), float(s.ax[part * 2 + 1])) > 7000 : s.ax[part + 2] > 3000;
}
// After closing, the key that closed the map (Esc) stays unseen until every key is up.
static const bool *SDLCALL Keys(int *n) {
    const bool *k = keys(n);
    if (open_) return none;
    if (drain_) {
        if (k && std::memchr(k, 1, SDL_SCANCODE_COUNT)) return none;
        drain_ = false;
    }
    return k;
}
static SDL_MouseButtonFlags SDLCALL Mouse(float *x, float *y) {
    const auto b = mouse(x, y);
    if (open_) return 0;
    mouse_drain_ &= b;
    return b & ~mouse_drain_;
}
// The value and the slot must be of the same moment: with an event in between (B let go: no longer held back,
// but read as pressed just before) the read is made again.
static std::atomic<uint32_t> events{0};
template <class V, class Read, class Judge> static V Same(SDL_Gamepad *g, Read read, Judge judge) {
    const SDL_JoystickID id = pad_id(g);
    const Uint64 now = ticks();
    for (int i = 0; i < 16; ++i) {
        const uint32_t n = events;
        const V v = read();
        if (open_) return V(0);
        std::lock_guard l(m);
        if (n != events) continue;
        if (open_) return V(0);
        const Slot *s = Get(id);
        return s ? judge(*s, v, now) : v;
    }
    return V(0);
}
static bool SDLCALL Button(SDL_Gamepad *g, SDL_GamepadButton b) {
    pad_polled = ticks();
    if (open_ && b == pressed_button) return true;
    if (b < 0 || b >= 30) return !open_ && button(g, b);
    return Same<bool>(
        g, [&] { return button(g, b); },
        [&](const Slot &s, bool v, Uint64 now) {
            const uint32_t bit = 1u << b;
            if (s.drain & bit) return false;
            if (bit == VIEW) {
                if (s.pending) return v && now - s.since >= kHold;
                if (now < s.tap) return true;
            }
            return v;
        });
}
static Sint16 SDLCALL Axis(SDL_Gamepad *g, SDL_GamepadAxis a) {
    if (a < 0 || a > 5) return open_ ? Sint16(0) : axis(g, a);
    return Same<Sint16>(
        g, [&] { return axis(g, a); },
        [&](const Slot &s, Sint16 v, Uint64) { return (s.drain_ax >> (a < 4 ? a / 2 : a - 2) & 1) ? Sint16(0) : v; });
}
bool BlockBusy() {
    static const auto f = reinterpret_cast<int (*)()>(dlsym(RTLD_DEFAULT, "bbgpu_overlay_captures_input"));
    return f && f();
}
bool BlockGameMenu() {
    static const auto f = reinterpret_cast<int (*)()>(dlsym(RTLD_DEFAULT, "bbgpu_pointer_wanted"));
    return f && f();
}
bool BlockIsOpen() { return open_; }
// The key of an input in bbport.ini ("key.options=Escape"), else bbport's default for it.
static SDL_Scancode OptionsKey(Press p) {
    static decltype(&SDL_GetScancodeFromName) scan =
        reinterpret_cast<decltype(scan)>(dlsym(RTLD_DEFAULT, "SDL_GetScancodeFromName"));
    const char *path = getenv("BB_CONFIG"), *home = getenv("HOME");
    std::ifstream f(path && *path ? std::string(path)
                                  : std::string(home ? home : "") + "/.local/share/bbport/bbport.ini");
    bool classic = false;
    SDL_Scancode options = SDL_SCANCODE_UNKNOWN, circle = SDL_SCANCODE_UNKNOWN;
    const auto key = [&](const std::string &v) {
        return scan ? scan(v.substr(0, v.find(',')).c_str()) : SDL_SCANCODE_UNKNOWN;
    };
    for (std::string l; std::getline(f, l);) {
        if (l == "keyboard_layout=classic") classic = true;
        if (l.starts_with("key.options=")) options = key(l.substr(12));
        if (l.starts_with("key.circle=")) circle = key(l.substr(11));
    }
    if (options == SDL_SCANCODE_UNKNOWN) options = classic ? SDL_SCANCODE_RETURN : SDL_SCANCODE_ESCAPE;
    if (circle == SDL_SCANCODE_UNKNOWN) circle = classic ? SDL_SCANCODE_LSHIFT : options; // Escape goes back in a menu
    return p == Press::Menu ? options : circle;
}
void BlockPress(Press p) {
    static SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
    pressed_button = -1;
    none[key] = false;
    if (p == Press::None) return;
    static const auto bound = reinterpret_cast<int (*)(const char *)>(dlsym(RTLD_DEFAULT, "runtime_pad_button"));
    const int b = bound ? bound(p == Press::Menu ? "options" : "circle")
                        : int(p == Press::Menu ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_EAST);
    if (b >= 0 && ticks && ticks() - pad_polled < 500)
        pressed_button = b;
    else
        none[key = OptionsKey(p)] = true;
}
PadEvent BlockPad(const SDL_Event &e) {
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
        std::lock_guard l(m);
        std::erase_if(slots, [&](const Slot &s) { return s.id == e.gdevice.which; });
        return {true, false};
    }
    const bool is_axis = e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
    if (!is_axis && e.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.type != SDL_EVENT_GAMEPAD_BUTTON_UP)
        return {true, false};
    const bool on = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN, busy = on && !is_axis &&
                                                                    e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK &&
                                                                    !open_ && (BlockBusy() || BlockGameMenu());
    const Uint64 now = ticks();
    const SDL_JoystickID id = is_axis ? e.gaxis.which : e.gbutton.which;
    std::lock_guard l(m);
    ++events;
    Slot *s = Get(id);
    if (!s) {
        slots.push_back({});
        s = &slots.back();
        s->id = id;
    }
    if (is_axis) {
        if (e.gaxis.axis > 5) return {true, false};
        s->ax[e.gaxis.axis] = e.gaxis.value;
        for (int i = 0; i < 4; ++i)
            if (!Away(*s, i)) s->drain_ax &= ~(1u << i);
        return {!open_, false};
    }
    if (e.gbutton.button >= 30) return {!open_, false};
    const uint32_t bit = 1u << e.gbutton.button;
    bool fire = false;
    if (on) {
        s->down |= bit;
        if (!open_ && view_on) {
            if (bit == VIEW) {
                s->tap = 0;
                s->pending = !busy;
                s->since = now;
            }
            if (bit & SIDES) s->pending = false;
        } // View + left/right: bbport's gestures and personal effects, at once
        if (open_) {
            s->taken |= bit;
            return {false, false};
        }
        return {true, false};
    }
    s->down &= ~bit;
    s->drain &= ~bit;
    if (bit == VIEW && s->pending) {
        s->pending = false;
        if (now - s->since >= kHold)
            s->tap = now + kTap;
        else if (!open_)
            fire = true;
    }
    if (fire) {
        open_ = true;
        for (Slot &x : slots) {
            x.pending = false;
            x.tap = 0;
        }
    }
    const bool mine = s->taken & bit;
    s->taken &= ~bit;
    return {!mine, fire}; // let go: seen where the press was seen
}
std::vector<PadNow> BlockPads() {
    std::lock_guard l(m);
    std::vector<PadNow> r;
    for (const Slot &s : slots) {
        PadNow p{s.id, s.down, {}};
        for (int i = 0; i < 6; ++i) p.axes[i] = std::clamp(s.ax[i] / 32767.f, -1.f, 1.f);
        r.push_back(p);
    }
    return r;
}
void BlockSet(bool o) {
    if (!o) BlockPress(Press::None);
    const uint32_t held = o || !mouse ? 0 : mouse(nullptr, nullptr);
    std::lock_guard l(m);
    if (o == open_) return;
    if (o)
        for (Slot &s : slots) {
            s.pending = false;
            s.tap = 0;
        }
    else {
        drain_ = true;
        mouse_drain_ = held;
        for (Slot &s : slots) {
            s.drain = s.down;
            s.drain_ax = 0;
            for (int i = 0; i < 4; ++i)
                if (Away(s, i)) s.drain_ax |= uint8_t(1u << i);
        }
    }
    open_ = o;
}
struct Hook {
    const char *name;
    void *to;
    int found;
};
struct Imports {
    const char *object; // part of its path; null: the main program, which comes first
    Hook *hooks;
};
static int Patch(dl_phdr_info *i, size_t, void *u) {
    const auto [object, hooks] = *static_cast<Imports *>(u);
    if (object && !std::strstr(i->dlpi_name, object)) return 0;
    const ElfW(Dyn) *dyn = nullptr;
    uintptr_t ro = 0, ro_end = 0;
    for (int p = 0; p < i->dlpi_phnum; ++p) {
        const auto &h = i->dlpi_phdr[p];
        if (h.p_type == PT_DYNAMIC) dyn = reinterpret_cast<const ElfW(Dyn) *>(i->dlpi_addr + h.p_vaddr);
        if (h.p_type == PT_GNU_RELRO) {
            ro = i->dlpi_addr + h.p_vaddr;
            ro_end = ro + h.p_memsz;
        }
    }
    if (!dyn) return 1;
    const auto at = [&](uintptr_t v) { return v < i->dlpi_addr ? v + i->dlpi_addr : v; };
    uintptr_t sym = 0, str = 0, rel[2]{};
    size_t len[2]{};
    bool rela = true;
    for (; dyn->d_tag != DT_NULL; ++dyn) switch (dyn->d_tag) {
        case DT_SYMTAB: sym = at(dyn->d_un.d_ptr); break;
        case DT_STRTAB: str = at(dyn->d_un.d_ptr); break;
        case DT_RELA: rel[0] = at(dyn->d_un.d_ptr); break;
        case DT_RELASZ: len[0] = dyn->d_un.d_val; break;
        case DT_JMPREL: rel[1] = at(dyn->d_un.d_ptr); break;
        case DT_PLTRELSZ: len[1] = dyn->d_un.d_val; break;
        case DT_PLTREL: rela = dyn->d_un.d_val == DT_RELA; break;
        }
    if (!sym || !str || !rela) return 1;
    const uintptr_t page = uintptr_t(sysconf(_SC_PAGESIZE));
    for (int t = 0; t < 2; ++t)
        for (size_t n = 0; rel[t] && n < len[t] / sizeof(ElfW(Rela)); ++n) {
            const auto &r = reinterpret_cast<const ElfW(Rela) *>(rel[t])[n];
            const auto type = ELF64_R_TYPE(r.r_info);
            if (type != R_X86_64_GLOB_DAT && type != R_X86_64_JUMP_SLOT && type != R_X86_64_64) continue;
            const char *name = reinterpret_cast<const char *>(str) +
                               reinterpret_cast<const ElfW(Sym) *>(sym)[ELF64_R_SYM(r.r_info)].st_name;
            for (Hook *h = hooks; h->name; ++h)
                if (!std::strcmp(h->name, name)) {
                    const uintptr_t a = i->dlpi_addr + r.r_offset, p = a & ~(page - 1);
                    if (mprotect(reinterpret_cast<void *>(p), page, PROT_READ | PROT_WRITE)) continue;
                    __atomic_store_n(reinterpret_cast<void **>(a), h->to, __ATOMIC_RELEASE);
                    ++h->found;
                    if (p >= ro && p + page <= ro_end) mprotect(reinterpret_cast<void *>(p), page, PROT_READ);
                }
        }
    return 1;
}
bool BlockInstall(void *s, bool view) {
    pad_id = reinterpret_cast<decltype(pad_id)>(dlsym(s, "SDL_GetGamepadID"));
    ticks = reinterpret_cast<decltype(ticks)>(dlsym(s, "SDL_GetTicks"));
    keys = reinterpret_cast<decltype(keys)>(dlsym(s, "SDL_GetKeyboardState"));
    mouse = reinterpret_cast<decltype(mouse)>(dlsym(s, "SDL_GetMouseState"));
    button = reinterpret_cast<decltype(button)>(dlsym(s, "SDL_GetGamepadButton"));
    axis = reinterpret_cast<decltype(axis)>(dlsym(s, "SDL_GetGamepadAxis"));
    if (!keys || !mouse || !button || !axis || !pad_id || !ticks) return false;
    Hook h[] = {{"SDL_GetKeyboardState", reinterpret_cast<void *>(Keys), 0},
                {"SDL_GetMouseState", reinterpret_cast<void *>(Mouse), 0},
                {"SDL_GetGamepadButton", reinterpret_cast<void *>(Button), 0},
                {"SDL_GetGamepadAxis", reinterpret_cast<void *>(Axis), 0},
                {nullptr, nullptr, 0}};
    Imports main{nullptr, h};
    dl_iterate_phdr(Patch, &main);
    for (Hook *x = h; x->name; ++x)
        if (!x->found) return false;
    view_on = view;
    return true;
}
bool BlockAtlas(void (*open)()) {
    Hook h[] = {{"_ZN5BbMap12OpenFromMenuEv", reinterpret_cast<void *>(open), 0}, {nullptr, nullptr, 0}};
    Imports gpu{"libbbgpu", h};
    dl_iterate_phdr(Patch, &gpu);
    return h->found;
}
} // namespace ym
