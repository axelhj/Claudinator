#include "app_window.hpp"

#include "map_tiles.hpp"
#include "options.hpp"
#include "resolution.hpp"
#include "vulkan_context.hpp"
#include "vulkan_buffer.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_swapchain.hpp"
#include "vulkan_texture.hpp"
#include "vulkan_tonemap.hpp"
#include "vulkan_ui.hpp"
#include "window_size.hpp"

#include <SDL3/SDL_vulkan.h>
#include <imgui_impl_vulkan.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <cstdlib>

extern "C" void townDisableCloseShortcuts(void);
#endif

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {

struct MapTexture {
    std::unique_ptr<vk::Texture2D> image;
    std::unique_ptr<vk::UploadBuffer> staging;
    VkDescriptorSet descriptor = VK_NULL_HANDLE;
    bool queued = false;
    ~MapTexture() {
        if (descriptor) ImGui_ImplVulkan_RemoveTexture(descriptor);
    }
};

struct Graphics {
    const char* base=SDL_GetBasePath();
    std::unique_ptr<vk::Context> context;
    std::unique_ptr<vk::Swapchain> swapchain;
    std::unique_ptr<vk::SceneTarget> scene;
    std::unique_ptr<vk::TonemapPass> tonemap;
    std::unique_ptr<vk::Ui> ui;
    // Keep descriptors alive even if the map cache evicts a tile mid-frame.
    std::vector<std::shared_ptr<MapTexture>> tiles, submittedTiles;
    std::function<void(VkCommandBuffer)> drawScene, prepareScene, drawGroundBackup, drawOverlay, prepareOverlay;
    std::function<void(VkCommandBuffer, bool)> timeOutput;
    std::vector<unsigned char> capture;
    float health = 1.0f;
    float fade = 0.0f;
    bool hasScene = false;
    bool captureRequested = false;
    bool rebuild = false;
    bool uncapped = false;
    bool allowOverlap = true;
    unsigned renderScale = 0;
    ResolutionScale resolution;
    VkExtent2D requestedExtent{};
    std::array<float, 2> presentationMs{};
};

std::unique_ptr<Graphics> graphics;

std::filesystem::path utf8Path(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

#if defined(__APPLE__)
void findBundledDriver() {
    if (std::getenv("VK_DRIVER_FILES") || std::getenv("VK_ICD_FILENAMES")
        || std::getenv("VK_ADD_DRIVER_FILES")) return;

    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> executable(size);
    if (_NSGetExecutablePath(executable.data(), &size) != 0)
        throw std::runtime_error("Could not locate the town executable");
    const auto contents = std::filesystem::canonical(executable.data()).parent_path().parent_path();
    const auto manifest = contents / "Resources/vulkan/icd.d/kosmickrisp_icd.json";
    if (setenv("VK_ADD_DRIVER_FILES", manifest.c_str(), 0) != 0)
        throw std::runtime_error("Could not register the bundled Vulkan driver");
}
#endif

void resize(SDL_Window* window) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w <= 0 || h <= 0 || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) return;
    auto& g = *graphics;
    if (g.swapchain && !g.rebuild && g.requestedExtent.width == unsigned(w)
        && g.requestedExtent.height == unsigned(h)) return;
    vk::require(vkDeviceWaitIdle(g.context->device()), "vkDeviceWaitIdle");
    g.swapchain.reset();
    g.swapchain = vk::Swapchain::create(*g.context, {unsigned(w), unsigned(h)}, g.uncapped);
    const auto drawable = g.swapchain->extent();
    const auto scaled = [&](std::uint32_t size) {
        if (!g.renderScale) return size;
        return std::max(1u, std::uint32_t(std::uint64_t(size) * g.renderScale / 100));
    };
    const VkExtent2D sceneExtent{scaled(drawable.width), scaled(drawable.height)};
    if (!g.scene || g.scene->capacity().width != sceneExtent.width || g.scene->capacity().height != sceneExtent.height)
    {
        g.scene = vk::SceneTarget::create(*g.context, sceneExtent, true);
        g.hasScene=false;
    }
    if (g.tonemap) g.tonemap->resize(*g.scene, *g.swapchain);
    g.requestedExtent = {unsigned(w), unsigned(h)};
    g.rebuild = false;
}

