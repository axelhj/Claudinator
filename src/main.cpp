// town: window, GL 4.6 core context, input, ImGui overlay, main loop.
//   --seed N       world seed
//   --view NAME    start at a named camera pose (see kViews)
//   --shot PATH    wait until streaming is idle, save PATH as PNG (no overlay), exit
//   --frames N     quit after N frames (for automated checks)
//   --map PATH     write the seed's island map (terrain::debugMap, 1024 px) as PNG and exit
//   --lod-tint     start with cells tinted by LOD (overlay checkbox toggles it)
//   --building T   put a building of type T (office, highrise, ...) on the showcase lot
//   --bseed N      its seed (default 1); --blod L its LOD (default 0). The showcase panel
//                  changes type, seed (reroll), LOD and the main params live
//   --flyover      scripted pass over the town, vsync off, prints frame times; --shot then
//                  shoots its last pose
// Controls: left-click the scene to capture the mouse for looking (Esc releases;
//           Esc again quits), or hold the right button to look. WASD move, Q/E down/up,
//           Shift fast, wheel = fly speed, Tab fly/walk, F5 reload shaders.
#include "camera.hpp"
#include "gen/building.hpp"
#include "gl.hpp"
#include "renderer.hpp"
#include "showcase.hpp"
#include "terrain.hpp"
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
#include <vector>

#ifndef TOWN_SHADER_DIR
#error "TOWN_SHADER_DIR must be defined by the build"
#endif

// Ask Optimus / PowerXpress laptops to run us on the discrete GPU.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

struct View { const char* name; glm::vec3 pos, target; };
constexpr View kViews[] = {
    {"default", {-22.0f, 14.0f, 28.0f}, {0.0f, 4.0f, 0.0f}},
    {"closeup", {-8.0f, 3.0f, 16.0f}, {-4.0f, 0.5f, 6.0f}},  // cube base: shadows
    {"materials", {0.0f, 2.5f, 30.0f}, {0.0f, 1.0f, 14.0f}},  // material panel + sphere row
    {"windows", {0.0f, 4.0f, -5.5f}, {0.0f, 3.8f, -34.0f}},     // window showcase wall
    {"windows-close", {-17.0f, 2.5f, -27.0f}, {-17.0f, 3.0f, -34.0f}},  // its left third
    {"windows-right", {17.0f, 3.5f, -24.0f}, {17.0f, 3.5f, -34.0f}},    // its right third
    {"building", {-24.0f, 10.0f, 30.0f}, {-48.0f, 7.0f, 0.0f}},     // the showcase lot
    {"building-far", {25.0f, 200.0f, 45.0f}, {-48.0f, 85.0f, 0.0f}},  // ... tall ones (over the plaza)
    {"interior", {-28.0f, 7.0f, 9.0f}, {-37.0f, 7.5f, -1.0f}},  // its east face up close: rooms
    {"facade", {14.0f, 7.0f, -1.0f}, {40.0f, 6.5f, -1.0f}},  // one facade at LOD 0, 1, 2
    // Zones. Streets run in the lot gaps: z in [64j, 64j + 8) between groups of 2×2 lots,
    // and z = 64j + 36 between rows of single lots facing each other.
    {"downtown", {-260.0f, 3.0f, -124.0f}, {60.0f, 50.0f, -124.0f}},
    {"suburb", {1200.0f, 2.5f, 1060.0f}, {1300.0f, 3.5f, 1060.0f}},
    {"industry", {2000.0f, 60.0f, 1700.0f}, {2150.0f, 0.0f, 1850.0f}},
    {"farms", {2700.0f, 50.0f, 2300.0f}, {2900.0f, 0.0f, 2500.0f}},
    {"aerial", {-700.0f, 450.0f, 900.0f}, {0.0f, 0.0f, 0.0f}},  // downtown and the LOD rings
    {"top", {0.0f, 2600.0f, 1.0f}, {0.0f, 0.0f, 0.0f}},          // straight down on the town
};

