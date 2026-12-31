// SPDX-License-Identifier: GPL-3.0-or-later
// The map without the game: --shot FILE.png draws one picture with no window; without it a window opens.
#include "gfx.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include "../third_party/imgui/backends/imgui_impl_sdl3.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <sstream>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>
using namespace ym;
struct Ctx {
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    VkInstance inst = VK_NULL_HANDLE;
};
static PFN_vkVoidFunction Load(const char *n, void *u) {
    auto *c = static_cast<Ctx *>(u);
    return c->gipa(c->inst, n);
}
#define FN(n) auto n = reinterpret_cast<PFN_vk##n>(Load("vk" #n, &ctx))
static int Die(const std::string &s) {
    std::fprintf(stderr, "yharnam-preview: %s\n", s.c_str());
    return 1;
}
int main(int argc, char **argv) {
    const std::string home = getenv("HOME") ? getenv("HOME") : ".";
    std::string data = "data", art = home + "/.local/share/bbport/navigation-map/art", lang = "polpl", shot;
    uint32_t W = 3440, H = 1440;
    Player me;
    int page = -1, level = -1;
    float zoom = 0, cx = NAN, cy = NAN;
    std::set<int> kinds;
    std::string marks;
    bool panel = false, paper = false, fit = false, pad = false, menu = false, lamps = false, demo = false;
    std::string ask, state;
    PadReader reader;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto v = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--data")
            data = v();
        else if (a == "--art")
            art = v();
        else if (a == "--lang")
            lang = v();
        else if (a == "--shot")
            shot = v();
        else if (a == "--size")
            std::sscanf(v().c_str(), "%ux%u", &W, &H);
        else if (a == "--pos") {
            me.valid = std::sscanf(v().c_str(), "%u,%f,%f,%f,%f", &me.block, &me.x, &me.y, &me.z, &me.yaw) >= 4;
        } else if (a == "--page")
            page = std::stoi(v());
        else if (a == "--level")
            level = std::stoi(v());
        else if (a == "--zoom")
            zoom = std::stof(v());
        else if (a == "--center")
            std::sscanf(v().c_str(), "%f,%f", &cx, &cy);
        else if (a == "--marks")
            marks = v();
        else if (a == "--panel")
            panel = true;
        else if (a == "--paper")
            paper = true;
        else if (a == "--pad")
            pad = true;
        else if (a == "--menu")
            menu = true;
        else if (a == "--lamps")
            lamps = true;
        else if (a == "--demo")
            demo = true;
        else if (a == "--ask")
            ask = v();
        else if (a == "--state")
            state = v();
        else if (a == "--fit")
            fit = true;
        else
            return Die("unknown option " + a);
    }
    MapData map;
    const auto t0 = std::chrono::steady_clock::now();
    if (!map.Load(data, lang)) return Die(map.error);
    const double load = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    {
        std::stringstream s(marks);
        std::string k;
        while (std::getline(s, k, ','))
            for (size_t i = 0; i < map.kinds.size(); ++i)
                if (k == "ALL" || k == map.kinds[i]) kinds.insert(int(i));
    }
    Ctx ctx;
    SDL_Window *win = nullptr;
    std::vector<const char *> ext;
    void *lib = nullptr;
    if (shot.empty()) {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return Die(SDL_GetError());
        win = SDL_CreateWindow("Yharnam", 1720, 720,
                               SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!win) return Die(SDL_GetError());
        ctx.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
        Uint32 n;
        const char *const *e = SDL_Vulkan_GetInstanceExtensions(&n);
        ext.assign(e, e + n);
    } else {
        lib = dlopen("libvulkan.so.1", RTLD_NOW);
        if (lib) ctx.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
    }
    if (!ctx.gipa) return Die("no Vulkan loader");
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ii.pApplicationInfo = &ai;
    ii.enabledExtensionCount = uint32_t(ext.size());
    ii.ppEnabledExtensionNames = ext.data();
    FN(CreateInstance);
    if (CreateInstance(&ii, nullptr, &ctx.inst)) return Die("vkCreateInstance");
    FN(EnumeratePhysicalDevices);
    FN(GetPhysicalDeviceQueueFamilyProperties);
    FN(CreateDevice);
    FN(GetDeviceQueue);
    FN(DestroyDevice);
    FN(DestroyInstance);
    uint32_t n = 1;
    VkPhysicalDevice pd = VK_NULL_HANDLE;
    EnumeratePhysicalDevices(ctx.inst, &n, &pd);
    if (!pd) return Die("no GPU");
    uint32_t qn = 0;
    GetPhysicalDeviceQueueFamilyProperties(pd, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> q(qn);
    GetPhysicalDeviceQueueFamilyProperties(pd, &qn, q.data());
    uint32_t fam = 0;
    while (fam < qn && !(q[fam].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++fam;
    float one = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = fam;
    qi.queueCount = 1;
    qi.pQueuePriorities = &one;
    VkPhysicalDeviceFeatures fe{};
    fe.textureCompressionBC = VK_TRUE;
    const char *sw = "VK_KHR_swapchain";
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.pEnabledFeatures = &fe;
    di.enabledExtensionCount = win ? 1 : 0;
    di.ppEnabledExtensionNames = &sw;
    VkDevice dev;
    if (CreateDevice(pd, &di, nullptr, &dev)) return Die("vkCreateDevice");
    VkQueue queue;
    GetDeviceQueue(dev, fam, 0, &queue);
    int rc = 0;
    {
        MapView view(map, lang == "polpl");
        if (!state.empty() && !view.pins.Load(state)) return Die(view.pins.error);
        view.Bind();
        Gfx g;
        if (!g.Init({ctx.inst, pd, dev, queue, fam, VK_API_VERSION_1_1, Load, &ctx}, map, view,
                    art + "/native-font.ttf", art + "/fallback.ttf", 3) ||
            !g.Sheets(map, view))
            return Die(g.error);
        auto setup = [&] {
            ImGui::GetIO().DisplaySize = {float(W), float(H)};
            if (page >= 0) view.SetPage(page);
            if (level >= 0) view.SetLevel(level);
            if (!std::isnan(cx)) view.SetCenter(cx, cy);
            if (zoom > 0) view.SetZoom(zoom);
            if (!kinds.empty()) view.ShowKinds(kinds);
            if (demo) { // a save that never was, to see how the states look
                view.progress.Lamps([](uint32_t f) { return int(f / 10 % 3 != 0); });
                view.progress.Step([](uint32_t f) { return int(f / 10 % 2); }, 1 << 20);
                view.travel = TravelState::Ready;
            }
            view.SetList(panel ? List::Points : menu ? List::Menu : lamps ? List::Lamps : List::None);
            view.SetAsk(ask == "travel"  ? Ask::Travel
                        : ask == "stamp" ? Ask::Stamp
                        : ask == "clear" ? Ask::Clear
                                         : Ask::None,
                        6);
            view.UsePad(pad);
            view.pins.sea = !paper;
        };
        VkCommandPool pool;
        VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        ci.queueFamilyIndex = fam;
        g.CreateCommandPool(dev, &ci, nullptr, &pool);
        VkCommandBuffer cb[4];
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool = pool;
        ca.commandBufferCount = 4;
        g.AllocateCommandBuffers(dev, &ca, cb);
        VkCommandBufferBeginInfo be{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        if (!win) {
            if (!g.Resize(W, H)) return Die(g.error);
            view.Open(me);
            setup();
            ImGui::GetIO().DeltaTime = 1 / 60.f;
            ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            if (fit) {
                g.BeginCommandBuffer(cb[0], &be);
                g.Record(cb[0], view, me);
                g.EndCommandBuffer(cb[0]);
                VkSubmitInfo s0{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                s0.commandBufferCount = 1;
                s0.pCommandBuffers = &cb[0];
                g.QueueSubmit(queue, 1, &s0, VK_NULL_HANDLE);
                g.QueueWaitIdle(queue);
                view.Fit();
            }
            VkBuffer buf;
            VkDeviceMemory mem;
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            bi.size = VkDeviceSize(W) * H * 4;
            bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            g.CreateBuffer(dev, &bi, nullptr, &buf);
            VkMemoryRequirements r;
            g.GetBufferMemoryRequirements(dev, buf, &r);
            VkPhysicalDeviceMemoryProperties mp;
            g.GetPhysicalDeviceMemoryProperties(pd, &mp);
            VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ma.allocationSize = r.size;
            const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                               VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
            for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
                if ((r.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & want) == want) {
                    ma.memoryTypeIndex = i;
                    break;
                }
            g.AllocateMemory(dev, &ma, nullptr, &mem);
            g.BindBufferMemory(dev, buf, mem, 0);
            g.BeginCommandBuffer(cb[1], &be);
            g.Record(cb[1], view, me);
            VkBufferImageCopy c{};
            c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            c.imageExtent = {W, H, 1};
            VkImageMemoryBarrier mb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            mb.srcQueueFamilyIndex = mb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            mb.image = g.image();
            mb.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            mb.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            mb.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            mb.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            mb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            g.CmdPipelineBarrier(cb[1], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &mb);
            g.CmdCopyImageToBuffer(cb[1], g.image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &c);
            g.EndCommandBuffer(cb[1]);
            VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            su.commandBufferCount = 1;
            su.pCommandBuffers = &cb[1];
            if (g.QueueSubmit(queue, 1, &su, VK_NULL_HANDLE)) return Die("submit");
            g.QueueWaitIdle(queue);
            void *p;
            g.MapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, &p);
            stbi_write_png_compression_level = 3;
            const int ok = stbi_write_png(shot.c_str(), int(W), int(H), 4, p, int(W) * 4);
            g.DestroyBuffer(dev, buf, nullptr);
            g.FreeMemory(dev, mem, nullptr);
            if (!ok) return Die("cannot write " + shot);
            std::printf("%s: data %.0f ms, group %d\n", shot.c_str(), load,
                        me.valid ? map.GroupAt(me.block, me.x, me.z) : -1);
        } else {
            ImGui_ImplSDL3_InitForVulkan(win);
            SDL_HideCursor();
            VkSurfaceKHR sf;
            if (!SDL_Vulkan_CreateSurface(win, ctx.inst, nullptr, &sf)) return Die(SDL_GetError());
            FN(CreateSwapchainKHR);
            FN(DestroySwapchainKHR);
            FN(GetSwapchainImagesKHR);
            FN(AcquireNextImageKHR);
            FN(QueuePresentKHR);
            FN(GetPhysicalDeviceSurfaceCapabilitiesKHR);
            FN(DestroySurfaceKHR);
            FN(GetPhysicalDeviceSurfaceSupportKHR);
            VkBool32 can = 0;
            GetPhysicalDeviceSurfaceSupportKHR(pd, fam, sf, &can);
            if (!can) return Die("this queue cannot present");
            Gfx::Target target;
            const VkFormat fmt = VK_FORMAT_B8G8R8A8_UNORM;
            if (!g.MakeTarget(fmt, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, target))
                return Die(g.error);
            VkSwapchainKHR sc = VK_NULL_HANDLE;
            std::vector<VkImageView> vw;
            std::vector<VkFramebuffer> fb;
            std::vector<VkSemaphore> done;
            VkSemaphore got;
            VkFence fence;
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            g.CreateSemaphore(dev, &si, nullptr, &got);
            g.CreateFence(dev, &fi, nullptr, &fence);
            auto drop = [&] {
                g.DeviceWaitIdle(dev);
                for (auto x : fb) g.DestroyFramebuffer(dev, x, nullptr);
                for (auto x : vw) g.DestroyImageView(dev, x, nullptr);
                for (auto x : done) g.DestroySemaphore(dev, x, nullptr);
                fb.clear();
                vw.clear();
                done.clear();
            };
            bool run = true, fresh = true, first = true;
            while (run) {
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    ImGui_ImplSDL3_ProcessEvent(&e);
                    if (e.type == SDL_EVENT_QUIT) run = false;
                    if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
                    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) reader.Axis(e.gaxis.axis, e.gaxis.value / 32767.f);
                    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP)
                        reader.Button(e.gbutton.button, e.gbutton.down);
                    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) fresh = true;
                }
                if (fresh) {
                    drop();
                    int w, h;
                    SDL_GetWindowSizeInPixels(win, &w, &h);
                    if (w < 1 || h < 1) {
                        SDL_Delay(50);
                        continue;
                    }
                    W = uint32_t(w);
                    H = uint32_t(h);
                    VkSurfaceCapabilitiesKHR sc_;
                    GetPhysicalDeviceSurfaceCapabilitiesKHR(pd, sf, &sc_);
                    VkSwapchainCreateInfoKHR s{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
                    s.surface = sf;
                    s.minImageCount = std::max(3u, sc_.minImageCount);
                    s.imageFormat = fmt;
                    s.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
                    s.imageExtent = {W, H};
                    s.imageArrayLayers = 1;
                    s.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
                    s.preTransform = sc_.currentTransform;
                    s.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
                    s.presentMode = VK_PRESENT_MODE_FIFO_KHR;
                    s.clipped = VK_TRUE;
                    s.oldSwapchain = sc;
                    VkSwapchainKHR nw;
                    if (CreateSwapchainKHR(dev, &s, nullptr, &nw)) {
                        rc = Die("swapchain");
                        break;
                    }
                    if (sc) DestroySwapchainKHR(dev, sc, nullptr);
                    sc = nw;
                    uint32_t k = 0;
                    GetSwapchainImagesKHR(dev, sc, &k, nullptr);
                    std::vector<VkImage> im(k);
                    GetSwapchainImagesKHR(dev, sc, &k, im.data());
                    for (VkImage x : im) {
                        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                        vi.image = x;
                        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
                        vi.format = fmt;
                        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                        VkImageView v;
                        g.CreateImageView(dev, &vi, nullptr, &v);
                        vw.push_back(v);
                        VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
                        f.renderPass = target.pass;
                        f.attachmentCount = 1;
                        f.pAttachments = &v;
                        f.width = W;
                        f.height = H;
                        f.layers = 1;
                        VkFramebuffer b;
                        g.CreateFramebuffer(dev, &f, nullptr, &b);
                        fb.push_back(b);
                        VkSemaphore d;
                        g.CreateSemaphore(dev, &si, nullptr, &d);
                        done.push_back(d);
                    }
                    if (!g.Resize(W, H)) {
                        rc = Die(g.error);
                        break;
                    }
                    fresh = false;
                }
                uint32_t i;
                const VkResult ar = AcquireNextImageKHR(dev, sc, UINT64_MAX, got, VK_NULL_HANDLE, &i);
                if (ar == VK_ERROR_OUT_OF_DATE_KHR) {
                    fresh = true;
                    continue;
                }
                ImGui_ImplSDL3_NewFrame();
                if (first) {
                    view.Open(me);
                    setup();
                    first = false;
                }
                // WASD walks the hunter, to try the marker and the floors.
                if (me.valid) {
                    const bool *k = SDL_GetKeyboardState(nullptr);
                    const float mx = float(k[SDL_SCANCODE_D] - k[SDL_SCANCODE_A]),
                                my = float(k[SDL_SCANCODE_S] - k[SDL_SCANCODE_W]);
                    if (mx || my) {
                        const float s = 12 * ImGui::GetIO().DeltaTime;
                        me.z -= mx * s;
                        me.x -= my * s;
                        me.yaw = std::atan2(my, mx);
                    }
                }
                view.Pad(reader.Take());
                g.BeginCommandBuffer(cb[0], &be);
                g.Record(cb[0], view, me);
                g.Compose(cb[0], target, fb[i], W, H);
                g.EndCommandBuffer(cb[0]);
                const VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
                VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                su.waitSemaphoreCount = 1;
                su.pWaitSemaphores = &got;
                su.pWaitDstStageMask = &st;
                su.commandBufferCount = 1;
                su.pCommandBuffers = &cb[0];
                su.signalSemaphoreCount = 1;
                su.pSignalSemaphores = &done[i];
                g.QueueSubmit(queue, 1, &su, fence);
                VkPresentInfoKHR pr{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
                pr.waitSemaphoreCount = 1;
                pr.pWaitSemaphores = &done[i];
                pr.swapchainCount = 1;
                pr.pSwapchains = &sc;
                pr.pImageIndices = &i;
                const VkResult r = QueuePresentKHR(queue, &pr);
                if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) fresh = true;
                g.WaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX);
                g.ResetFences(dev, 1, &fence);
                if (view.want_close) run = false;
            }
            drop();
            if (sc) DestroySwapchainKHR(dev, sc, nullptr);
            g.DropTarget(target);
            g.DestroySemaphore(dev, got, nullptr);
            g.DestroyFence(dev, fence, nullptr);
            ImGui_ImplSDL3_Shutdown();
            DestroySurfaceKHR(ctx.inst, sf, nullptr);
        }
        g.DestroyCommandPool(dev, pool, nullptr);
    }
    DestroyDevice(dev, nullptr);
    DestroyInstance(ctx.inst, nullptr);
    if (win) {
        SDL_DestroyWindow(win);
        SDL_Quit();
    }
    return rc;
}
