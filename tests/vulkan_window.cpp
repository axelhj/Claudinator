#include "shader_src.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_draw_bindings.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_mesh.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_shader.hpp"
#include "vulkan_swapchain.hpp"
#include "vulkan_tonemap.hpp"
#include "vulkan_texture.hpp"
#include "vulkan_ui.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <array>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {
// Compare the two edge directions against the same red triangle and green
// background. Sloping edges should have partial coverage. At native size the
// horizontal base should still switch colours within a single pixel.
void checkTriangleEdges(const std::vector<unsigned char>& rgb, VkExtent2D size, bool native) {
    const int w = int(size.width), h = int(size.height);
    const auto contrast = [&](int x, int y) {
        const auto i = std::size_t(3 * (y * w + x));
        return int(rgb[i]) - int(rgb[i + 2]);
    };
    const int high = contrast(w / 2, h / 2), low = contrast(w / 2, h * 4 / 5);
    const auto mixed = [&](int x, int y) {
        const int c = contrast(x, y);
        return c > low + 20 && c < high - 20;
    };
    int diagonal = 0, horizontal = 0;
    for (int i = -8; i <= 8; ++i) {
        const int y = h / 2 + i;
        const int x = w * 5 / 8 - y * w / (2 * h);
        for (int k = -4; k <= 4; ++k) {
            diagonal += mixed(x + k, y);
            horizontal += mixed(w / 2 + i, h * 3 / 4 + k);
        }
    }
    if (diagonal < 6 || (native && horizontal != 0))
        throw std::runtime_error("Scene filtering lost diagonal coverage or blurred a horizontal edge");
}

struct QuitSDL {
    ~QuitSDL() { SDL_Quit(); }
};

struct WaitForDevice {
    VkDevice device;
    ~WaitForDevice() { vkDeviceWaitIdle(device); }
};

struct UiTexture {
    VkDescriptorSet descriptor;
    ~UiTexture() { ImGui_ImplVulkan_RemoveTexture(descriptor); }
};

std::optional<std::string> loadProjectShader(const std::string& file) {
    std::ifstream input(std::filesystem::path(TOWN_SHADER_DIR) / file);
    if (!input) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(input), {});
}

std::vector<std::uint32_t> compile(vk::ShaderStage stage, const std::string& name,
                                   const char* text = nullptr) {
    const ShaderLoader load = [&](const std::string& file) -> std::optional<std::string> {
        if (text && file == name) return std::string(text);
        return loadProjectShader(file);
    };

    std::string log;
    const auto source = expandIncludes(name, load, log);
    if (!source) throw std::runtime_error(log);
    auto words = vk::compileShader(stage, *source, log);
    if (words.empty()) throw std::runtime_error(log);
    return words;
}

}

void checkVulkanTransitions(const vk::Context& context, const ShaderLoader& load);

