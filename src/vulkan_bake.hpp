#pragma once

#include <vulkan/vulkan.h>

#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace vk {

class Context;

class BakeTarget {
public:
    static std::unique_ptr<BakeTarget> create(const Context& context, std::uint32_t size,
        std::uint32_t layers, std::uint32_t mips, std::span<const VkFormat> formats,
        VkImageViewType viewType, VkFormat depthFormat = VK_FORMAT_UNDEFINED);
    static std::unique_ptr<BakeTarget> create(const Context& context, VkExtent2D extent,
        std::uint32_t layers, std::uint32_t mips, std::span<const VkFormat> formats,
        VkImageViewType viewType, VkFormat depthFormat = VK_FORMAT_UNDEFINED);
    ~BakeTarget();

    VkRenderPass renderPass() const { return renderPass_; }
    VkImageView view(std::size_t attachment = 0) const { return images_.at(attachment).sampled; }
    VkImageView depth() const { return depth_.sampled; }
    VkExtent2D extent() const { return extent_; }
    void record(VkCommandBuffer commands,
                const std::function<void(VkCommandBuffer, std::uint32_t)>& layerDraw) const;
    // Single-layer, single-mip targets can avoid a pass when no draw starts it.
    bool recordSparse(VkCommandBuffer commands, bool clearIfEmpty,
                      const std::function<void(const std::function<void()>&)>& draw) const;
    void upload(VkCommandBuffer commands, VkBuffer source) const;
    void read(VkCommandBuffer commands, std::uint32_t level, VkBuffer destination) const;

    BakeTarget(const BakeTarget&) = delete;
    BakeTarget& operator=(const BakeTarget&) = delete;

private:
    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView sampled = VK_NULL_HANDLE;
        std::vector<VkImageView> layers;
    };
    BakeTarget(const Context& context, VkExtent2D extent, std::uint32_t layers, std::uint32_t mips);
    void initialize(std::span<const VkFormat> formats, VkImageViewType type, VkFormat depthFormat);
    void createDepth(VkFormat format);
    void beginLayer(VkCommandBuffer commands, std::uint32_t layer, std::span<const VkClearValue> clears) const;
    void generateMips(VkCommandBuffer commands, VkImage image) const;

    const Context& context_;
    VkExtent2D extent_;
    std::uint32_t layers_, mips_;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    std::vector<Image> images_;
    Image depth_;
    std::vector<VkFramebuffer> framebuffers_;
};

void submitImmediate(const Context& context, const std::function<void(VkCommandBuffer)>& record);

} // namespace vk
