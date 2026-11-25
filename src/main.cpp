// town: window, GL 4.6 core context, ImGui overlay, main loop.
//   --frames N   quit after N frames (for automated checks)
#include "gl.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <glad/gl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Ask Optimus / PowerXpress laptops to run us on the discrete GPU.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

struct Options {
    long frames = -1;  // -1 = run until closed
};

Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
            o.frames = std::strtol(argv[++i], nullptr, 10);
    }
    return o;
}

bool fail(const char* what) {
    std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
    return false;
}

// Frame-time history for the overlay graph.
struct FrameStats {
    static constexpr int kCount = 240;
    float ms[kCount] = {};
    int next = 0;
    void add(float v) {
        ms[next] = v;
        next = (next + 1) % kCount;
    }
};

void drawOverlay(const FrameStats& stats) {
    ImGui::SetNextWindowPos({10, 10});
    ImGui::SetNextWindowBgAlpha(0.4f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("overlay", nullptr, flags)) {
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::TextUnformatted(gl::rendererName());
        ImGui::Text("%.2f ms  (%.0f fps)", 1000.0f / io.Framerate, io.Framerate);
        ImGui::PlotLines("##ms", stats.ms, FrameStats::kCount, stats.next, "frame ms", 0.0f,
                         33.3f, {240, 50});
    }
    ImGui::End();
}

bool run(const Options& opt) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return fail("SDL_Init");

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifndef NDEBUG
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    SDL_Window* window = SDL_CreateWindow("town", 1280, 720,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window) return fail("SDL_CreateWindow");

    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) return fail("SDL_GL_CreateContext");

    const int version = gladLoadGL(SDL_GL_GetProcAddress);
    if (version == 0) {
        std::fprintf(stderr, "gladLoadGL failed\n");
        return false;
    }
    gl::installDebugCallback();
    std::printf("OpenGL %d.%d  %s\n", GLAD_VERSION_MAJOR(version),
                GLAD_VERSION_MINOR(version), gl::rendererName());
    std::fflush(stdout);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;  // no imgui.ini next to the exe
    ImGui_ImplSDL3_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 460 core");

    FrameStats stats;
    bool running = true;
    for (long frame = 0; running && frame != opt.frames; ++frame) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)
                running = false;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        stats.add(ImGui::GetIO().DeltaTime * 1000.0f);
        drawOverlay(stats);
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.53f, 0.74f, 0.92f, 1.0f);  // sunny sky blue
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return true;
}

}  // namespace

int main(int argc, char** argv) { return run(parseArgs(argc, argv)) ? 0 : 1; }