class VulkanMapTile : public MapTileImage {
public:
    VulkanMapTile(const vk::Context& context, std::span<const std::uint8_t> rgba, std::uint32_t size) {
        tile_->image = vk::Texture2D::create(context, {size, size}, VK_FORMAT_R8G8B8A8_UNORM);
        tile_->staging = vk::UploadBuffer::create(context, rgba.size_bytes(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        tile_->staging->write(std::as_bytes(rgba));
        tile_->descriptor = ImGui_ImplVulkan_AddTexture(tile_->image->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        queue();
    }
    ImTextureID id() const override {
        queue();
        return static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(tile_->descriptor));
    }
private:
    void queue() const {
        if (tile_->queued) return;
        graphics->tiles.push_back(tile_);
        tile_->queued = true;
    }
    std::shared_ptr<MapTexture> tile_ = std::make_shared<MapTexture>();
};

}

ShaderLoader appShaderLoader(const std::string& directory) {
    return [directory,base=graphics->base](const std::string& name) -> std::optional<std::string> {
        std::ifstream file;
        auto packaged=[&] {
            if (!base) return;
            const auto root=utf8Path(base);
            file.open(root / "shaders" / name);
#if defined(__APPLE__)
            if (!file) file.open(root / "../Resources/shaders" / name);
#endif
        };
#if defined(__APPLE__) && defined(NDEBUG)
        // Each Release app carries the shaders matching its vertex formats.
        // Another checkout or a later edit must not change a saved build.
        packaged();
        if (!file.is_open()) file.open(utf8Path(directory) / name);
#else
        file.open(utf8Path(directory) / name);
        if (!file) packaged();
#endif
        if (!file) return std::nullopt;
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
}

bool tonemapReady() { return bool(graphics->tonemap); }

// Leave the worker's scene targets and tone mapping alone. A resize is
// handled by the next ordinary frame once the worker has finished.
bool presentStartupUi(SDL_Window* window) {
    auto& g=*graphics;
    if (g.rebuild || (SDL_GetWindowFlags(window)&(SDL_WINDOW_HIDDEN|SDL_WINDOW_MINIMIZED))) return false;
    const std::unique_lock lock(g.context->startupQueue,std::try_to_lock);
    if (!lock) return false;
    g.rebuild=!g.swapchain->present({{0.05f,0.06f,0.08f,1.f}},[&](VkCommandBuffer cmd) { g.ui->draw(cmd); });
    return !g.rebuild;
}

void prepareTonemap() {
    auto& g=*graphics;
    if (!g.tonemap) g.tonemap=vk::TonemapPass::create(*g.context,*g.scene,*g.swapchain,appShaderLoader(TOWN_SHADER_DIR));
}

void reloadTonemap(const ShaderLoader& load) {
    graphics->tonemap->reload(*graphics->swapchain, load);
}

Teardown::~Teardown() {
    if (graphics) vkDeviceWaitIdle(graphics->context->device());
    graphics.reset();
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
}

SDL_Window* openWindow(const Options& opt, Teardown& teardown) {
#if defined(__APPLE__)
    findBundledDriver();
#endif
    // The dummy driver supplies SDL's input and sizing API to scripted captures.
    // Fail closed on platforms without it. Never fall back to a visible window.
    if (opt.headless && !SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE))
        throw std::runtime_error("Unable to select the SDL dummy video driver");
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
    if (opt.headless && std::string_view(SDL_GetCurrentVideoDriver()) != "dummy")
        throw std::runtime_error("A headless capture requires the SDL dummy video driver");
#if defined(_WIN32)
    const char* base = SDL_GetBasePath();
    if (!base) throw std::runtime_error(SDL_GetError());
    const auto loader = (utf8Path(base) / TOWN_VULKAN_LOADER).u8string();
    const auto* loaderPath = reinterpret_cast<const char*>(loader.c_str());
#else
    const auto* loaderPath = TOWN_VULKAN_LOADER;
#endif
    if (!opt.headless && !SDL_Vulkan_LoadLibrary(loaderPath)) throw std::runtime_error(SDL_GetError());
    SDL_Rect usable{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) usable = {};
    const auto size = opt.headless ? kShotSize : !opt.hillStage.empty() ? glm::ivec2(1280, 720)
                    : !opt.treeStage.empty() ? glm::ivec2(640)
                    : windowSize({usable.w, usable.h}, !opt.shot.empty() && !opt.flyover && !opt.streetBenchmark);
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;
    if (opt.shot.empty() && opt.treeStage.empty() && opt.hillStage.empty()) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (opt.headless) flags = SDL_WINDOW_HIDDEN;
    teardown.window = SDL_CreateWindow("town", size.x, size.y, flags);
    if (!teardown.window) throw std::runtime_error(SDL_GetError());
#if defined(__APPLE__)
    if (!opt.headless) townDisableCloseShortcuts();
#endif
    auto context = vk::Context::create(opt.headless ? nullptr : teardown.window);
    graphics = std::make_unique<Graphics>();
    graphics->context = std::move(context);
    graphics->renderScale = opt.renderScale;
    graphics->uncapped = opt.profileView || !opt.hillStage.empty() || !opt.treeStage.empty() || opt.flyover || opt.streetBenchmark || (opt.play && opt.frames > 0);
    SDL_PumpEvents();
    resize(teardown.window);
    if (opt.streetBenchmark || opt.frames > 0) {
        int logicalWidth = 0, logicalHeight = 0;
        SDL_GetWindowSize(teardown.window, &logicalWidth, &logicalHeight);
        const auto drawable = graphics->swapchain->extent(), scene = graphics->scene->extent();
        std::printf("window %dx%d logical, Vulkan drawable %ux%u, scene %ux%u, SDL pixel density %.2f\n",
                    logicalWidth, logicalHeight, drawable.width, drawable.height, scene.width, scene.height,
                    SDL_GetWindowPixelDensity(teardown.window));
    }
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(graphics->context->physicalDevice(), &properties);
    // With the Apple integrated GPU, waiting before simulation reduced
    // both CPU and GPU time on the same downtown route.
    graphics->allowOverlap=!std::string_view(properties.deviceName).starts_with("Apple M");
    std::printf("Vulkan %u.%u  %s  seed %u\n", VK_API_VERSION_MAJOR(properties.apiVersion),
                VK_API_VERSION_MINOR(properties.apiVersion), properties.deviceName, unsigned(opt.seed));
    return teardown.window;
}

void startUi(SDL_Window* window) {
    graphics->ui = vk::Ui::create(window, *graphics->context, *graphics->swapchain);
}

void beginUiFrame() { graphics->ui->newFrame(); }

void finishWindowFrame() {
    auto& g = *graphics;
    g.swapchain->finishFrame();
    for (auto& tile : g.submittedTiles) tile->staging.reset();
    g.submittedTiles.clear();
}

struct Presentation { bool pending, recorded; };
static Presentation present(SDL_Window* window,bool deferCompletion,bool holdScene) {
    bool pending=false, recorded=false;
    auto& g = *graphics;
    g.capture.clear();
    g.presentationMs = {};
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w > 0 && h > 0 && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
        using Clock = std::chrono::steady_clock;
        const auto started = Clock::now();
        const auto elapsed = [](auto start) {
            return std::chrono::duration<float, std::milli>(Clock::now() - start).count();
        };
        resize(window);
        const auto capacity = g.scene->capacity();
        const bool reuse=holdScene && g.hasScene;
        if (!reuse) g.scene->setExtent({g.resolution.dimension(capacity.width), g.resolution.dimension(capacity.height)});
        const auto offscreen = [&](VkCommandBuffer commands) {
            for (auto& tile : g.tiles)
                if (tile->staging) tile->image->recordUpload(commands, *tile->staging);
            recorded = true;
            if (reuse) return;
            g.hasScene=bool(g.drawScene);
            const auto recording = Clock::now();
            if (g.prepareScene) g.prepareScene(commands);
            g.scene->record(commands, {{0.22f, 0.42f, 0.68f, 1.0f}}, [&](VkCommandBuffer cmd) {
                if (g.drawScene) g.drawScene(cmd);
            });
            if (g.drawGroundBackup) g.scene->recordOverlay(commands, g.drawGroundBackup, {});
            if (g.drawOverlay) g.scene->recordOverlay(commands, g.drawOverlay, g.prepareOverlay);
            g.presentationMs[0] += elapsed(recording);
        };
        const auto onscreen = [&](VkCommandBuffer commands) {
            const auto recording = Clock::now();
            if (g.timeOutput) g.timeOutput(commands, false);
            if (reuse || g.drawScene) g.tonemap->record(commands, g.swapchain->extent(), g.scene->extent(), g.health, g.fade);
            g.ui->draw(commands);
            if (g.timeOutput) g.timeOutput(commands, true);
            g.presentationMs[0] += elapsed(recording);
        };
        g.rebuild = !g.swapchain->present({{0.05f, 0.06f, 0.08f, 1.0f}}, onscreen, offscreen,
                                         g.captureRequested ? &g.capture : nullptr);
        pending=deferCompletion && g.allowOverlap && !g.captureRequested && !g.rebuild;
        if (recorded) {
            for (auto& tile : g.tiles) tile->queued = false;
            g.submittedTiles.swap(g.tiles);
        }
        if (!pending) finishWindowFrame();
        g.presentationMs[1] = elapsed(started) - g.presentationMs[0];
    }
    // A minimized or out-of-date surface skipped recording. Retry uploads
    // when the tile is drawn again, retaining its staging data until then.
    for (auto& tile : g.tiles) tile->queued = false;
    g.tiles.clear();
    g.captureRequested = false;
    g.drawScene = {};
    g.prepareScene = {};
    g.drawGroundBackup = {};
    g.drawOverlay = {};
    g.prepareOverlay = {};
    g.timeOutput = {};
    return {pending,recorded};
}