constexpr std::size_t kUploadBudget = 4u << 20;  // vertex bytes uploaded per frame
constexpr long kShotSettleFrames = 3;           // frames after streaming goes idle
constexpr long kShotTimeoutFrames = 3000;

struct Options {
    unsigned long seed = 42;
    std::string view = "default";
    std::string shot, map;  // empty = interactive / no island map
    long frames = -1;  // -1 = run until closed
    bool lodTint = false, flyover = false;
    std::string building;  // showcase type, empty = none
    unsigned long bseed = 1;
    int blod = 0;
};

Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool hasValue = i + 1 < argc;
        if (!std::strcmp(a, "--lod-tint")) o.lodTint = true;
        else if (!std::strcmp(a, "--flyover")) o.flyover = true;
        else if (!hasValue) break;
        else if (!std::strcmp(a, "--seed")) o.seed = std::strtoul(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--view")) o.view = argv[++i];
        else if (!std::strcmp(a, "--shot")) o.shot = argv[++i];
        else if (!std::strcmp(a, "--map")) o.map = argv[++i];
        else if (!std::strcmp(a, "--frames")) o.frames = std::strtol(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--building")) o.building = argv[++i];
        else if (!std::strcmp(a, "--bseed")) o.bseed = std::strtoul(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--blod")) o.blod = int(std::strtol(argv[++i], nullptr, 10));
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

// --flyover: waits at the start until streaming is idle, then flies a straight pass over
// downtown at kFlySpeed of real time with vsync off (a benchmark: streaming has to keep up)
// and prints frame-time stats. The path, and so the last pose, is the same every run.
constexpr glm::vec3 kFlyFrom{-2400.0f, 160.0f, 1800.0f}, kFlyTo{480.0f, 160.0f, -360.0f};
constexpr float kFlySpeed = 180.0f;      // m/s; 3.6 km takes 20 s
constexpr float kFlyLookAhead = 500.0f;  // looks at the ground this far ahead
enum class Fly { Off, Warmup, Flying, Done };

// Returns true once `metres` reaches the end of the path.
bool flyoverPose(Camera& cam, float metres) {
    const float t = std::min(metres / glm::length(kFlyTo - kFlyFrom), 1.0f);
    cam.pos = glm::mix(kFlyFrom, kFlyTo, t);
    const glm::vec3 dir = glm::normalize(kFlyTo - kFlyFrom);
    cam.lookAt(glm::vec3(cam.pos.x, 0.0f, cam.pos.z) + dir * kFlyLookAhead);
    return t >= 1.0f;
}

struct FlyoverReport {
    std::vector<float> ms;
    long long cells = 0, shadowCells = 0, triangles = 0;
    int maxPending = 0;
    void add(float frameMs, const Renderer::Stats& rs, const World::Stats& ws) {
        ms.push_back(frameMs);
        cells += rs.meshes[0];
        for (int p = 1; p < Renderer::kPasses; ++p) shadowCells += rs.meshes[p];
        triangles += rs.triangles[0];
        maxPending = std::max(maxPending, ws.pending);
    }
    void print() {
        if (ms.empty()) return;
        const double n = double(ms.size());
        double sum = 0.0;
        for (float v : ms) sum += v;
        std::sort(ms.begin(), ms.end());
        std::printf("flyover: %zu frames  avg %.2f ms (%.0f fps)  p99 %.2f ms  max %.2f ms\n"
                    "         avg drawn %.0f cells, %.2f Mtri, shadow casters %.0f; max pending %d\n",
                    ms.size(), sum / n, 1000.0 * n / sum, ms[std::size_t(n * 0.99)], ms.back(),
                    double(cells) / n, double(triangles) / n * 1e-6, double(shadowCells) / n,
                    maxPending);
        std::fflush(stdout);
    }
};

void drawOverlay(const FrameStats& stats, const Camera& cam, const World::Stats& ws,
                 const Renderer::Stats& rs, bool& lodTint) {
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
        ImGui::Text("drawn %d / %d meshes  %.2f Mtri", rs.meshes[0], rs.total,
                    double(rs.triangles[0]) * 1e-6);
        ImGui::Text("shadow casters %d + %d  %.2f Mtri", rs.meshes[1], rs.meshes[2],
                    double(rs.triangles[1] + rs.triangles[2]) * 1e-6);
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
    if (!opt.map.empty()) {
        const std::vector<std::uint8_t> rgb = terrain::debugMap(terrain::Island(opt.seed), 1024);
        return gl::writePng(opt.map, 1024, 1024, rgb.data());
    }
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
    SDL_GL_SetSwapInterval(opt.flyover ? 0 : 1);

    Renderer renderer;
    if (!renderer.init(TOWN_SHADER_DIR)) return false;
    const auto type = gen::parseBuildingType(opt.building);
    if (!opt.building.empty() && !type) {
        std::fprintf(stderr, "unknown --building %s\n", opt.building.c_str());
        return false;
    }
    Showcase showcase(type ? &*type : nullptr, opt.bseed, std::clamp(opt.blod, 0, 2));
    if (type) {
        const std::vector<Vertex> v = showcase.mesh();
        std::printf("building %s seed %lu lod %d: %zu vertices\n", opt.building.c_str(),
                    opt.bseed, opt.blod, v.size());
        renderer.setShowcase(v);
    }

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
    long settled = 0;  // consecutive frames with streaming idle (after the flyover)
    long shotFrom = 0;  // first frame the shot may be taken in
    Fly fly = opt.flyover ? Fly::Warmup : Fly::Off;
    float flown = 0.0f;  // metres
    FlyoverReport report;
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
        if (fly == Fly::Warmup) {
            flyoverPose(camera, 0.0f);
            if (world.idle()) fly = Fly::Flying;  // idle as of the previous frame's update
        } else if (fly == Fly::Flying) {
            flown += kFlySpeed * dt;
            report.add(dt * 1000.0f, renderer.stats(), world.stats());
            if (flyoverPose(camera, flown)) {
                report.print();
                fly = Fly::Done;
                shotFrom = frame + 1;
            }
        } else {
            camera.update(readCameraInput(looking, mouseDelta), dt);
        }

        World::Changes changes = world.update({camera.pos.x, camera.pos.z}, kUploadBudget);
        for (const grid::CellCoord c : changes.evictions) renderer.evictCell(c);
        for (const CellMesh& m : changes.uploads) renderer.uploadCell(m.cell, m.lod, m.vertices);
        const bool shotPhase = fly == Fly::Off || (fly == Fly::Done && frame >= shotFrom);
        settled = shotPhase && world.idle() ? settled + 1 : 0;

        if (opt.shot.empty()) {
            drawOverlay(stats, camera, world.stats(), renderer.stats(), lodTint);
            if (showcase.drawPanel()) renderer.setShowcase(showcase.mesh());
        }
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        renderer.draw(camera, w, h, lodTint);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        const bool shotTimeout = shotPhase && frame == shotFrom + kShotTimeoutFrames;
        if (!opt.shot.empty() && (settled == kShotSettleFrames || shotTimeout)) {
            if (settled < kShotSettleFrames) std::printf("streaming not idle, shooting anyway\n");
            shotOk = gl::saveScreenshot(opt.shot, w, h);
            std::printf(shotOk ? "saved %s (%dx%d, frame %ld)\n"
                               : "FAILED to save %s (%dx%d, frame %ld)\n",
                        opt.shot.c_str(), w, h, frame);
            const World::Stats& ws = world.stats();
            const Renderer::Stats& rs = renderer.stats();
            std::printf("cells L0 %d  L1 %d  L2 %d  %.0f MB; drawn %d meshes %.2f Mtri, "
                        "shadow %.2f Mtri\n",
                        ws.resident[0], ws.resident[1], ws.resident[2],
                        double(ws.bytes) / (1 << 20), rs.meshes[0], double(rs.triangles[0]) * 1e-6,
                        double(rs.triangles[1] + rs.triangles[2]) * 1e-6);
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
