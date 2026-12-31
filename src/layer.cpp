// SPDX-License-Identifier: GPL-3.0-or-later
// VK_LAYER_YHARNAM_map: the map over the game's picture. It changes no file of the
// game: the position is asked from bbport's own reader (Hunter's Atlas, runtime_map_location).
// Any failure switches the map off and leaves the game's presents as they are.
#include "gfx.h"
#include "block.h"
#include "game.h"
#include <vulkan/vk_layer.h>
#include <SDL3/SDL.h>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <future>
#include <map>
#include <mutex>
#include <unordered_map>
#include <utility>
using namespace ym;
#define EXPORT extern "C" __attribute__((visibility("default")))
static void Log(const char *f, ...) { // stderr (the launcher's journal) and YHARNAM_MAP_LOG
    char t[512];
    va_list a;
    va_start(a, f);
    std::vsnprintf(t, sizeof t, f, a);
    va_end(a);
    std::fprintf(stderr, "yharnam-map: %s\n", t);
    static FILE *o = [] {
        const char *p = getenv("YHARNAM_MAP_LOG");
        return p && *p ? std::fopen(p, "we") : nullptr;
    }();
    if (o) {
        std::fprintf(o, "%s\n", t);
        std::fflush(o);
    }
}
static std::string Env(const char *n, const std::string &d) {
    const char *v = getenv(n);
    return v && *v ? v : d;
}

