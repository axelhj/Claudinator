#pragma once

#include "shader_src.hpp"

#include <vulkan/vulkan.h>

#include <memory>

namespace vk {

class Context;
class DrawBindings;
class GraphicsPipeline;
class SceneTarget;
class Swapchain;

class TonemapPass {
public:
    // Recreate when the scene view or swapchain render pass changes.
    static std::unique_ptr<TonemapPass> create(const Context& context, const SceneTarget& scene,
                                               const Swapchain& swapchain, const ShaderLoader& load);
    ~TonemapPass();

    TonemapPass(const TonemapPass&) = delete;
    TonemapPass& operator=(const TonemapPass&) = delete;

    void record(VkCommandBuffer commands, VkExtent2D extent, float health, float fade);

private:
    explicit TonemapPass(VkDevice device);
    void initialize(const Context& context, const SceneTarget& scene, const Swapchain& swapchain,
                    const ShaderLoader& load);

    VkDevice device_;
    VkDescriptorSetLayout texturesLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet textures_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::unique_ptr<DrawBindings> draws_;
    std::unique_ptr<GraphicsPipeline> pipeline_;
};

} // namespace vk
