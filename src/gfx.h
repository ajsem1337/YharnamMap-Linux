// SPDX-License-Identifier: GPL-3.0-or-later
// Draws a MapView with Vulkan 1.0 on a device that belongs to someone else (the preview, the game).
#pragma once
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>
#include <memory>
#include <string>
#include <vector>
#include "compass.h"
#define YM_INSTANCE_FN(X) X(GetPhysicalDeviceMemoryProperties) X(GetPhysicalDeviceFormatProperties)
#define YM_DEVICE_FN(X)                                                                                                \
    X(CreateImage)                                                                                                     \
    X(DestroyImage)                                                                                                    \
    X(GetImageMemoryRequirements)                                                                                      \
    X(AllocateMemory)                                                                                                  \
    X(FreeMemory)                                                                                                      \
    X(BindImageMemory)                                                                                                 \
    X(CreateImageView) X(DestroyImageView) X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements)             \
        X(BindBufferMemory) X(MapMemory) X(UnmapMemory) X(CreateSampler) X(DestroySampler) X(CreateRenderPass)         \
            X(DestroyRenderPass) X(CreateFramebuffer) X(DestroyFramebuffer) X(CreateCommandPool) X(DestroyCommandPool) \
                X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) X(ResetCommandBuffer)              \
                    X(QueueSubmit) X(QueueWaitIdle) X(DeviceWaitIdle) X(CreateFence) X(DestroyFence) X(WaitForFences)  \
                        X(ResetFences) X(CreateSemaphore) X(DestroySemaphore) X(CreateShaderModule)                    \
                            X(DestroyShaderModule) X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout)          \
                                X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateGraphicsPipelines)            \
                                    X(DestroyPipeline) X(CreateDescriptorPool) X(DestroyDescriptorPool)                \
                                        X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CmdPipelineBarrier)        \
                                            X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) X(CmdBeginRenderPass)      \
                                                X(CmdEndRenderPass) X(CmdBindPipeline) X(CmdBindDescriptorSets)        \
                                                    X(CmdPushConstants) X(CmdSetViewport) X(CmdSetScissor) X(CmdDraw)
namespace ym {
using Loader = PFN_vkVoidFunction (*)(const char *name, void *user); // instance and device functions by name
struct Device {
    VkInstance instance;
    VkPhysicalDevice physical;
    VkDevice device;
    VkQueue queue;
    uint32_t family, api;
    Loader load;
    void *user;
};
class Gfx {
public:
    ~Gfx() { Shutdown(); }
    // Only the texture of the signs at first, which is all the compass needs; the sheets by Sheets().
    bool Init(const Device &d, const MapData &map, MapView &view, const std::string &font, const std::string &fallback,
              uint32_t frames);
    bool Sheets(const MapData &map, MapView &view); // once; waits for the queue
    bool Resize(uint32_t w, uint32_t h);
    // The map into its own image (R8G8B8A8, left ready to be read by a shader).
    void Record(VkCommandBuffer c, MapView &view, const Player &p);
    // The compass into an image of its own, clear around it.
    bool Record(VkCommandBuffer c, const Compass &compass, const MapView &view, uint32_t w, uint32_t h);
    bool HasStrip(uint32_t w, uint32_t h) const { return strip_.set && strip_.image && w == sw_ && h == sh_; }
    // Either image onto a target of this format; the pass leaves it in `layout`. The map covers what was there,
    // the compass is laid over it.
    struct Target {
        VkRenderPass pass = VK_NULL_HANDLE;
        VkPipeline pipe = VK_NULL_HANDLE;
        int mode = 0;
    };
    bool MakeTarget(VkFormat f, VkColorSpaceKHR space, VkImageLayout layout, Target &t, bool over = false);
    void DropTarget(Target &t);
    void Compose(VkCommandBuffer c, const Target &t, VkFramebuffer fb, uint32_t w, uint32_t h);
    void ComposeStrip(VkCommandBuffer c, const Target &t, VkFramebuffer fb, uint32_t w, uint32_t h, float alpha);
    void Shutdown();
    ImGuiContext *imgui = nullptr;
    std::string error;
    VkImage image() const { return map_.image; }
#define X(n) PFN_vk##n n = nullptr;
    YM_INSTANCE_FN(X)
    YM_DEVICE_FN(X)
#undef X
private:
    Device d_{};
    bool backend_ = false;
    uint32_t w_ = 0, h_ = 0;
    struct Tex {
        VkImage i;
        VkDeviceMemory m;
        VkImageView v;
    };
    std::vector<Tex> tex_;
    VkSampler linear_ = VK_NULL_HANDLE;
    struct Canvas { // drawn to, then read by the compose shader
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer fb = VK_NULL_HANDLE;
        VkDescriptorSet set = VK_NULL_HANDLE;
    } map_, strip_;
    uint32_t sw_ = 0, sh_ = 0; // the strip's size, of the screen's it was made for
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    void Upload(const MapData &map, MapView &view, bool signs);
    void Make(Canvas &c, uint32_t w, uint32_t h);
    void Drop(Canvas &c);
    void Pass(VkCommandBuffer c, const Canvas &to, uint32_t w, uint32_t h, const VkClearValue &clear);
    void Onto(VkCommandBuffer c, const Target &t, VkFramebuffer fb, VkRect2D r, const Canvas &from, float alpha);
    uint32_t Memory(uint32_t bits, VkMemoryPropertyFlags f) const;
};
} // namespace ym