// --- input: SDL's event filter. Closed, only the map's key is taken; open, keyboard and mouse are the map's.
struct Sdl {
    void *lib = nullptr;
    decltype(&SDL_SetEventFilter) set = nullptr;
    decltype(&SDL_GetEventFilter) get = nullptr;
    decltype(&SDL_WasInit) was = nullptr;
    decltype(&SDL_GetScancodeFromName) scan = nullptr;
    decltype(&SDL_GetWindowFromID) window = nullptr;
    decltype(&SDL_GetWindowRelativeMouseMode) relative = nullptr;
    decltype(&SDL_GetWindowPixelDensity) density = nullptr;
    decltype(&SDL_TextInputActive) typing = nullptr;
} sdl;
static SDL_EventFilter old_filter;
static void *old_user;
static SDL_Scancode map_key = SDL_SCANCODE_N;
static std::atomic<bool> is_open{false}, usable{false};
static std::atomic<int> toggles{0};
static std::mutex input_lock;
static std::vector<SDL_Event> input;
static std::atomic<bool> by_pad{false};
static bool eaten[SDL_SCANCODE_COUNT]; // keys whose press the map took (window thread)
// One map: whatever asks bbport for Hunter's Atlas gets this one. Atlas itself stays on, for the position, the
// flags and the travel; if this map cannot be shown, Atlas opens as it always did.
static void (*atlas_open)(), (*atlas_close)();
static bool (*atlas_is_open)(), (*atlas_by_pad)();
static bool SDLCALL Filter(void *, SDL_Event *e) {
    if (usable && e->type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && e->type <= SDL_EVENT_GAMEPAD_REMOVED) {
        const PadEvent p = BlockPad(*e);
        if (p.fired) {
            by_pad = true;
            ++toggles;
        }
        if (BlockIsOpen() && e->type <= SDL_EVENT_GAMEPAD_BUTTON_UP) {
            std::lock_guard l(input_lock);
            if (input.size() < 2048) input.push_back(*e);
        }
        return p.pass && (old_filter ? old_filter(old_user, e) : true);
    }
    const bool key = e->type == SDL_EVENT_KEY_DOWN || e->type == SDL_EVENT_KEY_UP;
    const SDL_Scancode c = key ? e->key.scancode : SDL_SCANCODE_UNKNOWN;
    const bool known = c > 0 && c < SDL_SCANCODE_COUNT;
    const bool mine = key && known && eaten[c];
    static bool opener = false; // M, Atlas's key: it opens this map; in the map it is another key's work
    if (opener && c == SDL_SCANCODE_M && (e->key.repeat || !e->key.down)) {
        if (!e->key.down) opener = eaten[c] = false;
        return false;
    }
    if (mine && !e->key.down) eaten[c] = false;
    if (mine && !is_open && (!e->key.down || e->key.repeat))
        return false; // let go after the map closed: still the map's
    const bool atlas = c == SDL_SCANCODE_M && !is_open && atlas_is_open;
    if (usable && key && (c == map_key || atlas) && !sdl.typing(sdl.window(e->key.windowID)) &&
        (is_open || !BlockBusy())) {
        if (e->key.down) {
            eaten[c] = true;
            if (atlas && c != map_key) opener = true;
            if (!e->key.repeat) {
                by_pad = false;
                ++toggles;
            }
        }
        return false;
    }
    if (is_open && (key || e->type == SDL_EVENT_TEXT_INPUT ||
                    (e->type >= SDL_EVENT_MOUSE_MOTION && e->type <= SDL_EVENT_MOUSE_WHEEL))) {
        if (key && e->key.down && known) eaten[c] = true;
        std::lock_guard l(input_lock);
        if (input.size() < 2048) input.push_back(*e);
        return key && !e->key.down && !mine; // pressed before the map: its release is the game's
    }
    return old_filter ? old_filter(old_user, e) : true;
}
static void OpenFromMenu() { // the tile, on the game's pad thread or the window's
    if (!usable) return atlas_open();
    if (is_open) return;
    by_pad = atlas_by_pad && atlas_by_pad();
    ++toggles;
}
static void HookAtlas() {
    const auto f = [](auto &p, const char *n) {
        p = reinterpret_cast<std::remove_reference_t<decltype(p)>>(dlsym(RTLD_DEFAULT, n));
        return p != nullptr;
    };
    f(atlas_by_pad, "_ZN11BbAtlasMenu20UsesControllerGlyphsEv");
    if (!f(atlas_open, "_ZN5BbMap12OpenFromMenuEv") || !BlockAtlas(OpenFromMenu))
        Log("the Map tile is not where it was in this version");
    if (!f(atlas_is_open, "_ZN5BbMap6IsOpenEv") || !f(atlas_close, "_ZN5BbMap5CloseEv")) atlas_is_open = nullptr;
}
static void HookInput() {
    static bool done = false;
    if (done) return;
    if (!sdl.lib) {
        sdl.lib = dlopen("libSDL3.so.0", RTLD_NOW | RTLD_NOLOAD);
        if (!sdl.lib) return;
        auto f = [](auto &p, const char *n) {
            p = reinterpret_cast<std::remove_reference_t<decltype(p)>>(dlsym(sdl.lib, n));
            return p != nullptr;
        };
        if (!f(sdl.set, "SDL_SetEventFilter") || !f(sdl.get, "SDL_GetEventFilter") || !f(sdl.was, "SDL_WasInit") ||
            !f(sdl.scan, "SDL_GetScancodeFromName") || !f(sdl.window, "SDL_GetWindowFromID") ||
            !f(sdl.relative, "SDL_GetWindowRelativeMouseMode") || !f(sdl.density, "SDL_GetWindowPixelDensity") ||
            !f(sdl.typing, "SDL_TextInputActive")) {
            Log("this SDL lacks a function; no input");
            done = true;
            return;
        }
    }
    if (!sdl.was(SDL_INIT_VIDEO)) return;
    const std::string k = Env("YHARNAM_MAP_KEY", "N");
    if (const SDL_Scancode s = sdl.scan(k.c_str()))
        map_key = s;
    else
        Log("unknown key %s, using N", k.c_str());
    if (!sdl.get(&old_filter, &old_user)) {
        old_filter = nullptr;
        old_user = nullptr;
    }
    done = true;
    const bool view = Env("YHARNAM_MAP_PAD", "1") != "0";
    if (!BlockInstall(sdl.lib, view)) {
        Log("cannot hold the game's input back in this version: off");
        return;
    }
    sdl.set(Filter, nullptr);
    HookAtlas();
    usable = true;
    Log("ready, key %s%s", k.c_str(), view ? ", gamepad View" : "");
}
static ImGuiKey Key(SDL_Scancode s) {
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return ImGuiKey(ImGuiKey_A + (s - SDL_SCANCODE_A));
    switch (s) {
    case SDL_SCANCODE_ESCAPE: return ImGuiKey_Escape;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return ImGuiKey_Enter;
    case SDL_SCANCODE_SPACE: return ImGuiKey_Space;
    case SDL_SCANCODE_TAB: return ImGuiKey_Tab;
    case SDL_SCANCODE_LEFT: return ImGuiKey_LeftArrow;
    case SDL_SCANCODE_RIGHT: return ImGuiKey_RightArrow;
    case SDL_SCANCODE_UP: return ImGuiKey_UpArrow;
    case SDL_SCANCODE_DOWN: return ImGuiKey_DownArrow;
    default: return ImGuiKey_None;
    }
}
// Each gamepad has its reader; the one in use leads. Another takes over only after a pause, as one pad can show twice
// (Steam).
static PadFrame FeedPads(const std::vector<SDL_Event> &q, bool opened) {
    static std::map<SDL_JoystickID, PadReader> pads;
    static SDL_JoystickID active;
    static std::chrono::steady_clock::time_point seen;
    const auto now = std::chrono::steady_clock::now();
    if (opened) {
        pads.clear();
        active = 0;
        for (const PadNow &p : BlockPads()) pads[p.id].Open(p.down, p.axes);
    }
    for (const SDL_Event &e : q) {
        if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION)
            pads[e.gaxis.which].Axis(e.gaxis.axis, std::clamp(e.gaxis.value / 32767.f, -1.f, 1.f));
        else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP)
            pads[e.gbutton.which].Button(e.gbutton.button, e.gbutton.down);
    }
    PadFrame out;
    for (auto &[id, r] : pads) {
        const PadFrame f = r.Take();
        if (!f.used) continue;
        if (id != active) {
            if (active && now - seen < std::chrono::milliseconds(500)) continue;
            active = id;
        }
        seen = now;
        out = f;
    }
    return out;
}
static void FeedInput(MapView &view, float w, float h, bool opened) {
    static ImVec2 m;
    ImGuiIO &io = ImGui::GetIO();
    std::vector<SDL_Event> q;
    {
        std::lock_guard l(input_lock);
        q.swap(input);
    }
    if (opened) {
        m = {w * .5f, h * .5f};
        io.ClearInputKeys();
        io.ClearInputMouse();
        q.clear();
        io.AddMousePosEvent(m.x, m.y);
        view.UsePad(by_pad);
    }
    view.Pad(FeedPads(q, opened));
    for (const SDL_Event &e : q) switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (const ImGuiKey k = Key(e.key.scancode)) io.AddKeyEvent(k, e.key.down);
            break;
        case SDL_EVENT_MOUSE_MOTION: {
            SDL_Window *win = sdl.window(e.motion.windowID);
            const float d = win ? sdl.density(win) : 1;
            if (win && !sdl.relative(win))
                m = {e.motion.x * d, e.motion.y * d};
            else {
                m.x += e.motion.xrel * d;
                m.y += e.motion.yrel * d;
            }
            m.x = std::clamp(m.x, 0.f, w);
            m.y = std::clamp(m.y, 0.f, h);
            io.AddMousePosEvent(m.x, m.y);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.button <= 3)
                io.AddMouseButtonEvent(e.button.button == 1 ? 0 : e.button.button == 3 ? 1 : 2, e.button.down);
            break;
        case SDL_EVENT_MOUSE_WHEEL: io.AddMouseWheelEvent(e.wheel.x, e.wheel.y); break;
        }
}
// --- the hunter, from the program the layer is loaded in
struct BbMapLocation {
    float x, y, z, yaw;
    uint32_t block;
    int valid;
}; // bbport src/runtime_map.h
static Player Hunter() {
    static const auto fn = reinterpret_cast<int (*)(BbMapLocation *)>(dlsym(RTLD_DEFAULT, "runtime_map_location"));
    static bool told = false;
    if (!fn && !told) {
        told = true;
        Log("no runtime_map_location here: the map opens without the hunter");
    }
    BbMapLocation l{};
    Player p;
    if (fn && fn(&l) && l.valid) p = {true, l.block, l.x, l.y, l.z, l.yaw};
    return p;
}
// --- Vulkan
struct Inst {
    VkInstance i;
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkDestroyInstance destroy;
};
struct Swap {
    VkFormat f;
    VkColorSpaceKHR cs;
    VkExtent2D e;
    Gfx::Target t, over; // the map's, and the compass's
    std::vector<VkImageView> v;
    std::vector<VkFramebuffer> fb;
    std::vector<VkCommandBuffer> cb;
    std::vector<VkFence> fence;
    std::vector<VkSemaphore> done;
};
struct Dev {
    VkDevice d;
    VkPhysicalDevice pd;
    Inst inst;
    PFN_vkGetDeviceProcAddr gdpa;
    PFN_vkSetDeviceLoaderData set_data;
    PFN_vkDestroyDevice destroy;
    PFN_vkGetDeviceQueue queue;
    PFN_vkGetDeviceQueue2 queue2;
    PFN_vkCreateSwapchainKHR mk;
    PFN_vkDestroySwapchainKHR rm;
    PFN_vkGetSwapchainImagesKHR images;
    PFN_vkQueuePresentKHR present;
    PFN_vkAllocateCommandBuffers alloc;
    std::vector<VkQueueFamilyProperties> fam;
    std::unordered_map<VkSwapchainKHR, Swap> swaps;
    // The data is read on a thread of its own when the compass is on, else when the map is first opened.
    enum class Stage { Idle, Reading, Read, Ready, Failed } stage = Stage::Idle;
    std::unique_ptr<MapData> data;
    std::future<bool> reading;
    Pins pins; // until there is a view to hold them
    bool pins_read = false;
    bool sheets = false;
    Compass compass;
    bool compass_off = false; // after a failure
    std::unique_ptr<MapView> view;
    std::unique_ptr<Gfx> gfx;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkQueue used = VK_NULL_HANDLE;
    std::chrono::steady_clock::time_point last;
};
static std::recursive_mutex lock;
static std::unordered_map<void *, Inst> insts;
static std::unordered_map<void *, std::unique_ptr<Dev>> devs;
static std::unordered_map<VkQueue, uint32_t> queues;
static void *K(void *h) { return *static_cast<void **>(h); } // the loader's table: shared by a device and its queues
static Dev *Find(void *h) {
    std::lock_guard l(lock);
    auto i = devs.find(K(h));
    return i == devs.end() ? nullptr : i->second.get();
}
// Command buffers the layer makes itself: the layers below need the loader's mark in them.
static VKAPI_ATTR VkResult VKAPI_CALL Allocate(VkDevice d, const VkCommandBufferAllocateInfo *a, VkCommandBuffer *c) {
    Dev *x = Find(d);
    const VkResult r = x->alloc(d, a, c);
    if (r == VK_SUCCESS && x->set_data)
        for (uint32_t i = 0; i < a->commandBufferCount; ++i) x->set_data(d, c[i]);
    return r;
}
static PFN_vkVoidFunction Load(const char *n, void *u) {
    Dev *d = static_cast<Dev *>(u);
    if (!std::strcmp(n, "vkAllocateCommandBuffers")) return reinterpret_cast<PFN_vkVoidFunction>(Allocate);
    if (std::strncmp(n, "vkGetPhysicalDevice", 19) && std::strncmp(n, "vkEnumerate", 11) &&
        std::strcmp(n, "vkDestroySurfaceKHR"))
        if (auto f = d->gdpa(d->d, n)) return f;
    return d->inst.gipa(d->inst.i, n);
}

