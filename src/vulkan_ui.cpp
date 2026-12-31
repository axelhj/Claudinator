#include "vulkan_ui.hpp"

#include "vulkan_context.hpp"
#include "vulkan_swapchain.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace vk {

std::unique_ptr<Ui> Ui::create(SDL_Window* window, const Context& context, const Swapchain& swapchain) {
    if (ImGui::GetCurrentContext()) throw std::logic_error("The game already has an ImGui context");
    std::unique_ptr<Ui> ui(new Ui(context.device()));
    ui->initialize(window, context, swapchain);
    return ui;
}

Ui::~Ui() {
    if (vulkanReady_) {
        vkDeviceWaitIdle(device_);
        ImGui_ImplVulkan_Shutdown();
    }
    if (sdlReady_) ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void Ui::initialize(SDL_Window* window, const Context& context, const Swapchain& swapchain) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImFontConfig font;
    const float density = std::max(1.0f, SDL_GetWindowPixelDensity(window));
    font.SizePixels = 20.0f * std::max(1.0f, SDL_GetWindowDisplayScale(window) / density);
    font.RasterizerDensity = density;
#if defined(_WIN32)
    constexpr const char* systemFont = "C:/Windows/Fonts/segoeui.ttf";
#elif defined(__APPLE__)
    constexpr const char* systemFont = "/System/Library/Fonts/Supplemental/Arial.ttf";
#else
    constexpr const char* systemFont = nullptr;
#endif
    if (!systemFont || !std::filesystem::exists(systemFont)
        || !io.Fonts->AddFontFromFileTTF(systemFont, font.SizePixels, &font))
        io.Fonts->AddFontDefault(&font);

    sdlReady_ = ImGui_ImplSDL3_InitForVulkan(window);
    if (!sdlReady_) throw std::runtime_error("ImGui SDL Vulkan initialization failed");

    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = VK_API_VERSION_1_1;
    info.Instance = context.instance();
    info.PhysicalDevice = context.physicalDevice();
    info.Device = device_;
    info.QueueFamily = context.queueFamily();
    info.Queue = context.queue();
    // The map may hold 160 home, 160 remote and 192 atlas textures
    // simultaneously, plus new uploads, overviews, minimap and fonts.
    info.DescriptorPoolSize = 1024;
    info.MinImageCount = 2;
    info.ImageCount = swapchain.imageCount();
    info.PipelineInfoMain.RenderPass = swapchain.renderPass();
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

    vulkanReady_ = ImGui_ImplVulkan_Init(&info);
    if (!vulkanReady_) throw std::runtime_error("ImGui Vulkan initialization failed");
}

void Ui::newFrame() const {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void Ui::draw(VkCommandBuffer commands) const {
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commands);
}

}
