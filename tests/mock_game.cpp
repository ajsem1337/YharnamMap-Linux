// SPDX-License-Identifier: GPL-3.0-or-later
// Stands in for bb-probe: a windowless swapchain, SDL events and runtime_map_location. Presents a
// plain colour, presses the map's key and writes what was presented (raw RGBA) to files.
#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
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
    if (c > 5 && !strcmp(v[5], "pad")) {
        // The game polls every 8 ms as sample.c does; `log` gets each press it sees. Every step ends with a look at the
        // picture.
        std::string log;
        bool was[15]{}, moved = false;
        const char *names[15] = {"A",  "B",  "X",  "Y",  "Back", "Guide", "Start", "L3",
                                 "R3", "LB", "RB", "Up", "Down", "Left",  "Right"};
        bool map = false;
        int fails = 0;
        // The swapchain may hand back an image not shown for many frames: only one newer than the last judged counts.
        int fno = 0, newest = 0;
        std::vector<int> last(n, 0);
        auto frame = [&]() -> int {
            ++fno;
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
            }
            for (int b = 0; b < 15; ++b) {
                const bool d = SDL_GetGamepadButton(gp, SDL_GamepadButton(b));
                if (d && !was[b]) log += std::string(names[b]) + " ";
                was[b] = d;
            }
            const bool m = abs(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTX)) > 5000;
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
            VK(vkQueuePresentKHR(q, &pr));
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
        enum { A = 0, B = 1, VIEW = 4, L3 = 7, R3 = 8, RB = 10, UP = 11, LEFT = 13 };
        wait(100);
        log.clear();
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