bool presentWindow(SDL_Window* window,bool deferCompletion) {
    return present(window,deferCompletion,false).pending;
}

bool presentStudyFrame(SDL_Window* window) {
    return present(window,false,false).recorded;
}

void presentHeldScene(SDL_Window* window) { present(window,false,true); }

std::array<float, 2> presentationTiming() { return graphics->presentationMs; }

void tuneSceneResolution(float seconds, float workMs) {
    auto& g = *graphics;
    if (!g.renderScale) g.resolution.sample(seconds, g.uncapped ? 0.f : workMs);
}

void requestFrameCapture() { graphics->captureRequested = true; }

std::vector<unsigned char> readFramePixels(int width, int height) {
    if (width <= 0 || height <= 0 || graphics->capture.size() != std::size_t(width) * height * 3)
        return {};
    return graphics->capture;
}

const vk::Context& appGraphicsContext() { return *graphics->context; }
const vk::SceneTarget& appSceneTarget() { return *graphics->scene; }

void queueScene(std::function<void(VkCommandBuffer)> draw, float health, float fade,
                std::function<void(VkCommandBuffer)> prepare,
                std::function<void(VkCommandBuffer)> drawGroundBackup,
                std::function<void(VkCommandBuffer)> overlay,
                std::function<void(VkCommandBuffer)> prepareOverlay,
                std::function<void(VkCommandBuffer, bool)> timeOutput) {
    graphics->timeOutput = std::move(timeOutput);
    graphics->prepareOverlay = std::move(prepareOverlay);
    graphics->drawGroundBackup = std::move(drawGroundBackup);
    graphics->drawOverlay = std::move(overlay);
    graphics->prepareScene = std::move(prepare);
    graphics->drawScene = std::move(draw);
    graphics->health = health;
    graphics->fade = fade;
}

std::unique_ptr<MapTileImage> uploadMapTile(std::span<const std::uint8_t> rgba, int size) {
    return std::make_unique<VulkanMapTile>(*graphics->context, rgba, static_cast<std::uint32_t>(size));
}
