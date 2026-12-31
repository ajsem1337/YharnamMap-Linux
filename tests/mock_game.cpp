// SPDX-License-Identifier: GPL-3.0-or-later
// Stands in for bb-probe: a windowless swapchain, SDL events and runtime_map_location. Presents a
// plain colour, presses the map's key and writes what was presented (raw RGBA) to files.
#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
struct Loc {
    float x, y, z, yaw;
    uint32_t block;
    int valid;
};
static Loc me{-141.4f, -126.35f, 58.6f, 2.2f, 385875968u, 1};
extern "C" __attribute__((visibility("default"))) int runtime_map_location(Loc *o) {
    *o = me;
    return me.valid;
}
static int busy_now = 0;
extern "C" __attribute__((visibility("default"))) int bbgpu_overlay_captures_input(void) { return busy_now; }
static int menu_now;
extern "C" __attribute__((visibility("default"))) int bbgpu_pointer_wanted() { return menu_now; }
// Hunter's Atlas as bbport exports it: flags, the quick menu and the travel, each frame moved on by GameFrame().
#define HOST extern "C" __attribute__((visibility("default")))
static bool atlas_shown = false;
namespace BbMap {
__attribute__((visibility("default"))) bool IsOpen() { return atlas_shown; }
__attribute__((visibility("default"))) void Close() { atlas_shown = false; }
} // namespace BbMap
struct Travel { // BbAtlasTravelDestination
    int return_point;
    uint32_t unlock_flag, on[8], off[8];
    uint8_t on_count, off_count;
    float arrival[3];
};
static bool quick_menu = false, menu_works = true, refuse = false, pads_read = true;
static int travel_status = 0, travels = 0, travel_frames = 0, boss_foe = -1;
static Travel went{};
HOST int runtime_atlas_flag(uint32_t id) { return id % 3 == 0 && id != 9802 ? 0 : id == 9802 ? 0 : 1; }
HOST int runtime_atlas_travel_supported() { return 1; }
HOST int runtime_atlas_travel_status() { return travel_status; }
HOST int runtime_map_menu_state(int *m) {
    m[0] = quick_menu;
    m[1] = quick_menu;
    m[2] = 0;
    return quick_menu;
}
HOST int runtime_atlas_travel_request(const Travel *t) {
    if (!quick_menu || refuse) return 0;
    went = *t;
    ++travels;
    travel_frames = 0;
    travel_status = 1;
    return 1;
}
// The game's memory as the compass reads it, only in its own test.
static bool in_world = false;
static std::map<uintptr_t, std::vector<uint8_t>> memory;
template <class T> static void Put(uintptr_t at, T x) {
    for (auto &[a, m] : memory)
        if (at >= a && at + sizeof x <= a + m.size()) std::memcpy(m.data() + (at - a), &x, sizeof x);
}
enum : uintptr_t {
    kMenu = 0x1000000,
    kFlow = 0x2000000,
    kLoad = 0x3000000,
    kRemo = 0x4000000,
    kView = 0x5000000,
    kData = 0x6000000
};
static void World() {
    for (const uintptr_t p :
         {0x805562878, 0x805580e38, 0x80553e8b8, 0x805540058, 0x80553e8f8, 0x80553b130, 0x80556286b})
        memory[p].resize(8);
    for (const uintptr_t p : {kMenu, kFlow, kLoad, kRemo, kView, kData}) memory[p].resize(0x2000);
    Put<uint64_t>(0x805562878, kMenu);
    for (const int bar : {0x165c, 0x1670, 0x1684}) Put(kMenu + bar, -1);
    Put<uint64_t>(kMenu + 0x1a78, kMenu + 0x100); // a window, once they are counted
    Put<uint64_t>(kMenu + 0x100, 0x80539c460);
    Put<uint64_t>(0x805580e38, kFlow);
    Put<uint8_t>(kFlow + 0xb11, 1);
    Put<uint64_t>(0x80553e8b8, kLoad);
    Put<uint8_t>(kLoad + 0x50, 1);
    Put<uint64_t>(0x805540058, kRemo);
    Put<uint64_t>(kRemo + 8, kRemo + 0x1000);
    Put<uint64_t>(0x80553e8f8, kView);
    Put<uint64_t>(kView + 8, kView + 0x1000);
    Put(kView + 0x1030, 1.f); // looks north
    Put<uint64_t>(0x80553b130, kData);
    Put<uint8_t>(kData + 0x28, 1);
    Put<uint64_t>(kData + 0x30, kData + 0x1000);
    Put(kData + 0x1000, me.x + 40);
    Put(kData + 0x1004, me.y);
    Put(kData + 0x1008, me.z - 40);
    Put(kData + 0x1038, 1431);
    Put(kData + 0x103c, me.block);
    in_world = true;
}
HOST int runtime_map_read(uintptr_t at, void *out, uint64_t n) {
    static const uintptr_t man = 0x1000000;
    const int none = -1;
    if (in_world)
        for (const auto &[a, m] : memory)
            if (at >= a && at + n <= a + m.size()) return std::memcpy(out, m.data() + (at - a), n) != nullptr;
    if (at == 0x805562878 && n == 8) return std::memcpy(out, &man, 8) != nullptr;
    if (at == man + 0x165c && n == 4) return std::memcpy(out, &boss_foe, 4) != nullptr;
    if ((at == man + 0x1670 || at == man + 0x1684) && n == 4) return std::memcpy(out, &none, 4) != nullptr;
    return 0;
}
HOST int runtime_pad_button(const char *n) {
    return !std::strcmp(n, "options") ? 6 : !std::strcmp(n, "circle") ? 1 : -1;
}
static void GameFrame(bool start, bool back) {
    if (start && menu_works) quick_menu = !quick_menu;
    if (back) quick_menu = false;
    if (travel_status != 1 && travel_status != 2) return;
    ++travel_frames;
    if (travel_frames == 3) travel_status = 2;
    if (travel_frames == 10) {
        quick_menu = false; // loading
        me.valid = 0;
    }
    if (travel_frames == 40) {
        me.valid = 1;
        travel_status = 3;
    }
}
#define VK(x)                                                                                                          \
    do {                                                                                                               \
        VkResult r_ = (x);                                                                                             \
        if (r_ < 0) {                                                                                                  \
            std::printf("FAIL %s = %d\n", #x, int(r_));                                                                \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)
static void Key(SDL_Scancode s, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = s;
    e.key.down = down;
    SDL_PushEvent(&e);
}
static int Drain() {
    int n = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) n += e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL;
    return n;
}
// What a poll sees with W, a mouse button (not simulated) and a virtual pad's A and stick held.
static SDL_Joystick *vj;
static SDL_Gamepad *gp;
static void Hold(bool on) {
    static bool *real = const_cast<bool *>(SDL_GetKeyboardState(nullptr));
    real[SDL_SCANCODE_W] = on;
    if (vj) {
        SDL_SetJoystickVirtualButton(vj, 0, on);
        SDL_SetJoystickVirtualAxis(vj, 0, on ? 20000 : 0);
        SDL_UpdateGamepads();
    }
}
static int Poll() {
    int n = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_W] ? 1 : 0;
    if (gp)
        n += (SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_SOUTH) ? 2 : 0) +
             (SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTX) > 9000 ? 4 : 0);
    SDL_GetMouseState(nullptr, nullptr);
    return n;
}
int main(int c, char **v) {
    const std::string out = c > 1 ? v[1] : "/tmp";
    const VkFormat fmt = VkFormat(c > 2 ? atoi(v[2]) : VK_FORMAT_B8G8R8A8_UNORM);
    const uint32_t W = c > 3 ? atoi(v[3]) : 1720, H = c > 4 ? atoi(v[4]) : 720;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::printf("FAIL SDL %s\n", SDL_GetError());
        return 1;
    }
    const char *ie[] = {"VK_KHR_surface", "VK_EXT_headless_surface"};
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ii.pApplicationInfo = &ai;
    ii.enabledExtensionCount = 2;
    ii.ppEnabledExtensionNames = ie;
    VkInstance in;
    VK(vkCreateInstance(&ii, nullptr, &in));
    VkSurfaceKHR sf;
    VkHeadlessSurfaceCreateInfoEXT hs{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
    VK(((PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(in, "vkCreateHeadlessSurfaceEXT"))(in, &hs, nullptr,
                                                                                                 &sf));
    uint32_t n = 1;
    VkPhysicalDevice pd;
    vkEnumeratePhysicalDevices(in, &n, &pd);
    uint32_t fc = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, sf, &fc, nullptr);
    std::vector<VkSurfaceFormatKHR> fs(fc);
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, sf, &fc, fs.data());
    bool have = false;
    VkColorSpaceKHR cs = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    for (auto &f : fs)
        if (f.format == fmt && !have) {
            have = true;
            cs = f.colorSpace;
        }
    if (!have) {
        std::printf("SKIP format %d; there are:", fmt);
        for (auto &f : fs) std::printf(" %d/%d", f.format, f.colorSpace);
        puts("");
        return 2;
    }
    float one = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueCount = 1;
    qi.pQueuePriorities = &one;
    const char *de = "VK_KHR_swapchain";
    VkPhysicalDeviceFeatures fe{};
    fe.textureCompressionBC = 1;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = 1;
    di.ppEnabledExtensionNames = &de;
    di.pEnabledFeatures = &fe;
    VkDevice d;
    VK(vkCreateDevice(pd, &di, nullptr, &d));
    VkQueue q;
    vkGetDeviceQueue(d, 0, 0, &q);
    VkBool32 sup;
    vkGetPhysicalDeviceSurfaceSupportKHR(pd, 0, sf, &sup);
    VkSurfaceCapabilitiesKHR sc;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, sf, &sc);
    VkSwapchainCreateInfoKHR si{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    si.surface = sf;
    si.minImageCount = sc.minImageCount < 3 ? 3 : sc.minImageCount;
    si.imageFormat = fmt;
    si.imageColorSpace = cs;
    si.imageExtent = {W, H};
    si.imageArrayLayers = 1;
    si.imageUsage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    si.preTransform = sc.currentTransform;
    si.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    si.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    si.clipped = 1;
    VkSwapchainKHR sw;
    VK(vkCreateSwapchainKHR(d, &si, nullptr, &sw));
    vkGetSwapchainImagesKHR(d, sw, &n, nullptr);
    std::vector<VkImage> im(n);
    vkGetSwapchainImagesKHR(d, sw, &n, im.data());
    VkCommandPool cp;
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    ci.flags = 2;
    vkCreateCommandPool(d, &ci, nullptr, &cp);
    VkCommandBuffer cb;
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = cp;
    ca.commandBufferCount = 1;
    vkAllocateCommandBuffers(d, &ca, &cb);
    VkBuffer b;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = W * H * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    vkCreateBuffer(d, &bi, nullptr, &b);
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(d, b, &mr);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = mr.size;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
        if ((mr.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & 14) == 14) {
            ma.memoryTypeIndex = i;
            break;
        }
    VkDeviceMemory mem;
    VK(vkAllocateMemory(d, &ma, nullptr, &mem));
    vkBindBufferMemory(d, b, mem, 0);
    void *px;
    vkMapMemory(d, mem, 0, VK_WHOLE_SIZE, 0, &px);
    VkSemaphoreCreateInfo se{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore got;
    vkCreateSemaphore(d, &se, nullptr, &got);
    std::vector<VkSemaphore> ready(n);
    for (auto &x : ready) vkCreateSemaphore(d, &se, nullptr, &x);
    std::vector<bool> seen(n);
    // Frames: 0-9 closed; the key; 10-59 open (zoom at 30); the key; 60-79 closed again.
    {
        SDL_VirtualJoystickDesc vd;
        SDL_INIT_INTERFACE(&vd);
        vd.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        vd.naxes = 6;
        vd.nbuttons = 15;
        vd.button_mask = 0x7fff;
        vd.axis_mask = 0x3f;
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&vd);
        gp = SDL_OpenGamepad(id);
        vj = gp ? SDL_GetGamepadJoystick(gp) : nullptr;
        if (!gp) std::printf("no virtual pad: %s\n", SDL_GetError());
    }
    if (c > 5 && (!strcmp(v[5], "pad") || !strcmp(v[5], "travel") || !strcmp(v[5], "compass"))) {
        // The game polls every 8 ms as sample.c does; `log` gets each press it sees. Every step ends with a look at the
        // picture.
        enum { A = 0, B = 1, Y = 3, VIEW = 4, START = 6, L3 = 7, R3 = 8, RB = 10, UP = 11, LEFT = 13 };
        std::string log;
        bool was[15]{}, moved = false, esc_was = false;
        int escapes = 0;
        const char *names[15] = {"A",  "B",  "X",  "Y",  "Back", "Guide", "Start", "L3",
                                 "R3", "LB", "RB", "Up", "Down", "Left",  "Right"};
        bool map = false;
        int fails = 0;
        // The swapchain may hand back an image not shown for many frames: only one newer than the last judged counts.
        int fno = 0, newest = 0;
        Uint64 spent = 0, presents = 0;
        std::vector<int> last(n, 0);
        auto frame = [&]() -> int {
            ++fno;
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
            }
            bool fresh[15]{};
            for (int b = 0; b < 15 && pads_read; ++b) {
                const bool d = SDL_GetGamepadButton(gp, SDL_GamepadButton(b));
                fresh[b] = d && !was[b];
                if (d && !was[b]) log += std::string(names[b]) + " ";
                was[b] = d;
            }
            const bool esc = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_ESCAPE], esc_now = esc && !esc_was;
            esc_was = esc;
            escapes += esc_now;
            GameFrame(fresh[START] || esc_now, fresh[B]);
            const bool m = pads_read && abs(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTX)) > 5000;
            if (m && !moved) log += "stick ";
            moved = m;
            uint32_t i;
            VK(vkAcquireNextImageKHR(d, sw, UINT64_MAX, got, VK_NULL_HANDLE, &i));
            vkResetCommandBuffer(cb, 0);
            VkCommandBufferBeginInfo be{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            vkBeginCommandBuffer(cb, &be);
            VkImageMemoryBarrier m2{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            m2.srcQueueFamilyIndex = m2.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            m2.image = im[i];
            m2.subresourceRange = {1, 0, 1, 0, 1};
            const bool look = seen[i] && last[i] > newest;
            if (look) newest = last[i];
            last[i] = fno;
            if (look) {
                m2.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
                m2.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                m2.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0,
                                     0, 1, &m2);
                VkBufferImageCopy r{};
                r.imageSubresource = {1, 0, 0, 1};
                r.imageExtent = {W, H, 1};
                vkCmdCopyImageToBuffer(cb, im[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b, 1, &r);
                m2.srcAccessMask = 0;
            }
            m2.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            m2.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            m2.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1,
                                 &m2);
            VkClearColorValue col{{1, 0, 1, 1}};
            vkCmdClearColorImage(cb, im[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &m2.subresourceRange);
            m2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            m2.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            m2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            m2.dstAccessMask = 0;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, 0, 0,
                                 0, 1, &m2);
            vkEndCommandBuffer(cb);
            VkPipelineStageFlags st = VK_PIPELINE_STAGE_TRANSFER_BIT;
            VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            su.waitSemaphoreCount = 1;
            su.pWaitSemaphores = &got;
            su.pWaitDstStageMask = &st;
            su.commandBufferCount = 1;
            su.pCommandBuffers = &cb;
            su.signalSemaphoreCount = 1;
            su.pSignalSemaphores = &ready[i];
            VK(vkQueueSubmit(q, 1, &su, VK_NULL_HANDLE));
            VkPresentInfoKHR pr{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            pr.waitSemaphoreCount = 1;
            pr.pWaitSemaphores = &ready[i];
            pr.swapchainCount = 1;
            pr.pSwapchains = &sw;
            pr.pImageIndices = &i;
            const Uint64 before = SDL_GetTicksNS();
            VK(vkQueuePresentKHR(q, &pr));
            spent += SDL_GetTicksNS() - before;
            ++presents;
            vkQueueWaitIdle(q);
            if (look) {
                const uint8_t *o = (uint8_t *)px + (W * (H / 2) + W / 3) * 4;
                map = !(o[0] == 255 && o[1] == 0 && o[2] == 255);
            }
            seen[i] = true;
            return 0;
        };
        auto wait = [&](int ms) {
            const Uint64 t = SDL_GetTicks();
            while (SDL_GetTicks() - t < Uint64(ms)) {
                frame();
                SDL_Delay(8);
            }
        };
        auto set = [&](int b, bool on) { SDL_SetJoystickVirtualButton(vj, b, on); };
        auto tap = [&](int b, int ms) {
            set(b, true);
            wait(ms);
            set(b, false);
            wait(160);
        };
        auto stick = [&](int x) { SDL_SetJoystickVirtualAxis(vj, 0, Sint16(x)); };
        auto expect = [&](const char *what, const char *sees, bool open) {
            wait(120);
            const bool ok = log == sees && map == open;
            std::printf("%s  %-62s game saw: %-10s map: %s\n", ok ? "ok  " : "FAIL", what,
                        log.empty() ? "-" : log.c_str(), map ? "open" : "closed");
            fails += !ok;
            log.clear();
        };
        const bool view = !getenv("YHARNAM_MAP_PAD");
        if (!strcmp(v[5], "compass")) {
            const float k = std::min(float(H), W * 9 / 16.f) / 1080;
            // Pixels of the game's picture changed: where the compass is, and elsewhere.
            const auto count = [&](int &in, int &out) {
                in = out = 0;
                for (uint32_t y = 0; y < H; ++y)
                    for (uint32_t x = 0; x < W; ++x) {
                        const uint8_t *o = (uint8_t *)px + (size_t(y) * W + x) * 4;
                        if (o[0] == 255 && o[1] == 0 && o[2] == 255) continue;
                        const bool strip = std::abs(x + .5f - W / 2.f) < 263 * k && y > 25 * k && y < 134 * k;
                        ++(strip ? in : out);
                    }
            };
            const auto is = [&](const char *what, bool shown, int ms = 700) {
                wait(ms);
                int in, out;
                count(in, out);
                const bool ok = (in > 0) == shown && !out && !map;
                std::printf("%s  %s (%d changed, %d outside)\n", ok ? "ok  " : "FAIL", what, in, out);
                fails += !ok;
            };
            const auto save = [&](const char *name) {
                std::ofstream(out + "/compass-" + name + ".rgba", std::ios::binary)
                    .write((char *)px, size_t(W) * H * 4);
            };
            const auto cost = [&](const char *what, bool turn) {
                spent = presents = 0;
                for (int i = 0; i < 400; ++i) {
                    if (turn) {
                        const float a = i * .01f;
                        Put(kView + 0x1030, std::cos(a));
                        Put(kView + 0x1038, -std::sin(a));
                    }
                    frame();
                }
                std::printf("      present %s: %.1f us\n", what, spent / 1000. / presents);
            };
            is("the title: nothing read, nothing drawn", false);
            cost("without the compass", false);
            World();
            is("in the world: the compass", true);
            save("north");
            cost("with the compass at rest", false);
            cost("with the compass turning", true);
            Put(kView + 0x1030, 0.f);
            Put(kView + 0x1038, -1.f); // the world's -z: east
            is("turned", true, 200);
            save("east");
            const auto hides = [&](const char *what, uintptr_t at, auto on, auto off) {
                Put(at, on);
                is(what, false, 60);
                Put(at, off);
                is("  over: back again", true);
            };
            hides("a menu", kMenu + 0x54, 2, 0);
            hides("a talk", kMenu + 0x58, 4, 0);
            hides("a question", kMenu + 0x78, 1, 0);
            hides("a menu's window", kFlow + 0xa88, uint64_t(1), uint64_t(0));
            hides("the title", kFlow + 0xb11, uint8_t(0), uint8_t(1));
            hides("loading asked for", 0x80556286b, uint8_t(1), uint8_t(0));
            hides("loading", kLoad + 0x50, uint8_t(0), uint8_t(1));
            hides("the loading screen fading away", kMenu + 0x1ab8, 1, 0);
            hides("a cutscene", kRemo + 0x1168, uint8_t(1), uint8_t(0));
            hides("a cutscene waiting", kRemo + 0x10f8, uint64_t(1), uint64_t(0));
            menu_now = 1;
            is("a list bbport knows of", false, 60);
            menu_now = 0;
            busy_now = 1;
            is("bbport's own menu", false, 60);
            busy_now = 0;
            me.valid = 0;
            is("no hunter", false, 60);
            me.valid = 1;
            is("  back again", true);
            Put(kMenu + 0x58, 4);
            wait(100);
            Put(kMenu + 0x58, 0);
            is("between two lines of a talk: not at once", false, 40);
            tap(VIEW, 60);
            wait(500);
            fails += !map;
            std::printf("%s  the map opens over it\n", map ? "ok  " : "FAIL");
            tap(B, 60);
            is("and closed the compass is back", true);
            std::printf("%d failed\n", fails);
            return fails != 0;
        }
        wait(100);
        log.clear();
        if (!strcmp(v[5], "travel")) {
            const auto is = [&](bool ok, const char *what, int got) {
                std::printf("%s  %s (%d)\n", ok ? "ok  " : "FAIL", what, got);
                fails += !ok;
            };
            const auto to_lamp = [&] {
                tap(VIEW, 60);
                tap(Y, 60);
                tap(A, 60);
                tap(A, 60);
            };
            const auto end = [&](const char *what, const char *sees, bool open) {
                wait(1200);
                expect(what, sees, open);
            };
            to_lamp();
            end("travel: the game gets its menu button, nothing else", "Start ", false);
            is(travels == 1 && went.return_point > 2000000 && went.unlock_flag % 3 != 0, "one travel, to a lit lamp",
               went.return_point);
            is(me.valid && !quick_menu, "arrived", travel_status);
            refuse = true;
            to_lamp();
            end("refused: the menu opened for it is closed again, the map stays", "Start B ", true);
            is(travels == 1 && !quick_menu, "no travel, no menu left open", travels);
            tap(VIEW, 60);
            end("View closes the map", "", false);
            refuse = false;
            menu_works = false;
            to_lamp();
            wait(2600);
            end("the game's menu does not open: given up, no second press", "Start ", true);
            is(travels == 1, "no travel", travels);
            tap(B, 60);
            end("B closes the map", "", false);
            menu_works = true;
            boss_foe = 5;
            to_lamp();
            end("a boss fight: refused by the map itself", "", true);
            is(travels == 1, "no travel", travels);
            boss_foe = -1;
            tap(B, 60);
            tap(B, 60);
            end("closed", "", false);
            // Nobody reads a gamepad: then the keyboard's key.
            pads_read = false;
            std::fill(was, was + 15, false);
            wait(700);
            log.clear();
            to_lamp();
            wait(1200);
            is(travels == 2 && escapes == 1, "without a gamepad Escape opens the menu, once", escapes);
            std::printf("%d failed\n", fails);
            return fails != 0;
        }
        if (!view) {
            tap(VIEW, 60);
            expect("View switched off: the game's at once", "Back ", false);
            std::printf("%d failed\n", fails);
            return fails != 0;
        }
        set(R3, true);
        wait(30);
        expect("R3 at once, still held", "R3 ", false);
        set(R3, false);
        wait(30);
        set(UP, true);
        wait(20);
        expect("up at once, still held", "Up ", false);
        set(UP, false);
        wait(30);
        set(R3, true);
        wait(60);
        tap(UP, 60);
        set(R3, false);
        expect("R3 + up no longer opens", "R3 Up ", false);
        set(VIEW, true);
        wait(100);
        expect("View down: nothing yet", "", false);
        wait(260);
        set(VIEW, false);
        wait(60);
        expect("(that was a hold: the game's)", "Back ", false);
        tap(VIEW, 60);
        expect("a tap of View opens", "", true);
        tap(RB, 60);
        tap(A, 60);
        tap(UP, 60);
        tap(R3, 60);
        tap(L3, 60);
        stick(30000);
        wait(200);
        stick(0);
        expect("buttons and stick in the map", "", true);
        set(VIEW, true);
        wait(100);
        expect("View closes, still held", "", false);
        wait(500);
        expect("held on: no gestures", "", false);
        set(VIEW, false);
        expect("let go", "", false);
        set(VIEW, true);
        wait(600);
        expect("View held: the game's", "Back ", false);
        set(VIEW, false);
        expect("let go: no map", "", false);
        set(VIEW, true);
        wait(40);
        set(LEFT, true);
        wait(60);
        set(LEFT, false);
        set(VIEW, false);
        expect("View + left: bbport's, no map", "Back Left ", false);
        tap(VIEW, 60);
        tap(A, 60);
        set(A, true);
        set(B, true);
        wait(150);
        expect("B closes, B and A still held", "", false);
        set(A, false);
        set(B, false);
        expect("then let go", "", false);
        tap(B, 60);
        expect("B pressed anew", "B ", false);
        tap(VIEW, 60);
        stick(30000);
        wait(50);
        tap(VIEW, 60);
        expect("closed, stick still pushed", "", false);
        stick(0);
        wait(30);
        stick(30000);
        wait(30);
        expect("stick pushed anew", "stick ", false);
        stick(0);
        busy_now = 1;
        tap(VIEW, 60);
        expect("bbport's own menu open: View as it is", "Back ", false);
        busy_now = 0;
        menu_now = 1;
        tap(VIEW, 60);
        expect("a game menu open: View as it is", "Back ", false);
        menu_now = 0;
        tap(VIEW, 60);
        SDL_SetJoystickVirtualAxis(vj, 5, 32767);
        wait(80);
        SDL_SetJoystickVirtualAxis(vj, 5, -32768);
        expect("the trigger in the map", "", true);
        tap(B, 40);
        tap(B, 40);
        expect("B: the list, then the map", "", false);
        { // the pad read by another thread, as in bbport, without a pause
            std::atomic<bool> stop{false};
            std::atomic<long> reads{0}, leaks{0};
            std::thread t([&] {
                while (!stop) {
                    for (int b : {VIEW, B})
                        if (SDL_GetGamepadButton(gp, SDL_GamepadButton(b))) ++leaks;
                    ++reads;
                }
            });
            int opened = 0;
            for (int n = 0; n < 120; ++n) {
                set(VIEW, true);
                wait(8 + n % 60);
                set(VIEW, false);
                wait(150);
                opened += map;
                set(B, true);
                wait(20);
                set(B, false);
                wait(n % 3 * 20);
                wait(20);
            }
            stop = true;
            t.join();
            const bool ok = !leaks && opened == 120;
            std::printf("%s  another thread polling: %ld reads, %ld leaked, opened %d of 120\n", ok ? "ok  " : "FAIL",
                        reads.load(), leaks.load(), opened);
            fails += !ok;
            log.clear();
        }
        {
            const auto key = [&](SDL_Scancode k, bool down, bool repeat = false) {
                SDL_Event e{};
                e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                e.key.scancode = k;
                e.key.down = down;
                e.key.repeat = repeat;
                SDL_PushEvent(&e);
                wait(40);
            };
            log.clear();
            key(SDL_SCANCODE_M, true);
            for (int i = 0; i < 4; ++i) key(SDL_SCANCODE_M, true, true);
            key(SDL_SCANCODE_M, false);
            expect("M, Atlas's key, opens this map", "", true);
            key(SDL_SCANCODE_ESCAPE, true);
            key(SDL_SCANCODE_ESCAPE, false);
            expect("held M put no marker: one Esc closes", "", false);
            atlas_shown = true;
            expect("Atlas opened some other way: this map instead", "", true);
            fails += atlas_shown;
            key(SDL_SCANCODE_M, true);
            key(SDL_SCANCODE_M, false);
            expect("M in the map does not close it", "", true);
            key(SDL_SCANCODE_N, true);
            key(SDL_SCANCODE_N, false);
            expect("N closes it", "", false);
        }
        std::printf("%d failed\n", fails);
        return fails != 0;
    }
    int leaked = 0, closed_seen = 0, polls[4] = {};
    for (int f = 0; f < 80; ++f) {
        if (f == 4) {
            Hold(true);
            polls[0] = Poll();
        }
        if (f == 15) polls[1] = Poll();
        if (f == 65) {
            polls[2] = Poll();
            Hold(false);
            Poll();
            Hold(true);
            polls[3] = Poll();
            Hold(false);
        }
        if (f == 5) {
            Key(SDL_SCANCODE_W, true);
            closed_seen = Drain();
        }
        if (f == 10 || f == 60) {
            Key(SDL_SCANCODE_N, true);
            Key(SDL_SCANCODE_N, false);
            leaked += Drain();
        }
        if (f == 20) {
            Key(SDL_SCANCODE_W, true);
            leaked += Drain();
        }
        if (f == 30) {
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_WHEEL;
            e.wheel.y = -2;
            SDL_PushEvent(&e);
            leaked += Drain();
        }
        uint32_t i;
        VK(vkAcquireNextImageKHR(d, sw, UINT64_MAX, got, VK_NULL_HANDLE, &i));
        vkResetCommandBuffer(cb, 0);
        VkCommandBufferBeginInfo be{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(cb, &be);
        VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        m.image = im[i];
        m.subresourceRange = {1, 0, 1, 0, 1};
        const char *name = f == 9 ? "closed" : f == 29 ? "open" : f == 58 ? "zoomed" : f == 79 ? "after" : nullptr;
        if (seen[i] && name) {
            m.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            m.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0,
                                 1, &m);
            VkBufferImageCopy r{};
            r.imageSubresource = {1, 0, 0, 1};
            r.imageExtent = {W, H, 1};
            vkCmdCopyImageToBuffer(cb, im[i], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b, 1, &r);
            m.srcAccessMask = 0;
        }
        m.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &m);
        VkClearColorValue col{{1, 0, 1, 1}};
        vkCmdClearColorImage(cb, im[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &m.subresourceRange);
        m.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        m.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        m.dstAccessMask = 0;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, 0, 0, 0, 1,
                             &m);
        vkEndCommandBuffer(cb);
        VkPipelineStageFlags st = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        su.waitSemaphoreCount = 1;
        su.pWaitSemaphores = &got;
        su.pWaitDstStageMask = &st;
        su.commandBufferCount = 1;
        su.pCommandBuffers = &cb;
        su.signalSemaphoreCount = 1;
        su.pSignalSemaphores = &ready[i];
        VK(vkQueueSubmit(q, 1, &su, VK_NULL_HANDLE));
        VkPresentInfoKHR pr{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pr.waitSemaphoreCount = 1;
        pr.pWaitSemaphores = &ready[i];
        pr.swapchainCount = 1;
        pr.pSwapchains = &sw;
        pr.pImageIndices = &i;
        VK(vkQueuePresentKHR(q, &pr));
        vkQueueWaitIdle(q);
        if (seen[i] && name) {
            std::ofstream(out + "/" + name + ".rgba", std::ios::binary).write((char *)px, W * H * 4);
        }
        seen[i] = true;
    }
    std::printf("keys the game saw: closed %d (1 expected), with the map open %d (0 expected)\n", closed_seen, leaked);
    std::printf("polled input (key 1, button 2, stick 4): closed %d (7), open %d (0), closed with all still held %d "
                "(0), pressed anew %d (7)\n",
                polls[0], polls[1], polls[2], polls[3]);
    vkDeviceWaitIdle(d);
    for (auto x : ready) vkDestroySemaphore(d, x, nullptr);
    vkDestroySemaphore(d, got, nullptr);
    vkDestroyBuffer(d, b, nullptr);
    vkFreeMemory(d, mem, nullptr);
    vkDestroyCommandPool(d, cp, nullptr);
    vkDestroySwapchainKHR(d, sw, nullptr);
    vkDestroyDevice(d, nullptr);
    vkDestroySurfaceKHR(in, sf, nullptr);
    vkDestroyInstance(in, nullptr);
    SDL_Quit();
    return closed_seen == 1 && leaked == 0 && polls[0] == 7 && polls[1] == 0 && polls[2] == 0 && polls[3] == 7 ? 0 : 1;
}
