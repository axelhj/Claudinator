#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <mutex>

struct SDL_Window;

namespace vk {

void require(VkResult result, const char* operation);

std::uint32_t findMemoryType(VkPhysicalDevice device, std::uint32_t compatibleTypes,
                             VkMemoryPropertyFlags required);

class Context {
public:

    static std::unique_ptr<Context> create(SDL_Window* window);
    ~Context();

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    VkInstance instance() const { return instance_; }
    VkSurfaceKHR surface() const { return surface_; }
    VkPhysicalDevice physicalDevice() const { return physicalDevice_; }
    VkDevice device() const { return device_; }
    bool dualSourceBlend() const { return dualSourceBlend_; }
    // At startup the menu can submit while the worker bakes textures on this queue.
    mutable std::mutex startupQueue;
    VkQueue queue() const { return queue_; }
    std::uint32_t queueFamily() const { return queueFamily_; }

private:
    Context() = default;
    void initialize(SDL_Window* window);

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::uint32_t queueFamily_ = 0;
    bool dualSourceBlend_ = false;
};

}
