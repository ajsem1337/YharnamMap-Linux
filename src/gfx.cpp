// SPDX-License-Identifier: GPL-3.0-or-later
#include "gfx.h"
#include "../third_party/imgui/backends/imgui_impl_vulkan.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <unistd.h>
#include "../build/quad.vert.h"
#include "../build/compose.frag.h"
namespace ym {
static void Ok(VkResult r, const char *what) {
    if (r < 0) throw std::runtime_error(std::string(what) + " failed: " + std::to_string(int(r)));
}
struct Push {
    int mode;
    float white;
    int32_t x, y;
    float alpha;
}; // shaders/compose.frag
static constexpr VkFormat kColor = VK_FORMAT_R8G8B8A8_UNORM;
uint32_t Gfx::Memory(uint32_t bits, VkMemoryPropertyFlags f) const {
    VkPhysicalDeviceMemoryProperties p;
    GetPhysicalDeviceMemoryProperties(d_.physical, &p);
    for (uint32_t i = 0; i < p.memoryTypeCount; ++i)
        if ((bits >> i & 1) && (p.memoryTypes[i].propertyFlags & f) == f) return i;
    throw std::runtime_error("no memory of the needed kind");
}
bool Gfx::Init(const Device &d, const MapData &map, MapView &view, const std::string &font, const std::string &fallback,
               uint32_t frames) try {
    d_ = d;
#define X(n)                                                                                                           \
    n = reinterpret_cast<PFN_vk##n>(d.load("vk" #n, d.user));                                                          \
    if (!n) throw std::runtime_error("no vk" #n);
    YM_INSTANCE_FN(X)
    YM_DEVICE_FN(X)
#undef X
    VkFormatProperties fp;
    GetPhysicalDeviceFormatProperties(d.physical, VK_FORMAT_BC7_UNORM_BLOCK, &fp);
    if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
        throw std::runtime_error("the GPU has no BC7 textures");
    IMGUI_CHECKVERSION();
    imgui = ImGui::CreateContext();
    ImGui::SetCurrentContext(imgui);
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    if (access(font.c_str(), R_OK) == 0) view.font = io.Fonts->AddFontFromFileTTF(font.c_str(), 32);
    if (access(fallback.c_str(), R_OK) == 0) {
        ImFontConfig c;
        c.MergeMode = view.font != nullptr;
        ImFont *f = io.Fonts->AddFontFromFileTTF(fallback.c_str(), 32, &c);
        if (!view.font) view.font = f;
    }
    if (!view.font) view.font = io.Fonts->AddFontDefault();
    // Its pass: cleared, and ready to be sampled or copied afterwards.
    VkAttachmentDescription a{};
    a.format = kColor;
    a.samples = VK_SAMPLE_COUNT_1_BIT;
    a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkAttachmentReference ar{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp{};
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1;
    sp.pColorAttachments = &ar;
    const VkPipelineStageFlags co = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                               rd = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubpassDependency dep[2] = {{VK_SUBPASS_EXTERNAL, 0, rd | co, co,
                                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, 0},
                                  {0, VK_SUBPASS_EXTERNAL, co, rd, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT, 0}};
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount = 1;
    rp.pAttachments = &a;
    rp.subpassCount = 1;
    rp.pSubpasses = &sp;
    rp.dependencyCount = 2;
    rp.pDependencies = dep;
    Ok(CreateRenderPass(d.device, &rp, nullptr, &pass_), "render pass");
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.maxLod = VK_LOD_CLAMP_NONE;
    si.mipLodBias = -.35f;
    Ok(CreateSampler(d.device, &si, nullptr, &linear_), "sampler"); // repeats: the table and the plates are tiles
    // The backend asks for window functions too, which only its own helpers call: without them, a stub.
    const auto load = [](const char *n, void *u) -> PFN_vkVoidFunction {
        const Device *x = static_cast<Device *>(u);
        PFN_vkVoidFunction f = x->load(n, x->user);
        return f ? f
                 : reinterpret_cast<PFN_vkVoidFunction>(+[]() -> VkResult { return VK_ERROR_EXTENSION_NOT_PRESENT; });
    };
    if (!ImGui_ImplVulkan_LoadFunctions(d.api, load, &d_)) throw std::runtime_error("imgui: functions");
    ImGui_ImplVulkan_InitInfo in{};
    in.ApiVersion = d.api;
    in.Instance = d.instance;
    in.PhysicalDevice = d.physical;
    in.Device = d.device;
    in.QueueFamily = d.family;
    in.Queue = d.queue;
    in.DescriptorPoolSize = uint32_t(map.textures.size()) + 16;
    in.MinImageCount = 2;
    in.ImageCount = std::max(2u, frames);
    in.PipelineInfoMain.RenderPass = pass_;
    if (!(backend_ = ImGui_ImplVulkan_Init(&in))) throw std::runtime_error("imgui: Vulkan backend");
    VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
                                   nullptr};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = 1;
    dl.pBindings = &b;
    Ok(CreateDescriptorSetLayout(d.device, &dl, nullptr, &dsl_), "set layout");
    VkPushConstantRange pr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pc.setLayoutCount = 1;
    pc.pSetLayouts = &dsl_;
    pc.pushConstantRangeCount = 1;
    pc.pPushConstantRanges = &pr;
    Ok(CreatePipelineLayout(d.device, &pc, nullptr, &pl_), "pipeline layout");
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = 2;
    dp.poolSizeCount = 1;
    dp.pPoolSizes = &ps;
    Ok(CreateDescriptorPool(d.device, &dp, nullptr, &pool_), "descriptor pool");
    VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    da.descriptorPool = pool_;
    da.descriptorSetCount = 1;
    da.pSetLayouts = &dsl_;
    Ok(AllocateDescriptorSets(d.device, &da, &map_.set), "descriptor set");
    Ok(AllocateDescriptorSets(d.device, &da, &strip_.set), "descriptor set");
    tex_.assign(map.textures.size(), {});
    view.textures.assign(map.textures.size(), ImTextureID{});
    Upload(map, view, true);
    return true;
} catch (const std::exception &e) {
    error = e.what();
    return false;
}

bool Gfx::Sheets(const MapData &map, MapView &view) try {
    ImGui::SetCurrentContext(imgui);
    Upload(map, view, false);
    return true;
} catch (const std::exception &e) {
    error = e.what();
    return false;
}
void Gfx::Upload(const MapData &map, MapView &view, bool signs) {
    const auto due = [&](size_t i) { return !tex_[i].i && (!signs || map.textures[i].name == "signs"); };
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkDeviceSize total = 0;
    for (size_t i = 0; i < map.textures.size(); ++i)
        if (due(i)) total = std::max<VkDeviceSize>(total, map.textures[i].size);
    if (!total) return;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = total;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    Ok(CreateBuffer(d_.device, &bi, nullptr, &buf), "buffer");
    VkMemoryRequirements r;
    GetBufferMemoryRequirements(d_.device, buf, &r);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = r.size;
    ai.memoryTypeIndex =
        Memory(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    Ok(AllocateMemory(d_.device, &ai, nullptr, &mem), "staging");
    BindBufferMemory(d_.device, buf, mem, 0);
    void *p;
    Ok(MapMemory(d_.device, mem, 0, VK_WHOLE_SIZE, 0, &p), "map");
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    ci.queueFamilyIndex = d_.family;
    Ok(CreateCommandPool(d_.device, &ci, nullptr, &pool), "command pool");
    VkCommandBuffer c;
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = pool;
    ca.commandBufferCount = 1;
    Ok(AllocateCommandBuffers(d_.device, &ca, &c), "command buffer");
    for (size_t n = 0; n < map.textures.size(); ++n) {
        if (!due(n)) continue;
        const Texture &t = map.textures[n];
        std::memcpy(p, map.Pixels(t), t.size);
        Tex &x = tex_[n];
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = VK_FORMAT_BC7_UNORM_BLOCK;
        ii.extent = {uint32_t(t.w), uint32_t(t.h), 1};
        ii.mipLevels = uint32_t(t.levels);
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        Ok(CreateImage(d_.device, &ii, nullptr, &x.i), "image");
        GetImageMemoryRequirements(d_.device, x.i, &r);
        ai.allocationSize = r.size;
        ai.memoryTypeIndex = Memory(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        Ok(AllocateMemory(d_.device, &ai, nullptr, &x.m), "texture memory");
        BindImageMemory(d_.device, x.i, x.m, 0);
        ResetCommandBuffer(c, 0);
        VkCommandBufferBeginInfo be{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        be.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        BeginCommandBuffer(c, &be);
        VkImageMemoryBarrier mb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        mb.srcQueueFamilyIndex = mb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        mb.image = x.i;
        mb.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(t.levels), 0, 1};
        mb.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        CmdPipelineBarrier(c, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &mb);
        std::vector<VkBufferImageCopy> cp;
        VkDeviceSize o = 0;
        for (int l = 0, w = t.w, h = t.h; l < t.levels; ++l, w = std::max(1, w / 2), h = std::max(1, h / 2)) {
            VkBufferImageCopy q{};
            q.bufferOffset = o;
            q.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(l), 0, 1};
            q.imageExtent = {uint32_t(w), uint32_t(h), 1};
            cp.push_back(q);
            o += VkDeviceSize((w + 3) / 4) * ((h + 3) / 4) * 16;
        }
        CmdCopyBufferToImage(c, buf, x.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(cp.size()), cp.data());
        mb.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        mb.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        CmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &mb);
        EndCommandBuffer(c);
        VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        su.commandBufferCount = 1;
        su.pCommandBuffers = &c;
        Ok(QueueSubmit(d_.queue, 1, &su, VK_NULL_HANDLE), "submit");
        QueueWaitIdle(d_.queue);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = x.i;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = ii.format;
        vi.subresourceRange = mb.subresourceRange;
        Ok(CreateImageView(d_.device, &vi, nullptr, &x.v), "view");
        view.textures[n] =
            (ImTextureID)ImGui_ImplVulkan_AddTexture(linear_, x.v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    DestroyCommandPool(d_.device, pool, nullptr);
    DestroyBuffer(d_.device, buf, nullptr);
    FreeMemory(d_.device, mem, nullptr);
}
void Gfx::Drop(Canvas &c) {
    if (c.fb) DestroyFramebuffer(d_.device, c.fb, nullptr);
    if (c.view) DestroyImageView(d_.device, c.view, nullptr);
    if (c.image) DestroyImage(d_.device, c.image, nullptr);
    if (c.mem) FreeMemory(d_.device, c.mem, nullptr);
    c = {.set = c.set};
}
void Gfx::Make(Canvas &c, uint32_t w, uint32_t h) {
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = kColor;
    ii.extent = {w, h, 1};
    ii.mipLevels = ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    Ok(CreateImage(d_.device, &ii, nullptr, &c.image), "map image");
    VkMemoryRequirements r;
    GetImageMemoryRequirements(d_.device, c.image, &r);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = r.size;
    ai.memoryTypeIndex = Memory(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    Ok(AllocateMemory(d_.device, &ai, nullptr, &c.mem), "map memory");
    BindImageMemory(d_.device, c.image, c.mem, 0);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = c.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = kColor;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    Ok(CreateImageView(d_.device, &vi, nullptr, &c.view), "map view");
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.renderPass = pass_;
    fi.attachmentCount = 1;
    fi.pAttachments = &c.view;
    fi.width = w;
    fi.height = h;
    fi.layers = 1;
    Ok(CreateFramebuffer(d_.device, &fi, nullptr, &c.fb), "map framebuffer");
    VkDescriptorImageInfo di{linear_, c.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet ws{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    ws.dstSet = c.set;
    ws.descriptorCount = 1;
    ws.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    ws.pImageInfo = &di;
    UpdateDescriptorSets(d_.device, 1, &ws, 0, nullptr);
}
bool Gfx::Resize(uint32_t w, uint32_t h) try {
    if (w == w_ && h == h_ && map_.image) return true;
    if (map_.image) QueueWaitIdle(d_.queue);
    Drop(map_);
    w_ = w;
    h_ = h;
    Make(map_, w, h);
    return true;
} catch (const std::exception &e) {
    error = e.what();
    return false;
}
void Gfx::Pass(VkCommandBuffer c, const Canvas &to, uint32_t w, uint32_t h, const VkClearValue &clear) {
    VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    b.renderPass = pass_;
    b.framebuffer = to.fb;
    b.renderArea.extent = {w, h};
    b.clearValueCount = 1;
    b.pClearValues = &clear;
    // The letters the frame added go up first (its own submit), so not inside the pass.
    if (ImDrawData *dd = ImGui::GetDrawData()) {
        if (dd->Textures)
            for (ImTextureData *t : *dd->Textures)
                if (t->Status != ImTextureStatus_OK) ImGui_ImplVulkan_UpdateTexture(t);
        CmdBeginRenderPass(c, &b, VK_SUBPASS_CONTENTS_INLINE);
        ImGui_ImplVulkan_RenderDrawData(dd, c);
        CmdEndRenderPass(c);
    }
}
void Gfx::Record(VkCommandBuffer c, MapView &view, const Player &p) {
    ImGui::SetCurrentContext(imgui);
    ImGui::GetIO().DisplaySize = {float(w_), float(h_)};
    ImGui_ImplVulkan_NewFrame();
    ImGui::NewFrame();
    view.Draw(p);
    ImGui::Render();
    VkClearValue v{};
    v.color = {{.03f, .035f, .04f, 1}};
    Pass(c, map_, w_, h_, v);
}
// Where the compass is on a screen of this size.
static VkRect2D Strip(uint32_t w, uint32_t h) {
    const float k = Compass::Scale(float(w), float(h));
    const uint32_t e = std::min(w, uint32_t(std::ceil(2 * Compass::kHalf * k)));
    return {{int32_t((w - e) / 2), int32_t(Compass::kTop * k)}, {e, std::max(1u, uint32_t(Compass::kHeight * k) + 1)}};
}
bool Gfx::Record(VkCommandBuffer c, const Compass &compass, const MapView &view, uint32_t w, uint32_t h) try {
    const VkExtent2D e = Strip(w, h).extent;
    if (!HasStrip(w, h)) {
        if (strip_.image) QueueWaitIdle(d_.queue);
        Drop(strip_);
        Make(strip_, e.width, e.height);
        sw_ = w;
        sh_ = h;
    }
    ImGui::SetCurrentContext(imgui);
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = {float(e.width), float(e.height)};
    ImGui_ImplVulkan_NewFrame();
    ImGui::NewFrame();
    compass.Draw(ImGui::GetBackgroundDrawList(), view, Compass::Scale(float(w), float(h)));
    ImGui::Render();
    Pass(c, strip_, e.width, e.height, {});
    return true;
} catch (const std::exception &e) {
    error = e.what();
    return false;
}
bool Gfx::MakeTarget(VkFormat f, VkColorSpaceKHR space, VkImageLayout layout, Target &t, bool over) try {
    const bool srgb =
        f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
    t.mode = space == VK_COLOR_SPACE_HDR10_ST2084_EXT           ? 2
             : space == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT ? 3
             : srgb                                             ? 1
                                                                : 0;
    VkAttachmentDescription a{};
    a.format = f;
    a.samples = VK_SAMPLE_COUNT_1_BIT;
    a.loadOp = over ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a.initialLayout = over ? layout : VK_IMAGE_LAYOUT_UNDEFINED;
    a.finalLayout = layout;
    VkAttachmentReference ar{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp{};
    sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount = 1;
    sp.pColorAttachments = &ar;
    VkSubpassDependency dep{VK_SUBPASS_EXTERNAL,
                            0,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            0,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
                            0};
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount = 1;
    rp.pAttachments = &a;
    rp.subpassCount = 1;
    rp.pSubpasses = &sp;
    rp.dependencyCount = 1;
    rp.pDependencies = &dep;
    Ok(CreateRenderPass(d_.device, &rp, nullptr, &t.pass), "target pass");
    VkShaderModule m[2];
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    sm.codeSize = sizeof(kQuadVert);
    sm.pCode = kQuadVert;
    Ok(CreateShaderModule(d_.device, &sm, nullptr, &m[0]), "shader");
    sm.codeSize = sizeof(kComposeFrag);
    sm.pCode = kComposeFrag;
    Ok(CreateShaderModule(d_.device, &sm, nullptr, &m[1]), "shader");
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                             {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    for (int i = 0; i < 2; ++i) {
        st[i].module = m[i];
        st[i].pName = "main";
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 15;
    ba.blendEnable = over;
    ba.srcColorBlendFactor = ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstColorBlendFactor = ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    const VkDynamicState dy[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = 2;
    ds.pDynamicStates = dy;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &ds;
    gp.layout = pl_;
    gp.renderPass = t.pass;
    const VkResult r = CreateGraphicsPipelines(d_.device, VK_NULL_HANDLE, 1, &gp, nullptr, &t.pipe);
    for (VkShaderModule x : m) DestroyShaderModule(d_.device, x, nullptr);
    Ok(r, "pipeline");
    return true;
} catch (const std::exception &e) {
    error = e.what();
    return false;
}
void Gfx::DropTarget(Target &t) {
    if (t.pipe) DestroyPipeline(d_.device, t.pipe, nullptr);
    if (t.pass) DestroyRenderPass(d_.device, t.pass, nullptr);
    t = {};
}
void Gfx::Onto(VkCommandBuffer c, const Target &t, VkFramebuffer fb, VkRect2D r, const Canvas &from, float alpha) {
    VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    b.renderPass = t.pass;
    b.framebuffer = fb;
    b.renderArea = r;
    CmdBeginRenderPass(c, &b, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport v{float(r.offset.x), float(r.offset.y), float(r.extent.width), float(r.extent.height), 0, 1};
    CmdSetViewport(c, 0, 1, &v);
    CmdSetScissor(c, 0, 1, &r);
    CmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, t.pipe);
    CmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pl_, 0, 1, &from.set, 0, nullptr);
    const Push pc{t.mode, 203.f, r.offset.x, r.offset.y, alpha};
    CmdPushConstants(c, pl_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
    CmdDraw(c, 3, 1, 0, 0);
    CmdEndRenderPass(c);
}
void Gfx::Compose(VkCommandBuffer c, const Target &t, VkFramebuffer fb, uint32_t w, uint32_t h) {
    Onto(c, t, fb, {{0, 0}, {w, h}}, map_, 1);
}
void Gfx::ComposeStrip(VkCommandBuffer c, const Target &t, VkFramebuffer fb, uint32_t w, uint32_t h, float alpha) {
    Onto(c, t, fb, Strip(w, h), strip_, alpha);
}
void Gfx::Shutdown() {
    if (!d_.device || !DeviceWaitIdle) return;
    DeviceWaitIdle(d_.device);
    if (imgui) {
        ImGui::SetCurrentContext(imgui);
        if (backend_) ImGui_ImplVulkan_Shutdown();
        ImGui::DestroyContext(imgui);
        imgui = nullptr;
        backend_ = false;
    }
    Drop(map_);
    Drop(strip_);
    for (const Tex &t : tex_) {
        DestroyImageView(d_.device, t.v, nullptr);
        DestroyImage(d_.device, t.i, nullptr);
        FreeMemory(d_.device, t.m, nullptr);
    }
    tex_.clear();
    if (pool_) DestroyDescriptorPool(d_.device, pool_, nullptr);
    if (pl_) DestroyPipelineLayout(d_.device, pl_, nullptr);
    if (dsl_) DestroyDescriptorSetLayout(d_.device, dsl_, nullptr);
    if (linear_) DestroySampler(d_.device, linear_, nullptr);
    if (pass_) DestroyRenderPass(d_.device, pass_, nullptr);
    d_ = {};
}
} // namespace ym
