#pragma once

#include <vulkan/vulkan.h>

#include <functional>
#include <memory>
#include <vector>

namespace vk {

class Context;

class Swapchain {
public:
    // The device and its surface must outlive the swapchain.
    static std::unique_ptr<Swapchain> create(const Context& context, VkExtent2D pixelSize);
    ~Swapchain();

    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    VkRenderPass renderPass() const { return renderPass_; }
    VkExtent2D extent() const { return extent_; }
    // Returns false when the window's swapchain needs to be recreated.
    bool present(VkClearColorValue clear, const std::function<void(VkCommandBuffer)>& draw);

private:
    explicit Swapchain(const Context& context) : context_(context) {}
    void initialize(VkExtent2D pixelSize);

    struct Target {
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
    std::vector<Target> targets_;
};

} // namespace vk
