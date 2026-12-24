#pragma once

#include <vulkan/vulkan.h>

#include <memory>

struct SDL_Window;

namespace vk {

class Context;
class Swapchain;

class Ui {
public:
    // The window, device and compatible render pass must outlive the UI.
    static std::unique_ptr<Ui> create(SDL_Window* window, const Context& context, const Swapchain& swapchain);
    ~Ui();

    Ui(const Ui&) = delete;
    Ui& operator=(const Ui&) = delete;

    void newFrame() const;
    void draw(VkCommandBuffer commands) const;

private:
    explicit Ui(VkDevice device) : device_(device) {}
    void initialize(SDL_Window* window, const Context& context, const Swapchain& swapchain);

    VkDevice device_;
    bool sdlReady_ = false;
    bool vulkanReady_ = false;
};

} // namespace vk
