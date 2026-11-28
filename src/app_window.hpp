// The app's window and GL 4.6 core context (SDL3, glad): opened by openWindow, torn down with
// ImGui in reverse order by a Teardown on every return from main's run().
#pragma once

#include "options.hpp"

#include <SDL3/SDL.h>

// Declared before the Renderer, so GL objects are freed while the context still exists.
struct Teardown {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    bool imgui = false;
    ~Teardown();
};

// SDL, a window sized for the screen (or a shot), a current context with GL loaded and the
// debug callback installed. Null on failure (the error printed).
SDL_Window* openWindow(const Options& opt, Teardown& teardown);
