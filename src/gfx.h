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
#include "map_view.h"
#define YM_INSTANCE_FN(X) X(GetPhysicalDeviceMemoryProperties) X(GetPhysicalDeviceFormatProperties)
#define YM_DEVICE_FN(X)                                                                                                \
    X(CreateImage)                                                                                                     \
    X(DestroyImage)                                                                                                    \
    X(GetImageMemoryRequirements)                                                                                      \
    X(AllocateMemory)                                                                                                  \
    X(FreeMemory) X(BindImageMemory) X(CreateImageView) X(DestroyImageView) X(CreateBuffer) X(DestroyBuffer)           \
        X(GetBufferMemoryRequirements) X(BindBufferMemory) X(MapMemory) X(UnmapMemory) X(CreateSampler)                \
            X(DestroySampler) X(CreateRenderPass) X(DestroyRenderPass) X(CreateFramebuffer) X(DestroyFramebuffer)      \
                X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer)             \
                    X(EndCommandBuffer) X(ResetCommandBuffer) X(QueueSubmit) X(QueueWaitIdle) X(DeviceWaitIdle)        \
                        X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(CreateSemaphore)              \
                            X(DestroySemaphore) X(CreateShaderModule) X(DestroyShaderModule)                           \
                                X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) X(CreatePipelineLayout)     \
                                    X(DestroyPipelineLayout) X(CreateGraphicsPipelines) X(DestroyPipeline)             \
                                        X(CreateDescriptorPool) X(DestroyDescriptorPool) X(AllocateDescriptorSets)     \
                                            X(UpdateDescriptorSets) X(CmdPipelineBarrier) X(CmdCopyBufferToImage)      \
                                                X(CmdCopyImageToBuffer) X(CmdBeginRenderPass) X(CmdEndRenderPass)      \
                                                    X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants)    \
                                                        X(CmdSetViewport) X(CmdSetScissor) X(CmdDraw)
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
    bool Init(const Device &d, const MapData &map, MapView &view, const std::string &font, const std::string &fallback,
              uint32_t frames);
    bool Resize(uint32_t w, uint32_t h);
    // The map into its own image (R8G8B8A8, left ready to be read by a shader).
    void Record(VkCommandBuffer c, MapView &view, const Player &p);
    // That image onto a target of this format; the pass takes it from and leaves it in `layout`.
    struct Target {
        VkRenderPass pass = VK_NULL_HANDLE;
        VkPipeline pipe = VK_NULL_HANDLE;
        int mode = 0;
    };
    bool MakeTarget(VkFormat f, VkColorSpaceKHR space, VkImageLayout layout, Target &t);
    void DropTarget(Target &t);
    void Compose(VkCommandBuffer c, const Target &t, VkFramebuffer fb, uint32_t w, uint32_t h);
    void Shutdown();
    ImGuiContext *imgui = nullptr;
    std::string error;
    VkImage image() const { return color_; }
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
    VkImage color_ = VK_NULL_HANDLE;
    VkDeviceMemory color_mem_ = VK_NULL_HANDLE;
    VkImageView color_view_ = VK_NULL_HANDLE;
    VkFramebuffer fb_ = VK_NULL_HANDLE;
    VkRenderPass pass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout pl_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    void Upload(const MapData &map, MapView &view);
    uint32_t Memory(uint32_t bits, VkMemoryPropertyFlags f) const;
    void DropColor();
};
} // namespace ym
