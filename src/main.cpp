// town: window, GL 4.6 core context, input, ImGui overlay, main loop.
//   --seed N       world seed
//   --view NAME    start at a named camera pose (see kViews)
//   --shot PATH    wait until streaming is idle, save PATH as PNG (no overlay), exit
//   --frames N     quit after N frames (for automated checks)
//   --lod-tint     start with cells tinted by LOD (overlay checkbox toggles it)
// Controls: left-click the scene to capture the mouse for looking (Esc releases;
//           Esc again quits), or hold the right button to look. WASD move, Q/E down/up,
//           Shift fast, wheel = fly speed, Tab fly/walk, F5 reload shaders.
#include "camera.hpp"
#include "gl.hpp"
#include "renderer.hpp"
#include "world.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#ifndef TOWN_SHADER_DIR
#error "TOWN_SHADER_DIR must be defined by the build"
#endif

// Ask Optimus / PowerXpress laptops to run us on the discrete GPU.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

struct View {
    const char* name;
    glm::vec3 pos;
    glm::vec3 target;
};
constexpr View kViews[] = {
    {"default", {-22.0f, 14.0f, 28.0f}, {0.0f, 4.0f, 0.0f}},
    {"closeup", {-8.0f, 3.0f, 16.0f}, {-4.0f, 0.5f, 6.0f}},  // cube base: shadows
    {"materials", {0.0f, 2.5f, 30.0f}, {0.0f, 1.0f, 14.0f}},  // material panel + sphere row
    {"aerial", {-700.0f, 450.0f, 900.0f}, {0.0f, 0.0f, 0.0f}},  // downtown and the LOD rings
    {"top", {0.0f, 2600.0f, 1.0f}, {0.0f, 0.0f, 0.0f}},          // straight down on the town
};

constexpr std::size_t kUploadBudget = 4u << 20;  // vertex bytes uploaded per frame
constexpr long kShotSettleFrames = 3;           // frames after streaming goes idle
constexpr long kShotTimeoutFrames = 3000;

struct Options {
    unsigned long seed = 42;
    std::string view = "default";
    std::string shot;  // empty = interactive
    long frames = -1;  // -1 = run until closed
    bool lodTint = false;
};

Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool hasValue = i + 1 < argc;
        if (!std::strcmp(a, "--lod-tint")) o.lodTint = true;
        else if (!hasValue) break;
        else if (!std::strcmp(a, "--seed")) o.seed = std::strtoul(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--view")) o.view = argv[++i];
        else if (!std::strcmp(a, "--shot")) o.shot = argv[++i];
        else if (!std::strcmp(a, "--frames")) o.frames = std::strtol(argv[++i], nullptr, 10);
    }
    return o;
}

const View* findView(const std::string& name) {
    for (const View& v : kViews)
        if (name == v.name) return &v;
    return nullptr;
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

void drawOverlay(const FrameStats& stats, const Camera& cam, const World::Stats& ws,
                 bool& lodTint) {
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
        ImGui::Text("%s  x%.2f  pos %.1f %.1f %.1f", cam.walk ? "walk" : "fly", cam.speedScale,
                    cam.pos.x, cam.pos.y, cam.pos.z);
        ImGui::Text("cells L0 %d  L1 %d  L2 %d  pending %d  %.0f MB", ws.resident[0],
                    ws.resident[1], ws.resident[2], ws.pending, double(ws.bytes) / (1 << 20));
        ImGui::Checkbox("tint by LOD", &lodTint);
        ImGui::TextDisabled("click: look (Esc frees)  WASD Q/E Shift");
        ImGui::TextDisabled("wheel: speed  Tab: walk  F5: shaders");
    }
    ImGui::End();
}

CameraInput readCameraInput(bool looking, glm::vec2 mouseDelta) {
    CameraInput in;
    if (ImGui::GetIO().WantCaptureKeyboard) return in;
    const bool* k = SDL_GetKeyboardState(nullptr);
    in.move.x = float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]);
    in.move.y = float(k[SDL_SCANCODE_E]) - float(k[SDL_SCANCODE_Q]);
    in.move.z = float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S]);
    in.fast = k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT];
    if (looking) in.look = mouseDelta;
    return in;
}

