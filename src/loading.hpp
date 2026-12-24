                                                                                                                                   
                                                                                       
                                                                                      
#pragma once

#include "app_window.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <filesystem>
#include <functional>

                                                                                            
                                        
inline void loadingFrame(SDL_Window* window, bool& quit, bool streaming = false,
                         const std::function<void()>& overlay = {}) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
    }
    beginUiFrame();
    if (overlay) overlay();
    else {
        const char* text = streaming ? "Preparing the town .." : "Preparing the town..";
        const ImVec2 size = ImGui::GetIO().DisplaySize, t = ImGui::CalcTextSize(text);
        ImGui::GetForegroundDrawList()->AddText(ImVec2((size.x - t.x) * 0.5f, (size.y - t.y) * 0.5f), IM_COL32(220, 220, 220, 255), text);
    }
    ImGui::Render();
    presentWindow(window);
}
