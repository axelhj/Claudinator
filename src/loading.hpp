#pragma once

#include "app_window.hpp"
#include "save_game.hpp"
#include "startup_task.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <filesystem>
#include <functional>

inline void loadingEvents(bool& quit) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
    }
}

inline void loadingFrame(SDL_Window* window, bool& quit, bool streaming = false,
                         const std::function<void()>& overlay = {}) {
    loadingEvents(quit);
    beginUiFrame();
    if (overlay) overlay();
    const bool advancing=WorldSave::advancing();
    if (!overlay || advancing) {
        const char* text=advancing ? "Advancing time..." : streaming ? "Preparing the town .." : "Preparing the town..";
        const ImVec2 size = ImGui::GetIO().DisplaySize, t = ImGui::CalcTextSize(text);
        const float y=overlay ? size.y*.065f : (size.y-t.y)*.5f;
        ImGui::GetForegroundDrawList()->AddText(ImVec2((size.x-t.x)*.5f,y),IM_COL32(220,220,220,255),text);
    }
    ImGui::Render();
    presentWindow(window);
}

inline void graphicsSplash() {
    auto* ink=ImGui::GetBackgroundDrawList();
    const auto size=ImGui::GetIO().DisplaySize;
    const auto mid=ImVec2(size.x*.5f,size.y*.5f);
    ink->AddRectFilled({0,0},size,IM_COL32(13,20,20,255));
    const auto line=[&](const char* text,float offset,ImU32 colour) {
        const auto label=ImGui::CalcTextSize(text);
        ink->AddText({mid.x-.5f*label.x,mid.y+offset*label.y},colour,text);
    };
    line("Preparing graphics",-1.45f,IM_COL32(228,248,237,255));
    line("The first launch may take a little longer.",.25f,IM_COL32(172,190,185,255));
    ink->AddRectFilled({mid.x-17,mid.y-49},{mid.x+17,mid.y-46},IM_COL32(129,221,167,255));
}