static void DropSwap(Dev &d, Swap &s) {
    Gfx *g = d.gfx.get();
    if (!g || s.fb.empty()) return;
    g->WaitForFences(d.d, uint32_t(s.fence.size()), s.fence.data(), VK_TRUE, 1000000000ull);
    if (d.used) g->QueueWaitIdle(d.used);
    for (auto x : s.fb) g->DestroyFramebuffer(d.d, x, nullptr);
    for (auto x : s.v) g->DestroyImageView(d.d, x, nullptr);
    for (auto x : s.fence) g->DestroyFence(d.d, x, nullptr);
    for (auto x : s.done) g->DestroySemaphore(d.d, x, nullptr);
    g->DropTarget(s.t);
    g->DropTarget(s.over);
    s.fb.clear();
    s.v.clear();
    s.fence.clear();
    s.done.clear();
    s.cb.clear();
}
// The names' language as the map's files call it, from the system's.
static const char *Language() {
    const std::string l = Env("LC_ALL", Env("LC_MESSAGES", Env("LANG", "")));
    static const char *known[][2] = {{"pt_BR", "porbr"}, {"zh_TW", "zhotw"}, {"zh", "zhocn"}, {"pl", "polpl"},
                                     {"de", "deude"},    {"fr", "frafr"},    {"it", "itait"}, {"es_ES", "spaes"},
                                     {"es", "spaar"},    {"pt", "porpt"},    {"ru", "rusru"}, {"ja", "jpnjp"},
                                     {"ko", "korkr"},    {"nl", "nldnl"},    {"da", "dandk"}, {"sv", "swese"},
                                     {"nb", "norno"},    {"fi", "finfi"},    {"tr", "turtr"}, {"en_GB", "enggb"}};
    for (const auto &k : known)
        if (l.starts_with(k[0])) return k[1];
    return "engus";
}
static void ReadPins(Dev &d) { // once
    if (d.pins_read) return;
    d.pins_read = true;
    if (!d.pins.Load(Env("YHARNAM_MAP_STATE",
                         Env("XDG_DATA_HOME", Env("HOME", ".") + "/.local/share") + "/yharnam-map/pins.json")))
        Log("markers put aside, the file cannot be read: %s", d.pins.error.c_str());
}
static void ReadData(Dev &d) {
    d.data = std::make_unique<MapData>();
    d.stage = Dev::Stage::Reading;
    d.reading =
        std::async(std::launch::async, [m = d.data.get(), dir = Env("YHARNAM_MAP_DATA", ""),
                                        lang = Env("YHARNAM_MAP_LANG", Language())] { return m->Load(dir, lang); });
}
// Everything but the sheets. wait: now; otherwise false until the data has been read.
static bool Start(Dev &d, VkQueue q, uint32_t family, bool wait) {
    using Stage = Dev::Stage;
    if (d.stage == Stage::Ready) return true;
    if (d.stage == Stage::Failed) return false;
    if (d.stage == Stage::Idle) ReadData(d);
    if (d.stage == Stage::Reading) {
        if (!wait && d.reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        d.stage = d.reading.get() ? Stage::Read : Stage::Failed;
        if (d.stage == Stage::Failed) {
            Log("%s", d.data->error.c_str());
            return false;
        }
    }
    const auto t = std::chrono::steady_clock::now();
    d.stage = Stage::Failed; // until all of it is there
    const std::string art =
        Env("YHARNAM_MAP_FONTS", Env("BB_MAP_ART_DIR", Env("HOME", ".") + "/.local/share/bbport/navigation-map/art"));
    d.view = std::make_unique<MapView>(*d.data, Env("YHARNAM_MAP_LANG", Language()) == "polpl");
    ReadPins(d);
    d.view->pins = std::move(d.pins);
    d.view->Bind();
    d.gfx = std::make_unique<Gfx>();
    if (!d.gfx->Init({d.inst.i, d.pd, d.d, q, family, VK_API_VERSION_1_1, Load, &d}, *d.data, *d.view,
                     art + "/native-font.ttf", art + "/fallback.ttf", 8)) {
        Log("%s", d.gfx->error.c_str());
        return false;
    }
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    ci.queueFamilyIndex = family;
    if (d.gfx->CreateCommandPool(d.d, &ci, nullptr, &d.pool)) return false;
    d.used = q;
    d.stage = Stage::Ready;
    Log("started in %.0f ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    return true;
}
static bool MakeSwap(Dev &d, VkSwapchainKHR sc, Swap &s) {
    Gfx &g = *d.gfx;
    if (!g.MakeTarget(s.f, s.cs, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, s.t) ||
        !g.MakeTarget(s.f, s.cs, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, s.over, true)) {
        Log("%s", g.error.c_str());
        return false;
    }
    uint32_t n = 0;
    d.images(d.d, sc, &n, nullptr);
    std::vector<VkImage> im(n);
    if (d.images(d.d, sc, &n, im.data()) < 0 || !n) return false;
    s.cb.resize(n);
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = d.pool;
    ca.commandBufferCount = n;
    if (g.AllocateCommandBuffers(d.d, &ca, s.cb.data())) return false;
    for (VkImage x : im) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = x;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = s.f;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageView v;
        if (g.CreateImageView(d.d, &vi, nullptr, &v)) return false;
        s.v.push_back(v);
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = s.t.pass;
        fi.attachmentCount = 1;
        fi.pAttachments = &v;
        fi.width = s.e.width;
        fi.height = s.e.height;
        fi.layers = 1;
        VkFramebuffer fb;
        if (g.CreateFramebuffer(d.d, &fi, nullptr, &fb)) return false;
        s.fb.push_back(fb);
        VkFenceCreateInfo fe{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fe.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkFence f;
        if (g.CreateFence(d.d, &fe, nullptr, &f)) return false;
        s.fence.push_back(f);
        VkSemaphoreCreateInfo se{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore z;
        if (g.CreateSemaphore(d.d, &se, nullptr, &z)) return false;
        s.done.push_back(z);
    }
    return true;
}
// What the save says, and travel. Marks are read some at a time: about a quarter of a second for all of them.
static bool travelling = false; // then the map's key waits
static void AskGame(MapView &v, const MapData &m, bool opened) {
    static TravelRun run;
    static int lamps = 0;
    if (opened || --lamps <= 0) {
        v.progress.Lamps(GameFlag);
        v.travel = !GameTravelSupported() ? TravelState::Unsupported
                   : GameBossFight()      ? TravelState::Boss
                                          : TravelState::Ready;
        lamps = 30;
    }
    v.progress.Step(GameFlag, 48);
    const uint64_t now = uint64_t(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
    if (const int i = std::exchange(v.want_travel, -1); i >= 0 && !run.Running()) {
        const Lamp &l = m.lamps[i];
        const Group &g = m.groups[l.group];
        Log("travel to %d", l.rp);
        v.Busy((v.Polish() ? "Podróż: " : "Travelling: ") + l.name);
        run.Start(l, g.oy - l.y, l.h, g.ox - l.x, now);
    }
    if (!run.Running()) return;
    const TravelRun::State s = run.Step(now);
    travelling = run.Running();
    if (s == TravelRun::State::Arrived) {
        Log("travel accepted");
        v.want_close = true;
    } else if (s == TravelRun::State::Failed) {
        Log("travel failed: %s", run.why);
        v.Busy("");
        v.Notice(!std::strcmp(run.why, "menu")
                     ? (v.Polish() ? "Gra nie pozwala teraz otworzyć menu, więc nie można podróżować"
                                   : "The game's menu cannot be opened now, so there is no travel")
                     : (v.Polish() ? "Gra odrzuciła podróż" : "The game refused to travel"));
    }
}
static bool CanDraw(const Dev &d, VkQueue q, uint32_t &family) {
    const auto f = queues.find(q);
    if (f == queues.end() || f->second >= d.fam.size() || !(d.fam[f->second].queueFlags & VK_QUEUE_GRAPHICS_BIT))
        return false;
    family = f->second;
    return true;
}
// The image about to be shown, its last drawing by this layer finished.
static Swap *Target(Dev &d, VkQueue q, const VkPresentInfoKHR &p, uint32_t &n) {
    if (q != d.used) {
        Log("the present queue changed");
        return nullptr;
    }
    auto i = d.swaps.find(p.pSwapchains[0]);
    if (i == d.swaps.end()) return nullptr;
    Swap &s = i->second;
    if (s.fb.empty() && !MakeSwap(d, i->first, s)) return nullptr;
    n = p.pImageIndices[0];
    if (n >= s.fb.size()) return nullptr;
    return d.gfx->WaitForFences(d.d, 1, &s.fence[n], VK_TRUE, 1000000000ull) == VK_SUCCESS ? &s : nullptr;
}
static bool Submit(Dev &d, VkQueue q, const VkPresentInfoKHR &p, Swap &s, uint32_t n, VkSemaphore *signal) {
    Gfx &g = *d.gfx;
    const std::vector<VkPipelineStageFlags> st(p.waitSemaphoreCount, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    su.waitSemaphoreCount = p.waitSemaphoreCount;
    su.pWaitSemaphores = p.pWaitSemaphores;
    su.pWaitDstStageMask = st.data();
    su.commandBufferCount = 1;
    su.pCommandBuffers = &s.cb[n];
    su.signalSemaphoreCount = 1;
    su.pSignalSemaphores = &s.done[n];
    g.ResetFences(d.d, 1, &s.fence[n]);
    if (const VkResult r = g.QueueSubmit(q, 1, &su, s.fence[n])) {
        Log("submit: %d", int(r));
        return false;
    }
    *signal = s.done[n];
    return true;
}
static bool Paint(Dev &d, VkQueue q, const VkPresentInfoKHR &p, VkSemaphore *signal, bool opened) {
    uint32_t family, n;
    if (!CanDraw(d, q, family)) {
        Log("the present queue cannot draw");
        return false;
    }
    if (!Start(d, q, family, true)) return false;
    Gfx &g = *d.gfx;
    if (!d.sheets) {
        const auto t = std::chrono::steady_clock::now();
        if (!g.Sheets(*d.data, *d.view)) {
            Log("%s", g.error.c_str());
            return false;
        }
        d.sheets = true;
        Log("sheets in %.0f ms",
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
    }
    Swap *const s = Target(d, q, p, n);
    if (!s) return false;
    if (!g.Resize(s->e.width, s->e.height)) {
        Log("%s", g.error.c_str());
        return false;
    }
    ImGui::SetCurrentContext(g.imgui);
    const float w = float(s->e.width), h = float(s->e.height);
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = {w, h};
    const auto now = std::chrono::steady_clock::now();
    const Player me = Hunter();
    if (opened) {
        d.view->Open(me);
        d.last = now - std::chrono::milliseconds(16);
    }
    io.DeltaTime = std::clamp(std::chrono::duration<float>(now - d.last).count(), .0001f, .1f);
    d.last = now;
    FeedInput(*d.view, w, h, opened);
    AskGame(*d.view, *d.data, opened);
    VkCommandBufferBeginInfo be{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    be.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    const VkCommandBuffer c = s->cb[n];
    if (g.BeginCommandBuffer(c, &be)) return false;
    g.Record(c, *d.view, me);
    g.Compose(c, s->t, s->fb[n], s->e.width, s->e.height);
    if (g.EndCommandBuffer(c)) return false;
    return Submit(d, q, p, *s, n, signal);
}
// The compass over the game's picture. False: nothing is drawn and the frame goes on untouched, which is all that
// happens in menus, cutscenes and loading. Its failure switches off the compass, not the map.
static bool Strip(Dev &d, VkQueue q, const VkPresentInfoKHR &p, VkSemaphore *signal) {
    static float shown = 0; // its strength
    static std::chrono::steady_clock::time_point last, hidden;
    if (d.compass_off || d.stage == Dev::Stage::Failed) return false;
    ReadPins(d);
    if (!(d.view ? d.view->pins : d.pins).compass) return false;
    uint32_t family, n;
    // Its start falls into the game's first seconds, before there is a world to show it in.
    if (!CanDraw(d, q, family) || !Start(d, q, family, false)) return false;
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::clamp(std::chrono::duration<float>(now - last).count(), 0.f, .1f);
    last = now;
    Look look;
    if (!GameLook(look)) { // gone at once; back only when it stays so, as between two lines of a talk
        hidden = now;
        shown = 0;
        return false;
    }
    if (now - hidden < std::chrono::milliseconds(250)) return false;
    shown = std::min(1.f, shown + dt * 5);
    const auto fail = [&](const char *why) {
        d.compass_off = true;
        Log("the compass is switched off for this run: %s", why);
        return false;
    };
    Swap *const s = Target(d, q, p, n);
    if (!s) return fail("no image to draw on");
    Gfx &g = *d.gfx;
    const uint32_t w = s->e.width, h = s->e.height;
    const VkCommandBuffer c = s->cb[n];
    VkCommandBufferBeginInfo be{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    be.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (g.BeginCommandBuffer(c, &be)) return fail("no command buffer");
    const bool fresh = d.compass.Update(look, *d.data, *d.view, GameFlag,
                                        std::chrono::duration<double>(now.time_since_epoch()).count());
    if ((fresh || !g.HasStrip(w, h)) && !g.Record(c, d.compass, *d.view, w, h)) return fail(g.error.c_str());
    g.ComposeStrip(c, s->over, s->fb[n], w, h, shown);
    if (g.EndCommandBuffer(c)) return fail("command buffer");
    return Submit(d, q, p, *s, n, signal) || fail("no submit");
}
static VKAPI_ATTR VkResult VKAPI_CALL QueuePresent(VkQueue q, const VkPresentInfoKHR *p) {
    Dev *d = Find(q);
    HookInput();
    if (usable && atlas_is_open && atlas_is_open()) { // opened some other way: its own shortcut or bbport's menu
        atlas_close();
        if (!is_open) ++toggles;
    }
    bool opened = false;
    if (const int t = toggles.exchange(0); t & 1 && !travelling) {
        opened = !is_open;
        is_open = opened;
        BlockSet(opened);
    }
    if (!usable || !p->swapchainCount) return d->present(q, p);
    VkSemaphore done = VK_NULL_HANDLE;
    const bool map = is_open;
    bool ok;
    {
        std::lock_guard l(lock);
        ok = map ? Paint(*d, q, *p, &done, opened) : Strip(*d, q, *p, &done);
    }
    if (!map && !ok) return d->present(q, p);
    if (!ok) {
        usable = false;
        is_open = false;
        BlockSet(false);
        Log("switched off for this run");
        return d->present(q, p);
    }
    if (map && d->view->want_close) {
        is_open = false;
        BlockSet(false);
    }
    VkPresentInfoKHR x = *p;
    x.waitSemaphoreCount = 1;
    x.pWaitSemaphores = &done;
    return d->present(q, &x);
}
static VKAPI_ATTR VkResult VKAPI_CALL CreateSwapchain(VkDevice h, const VkSwapchainCreateInfoKHR *c,
                                                      const VkAllocationCallbacks *a, VkSwapchainKHR *o) {
    Dev *d = Find(h);
    VkSwapchainCreateInfoKHR x = *c;
    x.imageUsage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const VkResult r = d->mk(h, &x, a, o);
    if (r == VK_SUCCESS) {
        std::lock_guard l(lock);
        Swap s{};
        s.f = c->imageFormat;
        s.cs = c->imageColorSpace;
        s.e = c->imageExtent;
        d->swaps[*o] = std::move(s);
    }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL DestroySwapchain(VkDevice h, VkSwapchainKHR s, const VkAllocationCallbacks *a) {
    Dev *d = Find(h);
    {
        std::lock_guard l(lock);
        auto i = d->swaps.find(s);
        if (i != d->swaps.end()) {
            DropSwap(*d, i->second);
            d->swaps.erase(i);
        }
    }
    d->rm(h, s, a);
}
static VKAPI_ATTR void VKAPI_CALL GetQueue(VkDevice h, uint32_t f, uint32_t i, VkQueue *q) {
    Find(h)->queue(h, f, i, q);
    if (*q) {
        std::lock_guard l(lock);
        queues[*q] = f;
    }
}
static VKAPI_ATTR void VKAPI_CALL GetQueue2(VkDevice h, const VkDeviceQueueInfo2 *i, VkQueue *q) {
    Dev *d = Find(h);
    d->queue2(h, i, q);
    if (*q) {
        std::lock_guard l(lock);
        queues[*q] = i->queueFamilyIndex;
    }
}
static VKAPI_ATTR void VKAPI_CALL DestroyDevice(VkDevice h, const VkAllocationCallbacks *a) {
    if (!h) return;
    std::unique_ptr<Dev> d;
    {
        std::lock_guard l(lock);
        Dev *f = Find(h);
        if (f->reading.valid()) f->reading.wait();
        for (auto &[k, s] : f->swaps) DropSwap(*f, s);
        if (f->pool) {
            f->gfx->DeviceWaitIdle(h);
            f->gfx->DestroyCommandPool(h, f->pool, nullptr);
        }
        if (f->gfx) f->gfx->Shutdown();
        auto i = devs.find(K(h));
        d = std::move(i->second);
        devs.erase(i);
        queues.clear();
        is_open = false;
        BlockSet(false);
    }
    d->destroy(h, a);
}
template <class T> static T *Chain(const void *next, VkStructureType t, VkLayerFunction f) {
    auto *c = static_cast<T *>(const_cast<void *>(next));
    while (c && !(c->sType == t && c->function == f)) c = static_cast<T *>(const_cast<void *>(c->pNext));
    return c;
}
static VKAPI_ATTR VkResult VKAPI_CALL CreateInstance(const VkInstanceCreateInfo *c, const VkAllocationCallbacks *a,
                                                     VkInstance *o) {
    auto *l =
        Chain<VkLayerInstanceCreateInfo>(c->pNext, VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO, VK_LAYER_LINK_INFO);
    if (!l) return VK_ERROR_INITIALIZATION_FAILED;
    const auto gipa = l->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    l->u.pLayerInfo = l->u.pLayerInfo->pNext;
    const VkResult r = reinterpret_cast<PFN_vkCreateInstance>(gipa(VK_NULL_HANDLE, "vkCreateInstance"))(c, a, o);
    if (r == VK_SUCCESS) {
        std::lock_guard g(lock);
        insts[K(*o)] = {*o, gipa, reinterpret_cast<PFN_vkDestroyInstance>(gipa(*o, "vkDestroyInstance"))};
    }
    return r;
}
static VKAPI_ATTR void VKAPI_CALL DestroyInstance(VkInstance i, const VkAllocationCallbacks *a) {
    if (!i) return;
    Inst x;
    {
        std::lock_guard g(lock);
        x = insts[K(i)];
        insts.erase(K(i));
    }
    x.destroy(i, a);
}
static VKAPI_ATTR VkResult VKAPI_CALL CreateDevice(VkPhysicalDevice pd, const VkDeviceCreateInfo *c,
                                                   const VkAllocationCallbacks *a, VkDevice *o) {
    auto *l = Chain<VkLayerDeviceCreateInfo>(c->pNext, VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO, VK_LAYER_LINK_INFO);
    if (!l) return VK_ERROR_INITIALIZATION_FAILED;
    const auto gipa = l->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    const auto gdpa = l->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    l->u.pLayerInfo = l->u.pLayerInfo->pNext;
    auto *cb =
        Chain<VkLayerDeviceCreateInfo>(c->pNext, VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO, VK_LOADER_DATA_CALLBACK);
    Inst in;
    {
        std::lock_guard g(lock);
        in = insts[K(pd)];
    }
    const VkResult r = reinterpret_cast<PFN_vkCreateDevice>(gipa(in.i, "vkCreateDevice"))(pd, c, a, o);
    if (r != VK_SUCCESS) return r;
    auto d = std::make_unique<Dev>();
    d->d = *o;
    d->pd = pd;
    d->inst = in;
    d->inst.gipa = gipa;
    d->gdpa = gdpa;
    d->set_data = cb ? cb->u.pfnSetDeviceLoaderData : nullptr;
#define G(m, n) d->m = reinterpret_cast<PFN_vk##n>(gdpa(*o, "vk" #n))
    G(destroy, DestroyDevice);
    G(queue, GetDeviceQueue);
    G(queue2, GetDeviceQueue2);
    G(mk, CreateSwapchainKHR);
    G(rm, DestroySwapchainKHR);
    G(images, GetSwapchainImagesKHR);
    G(present, QueuePresentKHR);
    G(alloc, AllocateCommandBuffers);
#undef G
    auto qf = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
        gipa(in.i, "vkGetPhysicalDeviceQueueFamilyProperties"));
    uint32_t n = 0;
    qf(pd, &n, nullptr);
    d->fam.resize(n);
    qf(pd, &n, d->fam.data());
    std::lock_guard g(lock);
    devs[K(*o)] = std::move(d);
    return r;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL Gdpa(VkDevice h, const char *n) {
#define H(v, f)                                                                                                        \
    if (!std::strcmp(n, v)) return reinterpret_cast<PFN_vkVoidFunction>(f)
    H("vkGetDeviceProcAddr", Gdpa);
    H("vkDestroyDevice", DestroyDevice);
    H("vkGetDeviceQueue", GetQueue);
    Dev *d = Find(h);
    if (!d) return nullptr;
    if (d->queue2) H("vkGetDeviceQueue2", GetQueue2);
    if (d->mk) {
        H("vkCreateSwapchainKHR", CreateSwapchain);
        H("vkDestroySwapchainKHR", DestroySwapchain);
        H("vkQueuePresentKHR", QueuePresent);
    }
    return d->gdpa(h, n);
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL Gipa(VkInstance i, const char *n) {
    H("vkGetInstanceProcAddr", Gipa);
    H("vkCreateInstance", CreateInstance);
    H("vkDestroyInstance", DestroyInstance);
    H("vkCreateDevice", CreateDevice);
    H("vkGetDeviceProcAddr", Gdpa);
    H("vkDestroyDevice", DestroyDevice);
    H("vkGetDeviceQueue", GetQueue);
    H("vkGetDeviceQueue2", GetQueue2);
    H("vkCreateSwapchainKHR", CreateSwapchain);
    H("vkDestroySwapchainKHR", DestroySwapchain);
    H("vkQueuePresentKHR", QueuePresent);
#undef H
    if (!i) return nullptr;
    std::lock_guard g(lock);
    auto x = insts.find(K(i));
    return x == insts.end() ? nullptr : x->second.gipa(i, n);
}
EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *v) {
    if (v->loaderLayerInterfaceVersion < 2) return VK_ERROR_INITIALIZATION_FAILED;
    v->loaderLayerInterfaceVersion = 2;
    v->pfnGetInstanceProcAddr = Gipa;
    v->pfnGetDeviceProcAddr = Gdpa;
    v->pfnGetPhysicalDeviceProcAddr = nullptr;
    return VK_SUCCESS;
}
