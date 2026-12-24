#pragma once

#include <vulkan/vulkan.h>

#include <functional>
#include <memory>

namespace vk {

class Context;

class SceneTarget {
public:
    // The device must outlive the target. Synchronize before destroying it.
    static std::unique_ptr<SceneTarget> create(const Context& context, VkExtent2D extent, bool captureDepth = false,
                                               VkFormat preferredColor = VK_FORMAT_B10G11R11_UFLOAT_PACK32);
    ~SceneTarget();

    SceneTarget(const SceneTarget&) = delete;
    SceneTarget& operator=(const SceneTarget&) = delete;

    VkRenderPass renderPass() const { return renderPass_; }
    VkImageView color() const { return color_.view; }
    VkImageView depth() const { return depth_.view; }
    VkImageView depthSnapshot() const { return snapshot_.view; }
    void recordOverlay(VkCommandBuffer commands, const std::function<void(VkCommandBuffer)>& draw,
                       const std::function<void(VkCommandBuffer)>& prepare) const;
    VkExtent2D extent() const { return extent_; }
    void record(VkCommandBuffer commands, VkClearColorValue clear,
                const std::function<void(VkCommandBuffer)>& draw) const;

private:
    struct Attachment {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };

    SceneTarget(VkDevice device, VkExtent2D extent) : device_(device), extent_(extent) {}
    void initialize(const Context& context, bool captureDepth, VkFormat preferredColor);
    void recordPass(VkCommandBuffer commands, VkRenderPass pass, VkClearColorValue clear,
                    const std::function<void(VkCommandBuffer)>& draw) const;
    void createAttachment(VkPhysicalDevice physicalDevice, VkFormat format,
                          VkImageUsageFlags usage, VkImageAspectFlags aspect, Attachment& target);

    VkDevice device_;
    VkExtent2D extent_;
    Attachment color_;
    Attachment depth_, snapshot_;
    VkRenderPass renderPass_ = VK_NULL_HANDLE, overlayPass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
};

} // namespace vk
