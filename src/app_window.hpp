#pragma once

#include "shader_src.hpp"

#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
#include <array>
#include <vector>

struct Options;

struct Teardown {
    SDL_Window* window = nullptr;
    ~Teardown();
};

SDL_Window* openWindow(const Options& opt, Teardown& teardown);
void startUi(SDL_Window* window);
void beginUiFrame();
void requestFrameCapture();
bool presentWindow(SDL_Window* window,bool deferCompletion=false);
bool presentStudyFrame(SDL_Window* window);
void presentHeldScene(SDL_Window* window);
void finishWindowFrame();
void tuneSceneResolution(float seconds, float workMs);
std::array<float, 2> presentationTiming();
std::vector<unsigned char> readFramePixels(int width, int height);

namespace vk { class Context; class SceneTarget; }
ShaderLoader appShaderLoader(const std::string& directory);
bool tonemapReady();
bool presentStartupUi(SDL_Window* window);
void prepareTonemap();
void reloadTonemap(const ShaderLoader& load);
const vk::Context& appGraphicsContext();
const vk::SceneTarget& appSceneTarget();
void queueScene(std::function<void(VkCommandBuffer)> draw, float health, float fade,
                std::function<void(VkCommandBuffer)> prepare,
                std::function<void(VkCommandBuffer)> drawGroundBackup,
                std::function<void(VkCommandBuffer)> overlay,
                std::function<void(VkCommandBuffer)> prepareOverlay,
                std::function<void(VkCommandBuffer, bool)> timeOutput);