bool run(const Options& opt) {
    const View* view = findView(opt.view);
    if (!view) {
        std::fprintf(stderr, "unknown --view %s; known:", opt.view.c_str());
        for (const View& v : kViews) std::fprintf(stderr, " %s", v.name);
        std::fprintf(stderr, "\n");
        return false;
    }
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
    std::printf("OpenGL %d.%d  %s  seed %lu\n", GLAD_VERSION_MAJOR(version),
                GLAD_VERSION_MINOR(version), gl::rendererName(), opt.seed);
    std::fflush(stdout);
    SDL_GL_SetSwapInterval(1);

    Renderer renderer;
    if (!renderer.init(TOWN_SHADER_DIR)) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;  // no imgui.ini next to the exe
    ImGui_ImplSDL3_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 460 core");

    Camera camera;
    camera.pos = view->pos;
    camera.lookAt(view->target);

    const int threads = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    World world(opt.seed, threads);

    FrameStats stats;
    bool running = true, shotOk = true;
    bool captured = false;   // mouse captured by a left click; Esc releases
    bool rightHeld = false;  // right button held over the scene
    bool lodTint = opt.lodTint;
    long settled = 0;  // consecutive frames with streaming idle
    for (long frame = 0; running && frame != opt.frames; ++frame) {
        glm::vec2 mouseDelta{0.0f};
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            const bool uiMouse = ImGui::GetIO().WantCaptureMouse;
            switch (event.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN:
                    if (event.key.key == SDLK_ESCAPE) {
                        if (captured) captured = false;
                        else running = false;
                    }
                    if (event.key.key == SDLK_F5) renderer.reloadShaders();
                    if (event.key.key == SDLK_TAB) camera.walk = !camera.walk;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (uiMouse && !captured) break;
                    if (event.button.button == SDL_BUTTON_LEFT) captured = true;
                    if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = true;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = false;
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if (!uiMouse || captured) camera.scaleSpeed(event.wheel.y);
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: captured = rightHeld = false; break;
                case SDL_EVENT_MOUSE_MOTION:
                    mouseDelta += glm::vec2(event.motion.xrel, event.motion.yrel);
                    break;
                default: break;
            }
        }
        const bool looking = captured || rightHeld;
        if (looking != SDL_GetWindowRelativeMouseMode(window))
            SDL_SetWindowRelativeMouseMode(window, looking);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        const float dt = ImGui::GetIO().DeltaTime;
        stats.add(dt * 1000.0f);
        camera.update(readCameraInput(looking, mouseDelta), dt);

        World::Changes changes = world.update({camera.pos.x, camera.pos.z}, kUploadBudget);
        for (const grid::CellCoord c : changes.evictions) renderer.evictCell(c);
        for (const CellMesh& m : changes.uploads) renderer.uploadCell(m.cell, m.lod, m.vertices);
        settled = world.idle() ? settled + 1 : 0;

        if (opt.shot.empty()) drawOverlay(stats, camera, world.stats(), lodTint);
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        renderer.draw(camera, w, h, lodTint);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (!opt.shot.empty() && (settled == kShotSettleFrames || frame == kShotTimeoutFrames)) {
            if (settled < kShotSettleFrames) std::printf("streaming not idle, shooting anyway\n");
            shotOk = gl::saveScreenshot(opt.shot, w, h);
            std::printf(shotOk ? "saved %s (%dx%d, frame %ld)\n"
                               : "FAILED to save %s (%dx%d, frame %ld)\n",
                        opt.shot.c_str(), w, h, frame);
            running = false;
        }
        SDL_GL_SwapWindow(window);
    }

    renderer = Renderer();  // free GL objects while the context still exists
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return shotOk;
}

}  // namespace

int main(int argc, char** argv) { return run(parseArgs(argc, argv)) ? 0 : 1; }
