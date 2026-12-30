#pragma once

#include <vulkan/vulkan.h>

#include <functional>
#include <memory>
#include <vector>

namespace vk {

class Context;
class UploadBuffer;

class Swapchain {
public:

    static std::unique_ptr<Swapchain> create(const Context& context, VkExtent2D pixelSize, bool uncapped = false);
    ~Swapchain();

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    VkRenderPass renderPass() const { return renderPass_; }
    VkExtent2D extent() const { return extent_; }
    void finishFrame() const;
    VkFormat format() const { return format_; }
    std::uint32_t imageCount() const { return static_cast<std::uint32_t>(targets_.size()); }

    bool present(VkClearColorValue clear, const std::function<void(VkCommandBuffer)>& draw,
                 const std::function<void(VkCommandBuffer)>& beforePresent = {},
                 std::vector<unsigned char>* screenshot = nullptr);

private:
    explicit Swapchain(const Context& context);
    void initialize(VkExtent2D pixelSize, bool uncapped);
    void createSurfaceImages(VkExtent2D pixelSize, bool uncapped);
    void createOffscreenImages(VkExtent2D pixelSize);
    void recordScreenshot(VkImage image);
    void readScreenshot(std::vector<unsigned char>& rgb) const;

    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory ownedMemory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        VkSemaphore ready = VK_NULL_HANDLE;
    };

    const Context& context_;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkCommandBuffer commands_ = VK_NULL_HANDLE;
    VkFence completed_ = VK_NULL_HANDLE;
    VkSemaphore acquired_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    bool canReadback_ = false;
    std::unique_ptr<UploadBuffer> readback_;
    std::vector<Target> targets_;
};

}
