#include "app_window.hpp"

#include "gl.hpp"
#include "window_size.hpp"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <cstdio>

namespace {

SDL_Window* fail(const char* what) {
    std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
    return nullptr;
}

}  // namespace

Teardown::~Teardown() {
    if (imgui) ImGui_ImplOpenGL3_Shutdown(), ImGui_ImplSDL3_Shutdown(), ImGui::DestroyContext();
    if (context) SDL_GL_DestroyContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
}

SDL_Window* openWindow(const Options& opt, Teardown& teardown) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return fail("SDL_Init");

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifndef NDEBUG
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    SDL_Rect usable{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) usable = {};
    const bool benchmark = opt.flyover || opt.streetBenchmark;
    const glm::ivec2 size = windowSize({usable.w, usable.h}, !opt.shot.empty() && !benchmark);
    SDL_Window* window = teardown.window =
        SDL_CreateWindow("town", size.x, size.y, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window) return fail("SDL_CreateWindow");

    teardown.context = SDL_GL_CreateContext(window);
    if (!teardown.context) return fail("SDL_GL_CreateContext");

    const int version = gladLoadGL(SDL_GL_GetProcAddress);
    if (version == 0) {
        std::fprintf(stderr, "gladLoadGL failed\n");
        return nullptr;
    }
    gl::installDebugCallback();
    std::printf("OpenGL %d.%d  %s  seed %u\n", GLAD_VERSION_MAJOR(version),
                GLAD_VERSION_MINOR(version), gl::rendererName(), unsigned(opt.seed));
    std::fflush(stdout);
    if (!SDL_GL_SetSwapInterval(benchmark ? 0 : 1) && opt.streetBenchmark) return fail("SDL_GL_SetSwapInterval");
    return window;
}
