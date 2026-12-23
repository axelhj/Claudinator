#include "shader_src.hpp"
#include "vulkan_buffer.hpp"
#include "vulkan_context.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_shader.hpp"
#include "vulkan_swapchain.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <array>
#include <cstdio>
#include <exception>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace {
struct QuitSDL {
    ~QuitSDL() { SDL_Quit(); }
};

struct WaitForDevice {
    VkDevice device;
    ~WaitForDevice() { vkDeviceWaitIdle(device); }
};

struct DestroyPipelineLayout {
    VkDevice device;
    void operator()(VkPipelineLayout layout) const { vkDestroyPipelineLayout(device, layout, nullptr); }
};

std::vector<std::uint32_t> compile(vk::ShaderStage stage, const char* text) {
    std::string log;
    auto words = vk::compileShader(stage, {text, {"Vulkan smoke test"}}, log);
    if (words.empty()) throw std::runtime_error(log);
    return words;
}

} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const QuitSDL quit;

    try {
        if (!SDL_Vulkan_LoadLibrary(TOWN_VULKAN_LOADER))
            throw std::runtime_error(SDL_GetError());

        const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("town Vulkan smoke test", 320, 240, SDL_WINDOW_VULKAN),
            SDL_DestroyWindow);
        if (!window) throw std::runtime_error(SDL_GetError());

        const auto context = vk::Context::create(window.get());
        SDL_PumpEvents();
        const auto swapchain = vk::Swapchain::create(*context, {320, 240});
        constexpr std::array positions{-0.5f, 0.5f, 0.5f, 0.5f, 0.0f, -0.5f};
        const auto vertices = vk::UploadBuffer::create(*context, sizeof positions, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        vertices->write(std::as_bytes(std::span(positions)));

        const auto vertex = compile(vk::ShaderStage::vertex, R"(#version 460 core
layout(location = 0) in vec2 position;
void main() { gl_Position = vec4(position, 0.0, 1.0); }
)");
        const auto fragment = compile(vk::ShaderStage::fragment, R"(#version 460 core
layout(location = 0) out vec4 color;
void main() { color = vec4(0.9, 0.35, 0.15, 1.0); }
)");

        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        VkPipelineLayout handle = VK_NULL_HANDLE;
        vk::require(vkCreatePipelineLayout(context->device(), &layoutInfo, nullptr, &handle),
                    "vkCreatePipelineLayout");
        const std::unique_ptr<std::remove_pointer_t<VkPipelineLayout>, DestroyPipelineLayout> layout(
            handle, {context->device()});
        constexpr VkVertexInputBindingDescription binding{0, sizeof(float) * 2, VK_VERTEX_INPUT_RATE_VERTEX};
        constexpr VkVertexInputAttributeDescription attribute{0, 0, VK_FORMAT_R32G32_SFLOAT, 0};
        const auto pipeline = vk::GraphicsPipeline::create(context->device(), {
            swapchain->renderPass(), layout.get(), vertex, fragment,
            std::span(&binding, 1), std::span(&attribute, 1)
        });

        const WaitForDevice finish{context->device()};
        const auto draw = [&](VkCommandBuffer commands) {
            pipeline->bind(commands, swapchain->extent());
            const VkBuffer buffer = vertices->handle();
            constexpr VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &offset);
            vkCmdDraw(commands, 3, 1, 0, 0);
        };
        for (int frame = 0; frame < 3; ++frame) {
            SDL_PumpEvents();
            if (!swapchain->present({{0.12f, 0.25f, 0.45f, 1.0f}}, draw))
                throw std::runtime_error("Vulkan swapchain changed during smoke test");
        }

        VkPhysicalDeviceProperties properties{};
#if defined(__APPLE__)
        VkPhysicalDeviceDriverProperties driver{};
        driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 details{};
        details.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        details.pNext = &driver;
        vkGetPhysicalDeviceProperties2(context->physicalDevice(), &details);
        if (driver.driverID != VK_DRIVER_ID_MESA_KOSMICKRISP)
            throw std::runtime_error("The bundled KosmicKrisp driver was not selected");
        properties = details.properties;
#else
        vkGetPhysicalDeviceProperties(context->physicalDevice(), &properties);
#endif
        std::printf("Vulkan %u.%u: %s\n", VK_API_VERSION_MAJOR(properties.apiVersion),
                    VK_API_VERSION_MINOR(properties.apiVersion), properties.deviceName);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