int main(int argc, char** argv) {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    try {
        // The pixel checks draw into attachments and need no desktop or swapchain.
        if (mode == "--transitions") {
            const auto context = vk::Context::create(nullptr);
            checkVulkanTransitions(*context, loadProjectShader);
            return 0;
        }
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());
        const QuitSDL quit;
        if (!SDL_Vulkan_LoadLibrary(TOWN_VULKAN_LOADER))
            throw std::runtime_error(SDL_GetError());

        const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("town Vulkan smoke test", 320, 240, SDL_WINDOW_VULKAN),
            SDL_DestroyWindow);
        if (!window) throw std::runtime_error(SDL_GetError());

        const auto context = vk::Context::create(window.get());
        SDL_PumpEvents();
        const auto swapchain = vk::Swapchain::create(*context, {320, 240});
        const auto ui = vk::Ui::create(window.get(), *context, *swapchain);
        auto extent = swapchain->extent();
        if (mode == "--scaled") extent = {extent.width * 3 / 5, extent.height * 3 / 5};
        const auto scene = vk::SceneTarget::create(*context, extent);
        const auto tonemap = vk::TonemapPass::create(*context, *scene, *swapchain, loadProjectShader);
        pack::Mesh packed;
        packed.vertices.resize(3);
        packed.vertices[0].pos = {-0.5f, 0.5f, 0.75f};
        packed.vertices[1].pos = {0.5f, 0.5f, 0.75f};
        packed.vertices[2].pos = {0.0f, -0.5f, 0.75f};
        packed.indices = {0, 1, 2};
        packed.opaqueIndices = 3;
        const auto mesh = vk::PackedMesh::create(*context, packed);

        const auto vertex = compile(vk::ShaderStage::vertex, "smoke.vert", R"(#version 460 core
layout(location = 0) in vec3 position;
void main() { gl_Position = vec4(position, 1.0); }
)");
        const auto fragment = compile(vk::ShaderStage::fragment, "smoke.frag", R"(#version 460 core
#include "draw.glsl"
layout(location = 0) out vec4 color;
void main() { color = vec4(uTint, 1.0); }
)");

        const auto bounds = compile(vk::ShaderStage::vertex, "tile_bounds.vert");
        const auto draws = vk::DrawBindings::create(*context, 2);
        const auto pipeline = vk::GraphicsPipeline::create(context->device(), {
            scene->renderPass(), draws->layout(), vertex, fragment,
            std::span(&vk::kPackedBinding, 1), std::span(vk::kPackedAttributes).first(1), true
        });

        const auto boundsPipeline = vk::GraphicsPipeline::create(context->device(), {
            scene->renderPass(), draws->layout(), bounds, fragment, {}, {}, true
        });

        constexpr std::array<unsigned char, 4> red{255, 0, 0, 255};
        constexpr std::array<unsigned char, 4> green{0, 255, 0, 255};
        const auto texture = vk::Texture2D::create(*context, {1, 1}, VK_FORMAT_R8G8B8A8_UNORM);
        texture->upload(std::as_bytes(std::span(red)));
        const UiTexture icon{ImGui_ImplVulkan_AddTexture(texture->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)};
        const auto iconId = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(icon.descriptor));
        const WaitForDevice finish{context->device()};
        const auto draw = [&](VkCommandBuffer commands) {
            draws->reset();
            vk::DrawUniforms uniforms{};
            uniforms.uViewProj = glm::mat4(1.0f);
            uniforms.uMin = {-0.75f, -0.75f, 0.2f};
            uniforms.uMax = {0.75f, 0.75f, 0.5f};
            uniforms.uTint = {0.1f, 0.4f, 0.3f};
            boundsPipeline->bind(commands, scene->extent());
            draws->bind(commands, uniforms);
            vkCmdDraw(commands, 36, 1, 0, 0);

            uniforms.uTint = {0.9f, 0.35f, 0.15f};
            draws->bind(commands, uniforms);
            pipeline->bind(commands, scene->extent());
            mesh->draw(commands, 0, mesh->opaqueCount());
        };
        const auto renderScene = [&](VkCommandBuffer commands) {
            scene->record(commands, {{0.12f, 0.25f, 0.45f, 1.0f}}, draw);
        };
        const auto compose = [&](VkCommandBuffer commands) {
            tonemap->record(commands, swapchain->extent(), scene->extent(), 1.0f, 0.0f);
            ui->draw(commands);
        };
        std::vector<unsigned char> screenshot;
        for (int frame = 0; frame < 3; ++frame) {
            SDL_PumpEvents();
            // Exercise a different, odd active size and then restore the same attachments.
            scene->setExtent(frame == 1 ? VkExtent2D{extent.width * 7 / 10 + 1, extent.height * 7 / 10 + 1} : extent);
            if (frame == 1) texture->upload(std::as_bytes(std::span(green)));
            ui->newFrame();
            ImGui::GetForegroundDrawList()->AddText({12.0f, 12.0f}, IM_COL32_WHITE, "Preparing the town...");
            ImGui::GetForegroundDrawList()->AddImage(iconId, {6.0f, 36.0f}, {20.0f, 50.0f});
            ImGui::Render();
            if (!swapchain->present({{0.0f, 0.0f, 0.0f, 1.0f}}, compose, renderScene,
                                    frame >= 1 ? &screenshot : nullptr))
                throw std::runtime_error("Vulkan swapchain changed during smoke test");
            if (frame == 0) continue;
            const auto size = swapchain->extent();
            const std::size_t center = 3 * (std::size_t(size.height / 2) * size.width + size.width / 2);
            const auto scale = ImGui::GetIO().DisplayFramebufferScale;
            const std::size_t iconPixel = 3 * (std::size_t(40 * scale.y) * size.width + std::size_t(10 * scale.x));
            if (screenshot.size() != std::size_t(size.width) * size.height * 3
                || screenshot[center] <= screenshot[center + 2]
                || screenshot[0] >= screenshot[2] || screenshot[screenshot.size()-3] >= screenshot.back()
                || iconPixel + 2 >= screenshot.size()
                || screenshot[iconPixel + 1] < 240 || screenshot[iconPixel] > 15) {
                throw std::runtime_error("Vulkan screenshot is missing the triangle, background or uploaded UI texture colors");
            }
            if (frame == 2) checkTriangleEdges(screenshot, size, mode != "--scaled");
        }

        struct RecordingFailed {};
        bool propagated = false;
        try {
            swapchain->present({}, [](VkCommandBuffer) {}, [&](VkCommandBuffer commands) {
                scene->record(commands, {}, [&](VkCommandBuffer passCommands) {
                    draw(passCommands);
                    throw RecordingFailed{};
                });
            });
        } catch (const RecordingFailed&) {
            propagated = true;
        }
        if (!propagated) throw std::runtime_error("Vulkan frame recording exception did not propagate");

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
