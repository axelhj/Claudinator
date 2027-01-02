#pragma once

#include "app_window.hpp"
#include "save_game.hpp"
#include "startup_task.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <cstdio>
#include <functional>

inline bool loadingEvents(bool& quit) {
    bool changed=false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        changed=true;
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
    }
    return changed;
}

struct StartupShaders : ShaderProgress {
    // Scene, transparency, effects, ocean, clouds and texture baking.
    const unsigned total=8+11+3+1+3+5+(tonemapReady() ? 0u : 1u);
    Step shown{~0u,false};

    void draw(Step step) const {
        char label[64];
        std::snprintf(label,sizeof label,"%s  %u/%u",step.text(),step.done,total);
        const auto size=ImGui::GetIO().DisplaySize, text=ImGui::CalcTextSize(label);
        ImGui::GetForegroundDrawList()->AddText({size.x-text.x-16,size.y-text.y-12},
                                                IM_COL32(220,220,220,255),label);
    }
};

inline void loadingFrame(SDL_Window* window, bool& quit, bool streaming = false,
                         const std::function<void()>& overlay = {}, StartupShaders* shaders = nullptr) {
    const bool changed=loadingEvents(quit);
    const auto step=shaders ? shaders->current() : ShaderProgress::Step{};
    if (shaders && !changed && shaders->shown==step) return;
    beginUiFrame();
    if (overlay) overlay();
    const bool advancing=WorldSave::advancing();
    if (shaders) shaders->draw(step);
    else if (!overlay || advancing) {
        const char* text=advancing ? "Advancing time..." : streaming ? "Preparing the town .." : "Preparing the town..";
        const ImVec2 size = ImGui::GetIO().DisplaySize, t = ImGui::CalcTextSize(text);
        const float y=overlay ? size.y*.065f : (size.y-t.y)*.5f;
        ImGui::GetForegroundDrawList()->AddText(ImVec2((size.x-t.x)*.5f,y),IM_COL32(220,220,220,255),text);
    }
    ImGui::Render();
    if (!shaders) presentWindow(window);
    else if (presentStartupUi(window)) shaders->shown=step;
}
