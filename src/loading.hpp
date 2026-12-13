                                                                                                                                   
                                                                                       
                                                                                      
#pragma once

#include "gl.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <filesystem>
#include <functional>

                                                                                            
                                        
inline void loadFont(SDL_Window* window) {
    ImGuiIO& io = ImGui::GetIO();
    const float px = 20.0f * std::max(1.0f, SDL_GetWindowDisplayScale(window));
    const char* path = "C:/Windows/Fonts/segoeui.ttf";
    if (std::filesystem::exists(path) && io.Fonts->AddFontFromFileTTF(path, px)) return;
    ImFontConfig cfg;
    cfg.SizePixels = px;
    io.Fonts->AddFontDefault(&cfg);
}

                                                                        
inline void startUi(SDL_Window* window, SDL_GLContext context) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplSDL3_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 460 core");
    loadFont(window);
}

                                                           
inline void loadingFrame(SDL_Window* window, bool& quit, bool streaming = false,
                         const std::function<void()>& overlay = {}) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
    }
    GLint fb = 0, vp[4] = {};
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (overlay) overlay();
    else {
        const char* text = streaming ? "Preparing the town .." : "Preparing the town..";
        const ImVec2 size = ImGui::GetIO().DisplaySize, t = ImGui::CalcTextSize(text);
        ImGui::GetForegroundDrawList()->AddText(ImVec2((size.x - t.x) * 0.5f, (size.y - t.y) * 0.5f), IM_COL32(220, 220, 220, 255), text);
    }
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window);
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(fb));
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}
