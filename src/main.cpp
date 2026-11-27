// town: window, GL 4.6 core context, input, ImGui overlay, main loop.
//   --seed N       world seed
//   --view NAME    start at a named camera pose (see views.hpp)
//   --shot PATH    wait until streaming is idle, save PATH as PNG (no overlay), exit
//   --frames N     quit after N frames (for automated checks)
//   --map PATH     write the seed's island + town plan map (town::debugMap, 1024 px) as PNG and exit
//   --lod-tint     start with cells tinted by LOD (overlay checkbox toggles it)
//   --off LIST     debug: turn off shadows, mullions, interior, painted (comma separated;
//                  overlay checkboxes toggle them)
//   --building T   put a building of type T (office, highrise, ...) on the showcase lot
//   --bseed N      its seed (default 1); --blod L its LOD (default 0). The showcase panel
//                  changes type, seed (reroll), LOD and the main params live
//   --flyover      scripted pass over the town, vsync off, prints frame times; --shot then
//                  shoots its last pose
//   --lineup       every person variant in rows from the view's target on (people.hpp)
//   --play         start in third person at the view's position (--shot waits for the
//                  player to stand); --act run / aim / drive keeps the player doing that,
//                  --act shoot fires at the nearest pedestrian, --act knock throws the
//                  player as if hit by a car, --act watch stands 25 s (traffic comes by),
//                  the camera kept at the view
//   --no-menu      no start menu (shots, --flyover and --frames never show it)
// Controls: left-click the scene to capture the mouse for looking (Esc releases it and opens
//           the menu: menu.hpp), or hold the right button to look. Fly: WASD move, Q/E down/up,
//           Shift fast, wheel = fly speed. Tab switches to third person (play.hpp) and back:
//           WASD run, Space jump, Shift sprint, Ctrl walk, F draw / holster, right click
//           (mouse captured) aim on / off, left click fire, E get in / out of a car (WASD drive,
//           Space handbrake).
//           F5 reload shaders.
#include "camera.hpp"
#include "flyover.hpp"
#include "gen/building.hpp"
#include "gl.hpp"
#include "input.hpp"
#include "menu.hpp"
#include "options.hpp"
#include "overlay.hpp"
#include "people.hpp"
#include "plan.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "showcase.hpp"
#include "terrain.hpp"
#include "views.hpp"
#include "world.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <memory>
#include <numeric>
#include <string>
#include <thread>
#include <utility>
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

using views::kViews;
using views::placeView;
using views::View;

constexpr std::size_t kUploadBudget = 4u << 20;  // mesh bytes handed over / uploaded per frame
constexpr long kShotSettleFrames = 3;           // frames after streaming goes idle
constexpr long kShotTimeoutFrames = 3000;

// What one seed makes: the world streamed round the camera, its people, the game (play.hpp).
struct Game {
    unsigned long seed;
    World world;
    People people;
    Play play;
    Game(unsigned long s, int threads) : seed(s), world(s, threads), people(s), play(world.plan(), &people) {}
};

bool fail(const char* what) {
    std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
    return false;
}

bool run(const Options& opt) {
    if (!opt.map.empty()) {
        const std::vector<std::uint8_t> rgb = town::debugMap(town::Plan(opt.seed), 1024);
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

    const int threads = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    auto game = std::make_unique<Game>(opt.seed, threads);
    Camera camera;
    const auto setUp = [&] {  // the renderer and camera for the game's seed
        const terrain::Island& island = game->world.island();
        renderer.setPlazaHeight(island.plazaHeight());
        // The player (variant 0) and the pedestrians: procedural people (people.hpp).
        const People& people = game->people;
        renderer.initCharacters(people.rigs(), anim::Animator::itemMesh(people.joints() - 1), people.joints());
        camera = Camera{};
        camera.ground = &island;
        placeView(camera, *view, island);
    };
    setUp();
    const Camera viewCamera = camera;  // --act watch keeps looking from here
    Menu menu;
    menu.open = opt.menu();
    menu.setSeed(opt.seed);
    bool playing = opt.play;
    if (playing && opt.act == "watch") {  // out of the picture, 50 m behind the camera
        const glm::vec2 t(view->target.x, view->target.z), back = glm::vec2(view->pos.x, view->pos.z) - t;
        const glm::vec2 at = glm::vec2(view->pos.x, view->pos.z) +
                             (glm::length(back) > 1.0f ? glm::normalize(back) : glm::vec2(0.0f, 1.0f)) * 50.0f;
        game->play.spawn({at.x, at.y}, camera.yaw);
    } else if (playing) {
        game->play.spawn({camera.pos.x, camera.pos.z}, camera.yaw);
    }

    FrameStats stats;
    bool running = true, shotOk = true;
    bool captured = false;   // mouse captured by a left click; Esc releases
    bool rightHeld = false;  // right button held over the scene
    bool aimOn = false;      // aiming (right click toggles it while playing)
    bool lodTint = opt.lodTint;
    unsigned debugOff = opt.debugOff;
    long settled = 0;  // consecutive frames with streaming idle (after the flyover)
    float acted = 0.0f;  // s the --act has run since the player settled
    long shotFrom = 0;  // first frame the shot may be taken in
    Fly fly = opt.flyover ? Fly::Warmup : Fly::Off;
    float flown = 0.0f;  // metres
    FlyoverReport report;
    for (long frame = 0; running && frame != opt.frames; ++frame) {
        World& world = game->world;
        Play& play = game->play;
        const float plaza = float(world.island().plazaHeight());
        glm::vec2 mouseDelta{0.0f};
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            const bool uiMouse = ImGui::GetIO().WantCaptureMouse;
            switch (event.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN:
                    if (event.key.key == SDLK_ESCAPE) {
                        if (opt.menu()) menu.open = !(menu.open && menu.inGame), captured = false;
                        else if (captured) captured = false;
                        else running = false;
                    }
                    if (event.key.key == SDLK_F5) renderer.reloadShaders();
                    if (menu.open) break;
                    if (event.key.key == SDLK_F && playing) play.toggleHolster();
                    if (event.key.key == SDLK_E && playing) play.toggleCar();
                    if (event.key.key == SDLK_TAB && fly == Fly::Off) {
                        playing = !playing;
                        if (playing) play.spawn({camera.pos.x, camera.pos.z}, camera.yaw);
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if ((uiMouse && !captured) || menu.open) break;
                    if (event.button.button == SDL_BUTTON_LEFT && captured && playing) play.shoot(camera);
                    if (event.button.button == SDL_BUTTON_LEFT) captured = true;
                    // Right button: aim on / off in play (one button at a time on a touchpad),
                    // else held to look.
                    if (event.button.button == SDL_BUTTON_RIGHT && captured && playing) aimOn = !aimOn;
                    else if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = true;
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
            flyoverPose(camera, 0.0f, plaza);
            if (world.idle() && !renderer.busy()) fly = Fly::Flying;  // as of the last frame
        } else if (fly == Fly::Flying) {
            flown += kFlySpeed * dt;
            report.add(dt * 1000.0f, renderer.stats(), world.stats());
            if (flyoverPose(camera, flown, plaza)) {
                report.print();
                fly = Fly::Done;
                shotFrom = frame + 1;
            }
        } else if (menu.open) {  // paused
        } else if (playing) {
            phys::PlayerInput in = readPlayerInput(camera.yaw);
            if (opt.act == "run") in.move = {std::sin(camera.yaw), -std::cos(camera.yaw)};
            if (play.driving() || play.down()) aimOn = false;
            play.setAiming((captured && aimOn) || opt.act == "aim" || opt.act == "shoot");
            if (opt.act == "shoot" && acted > 0.3f * float(play.shotsFired() + 1) && play.shotsFired() < 5) play.shootNearest();
            if (opt.act == "knock" && acted > 0.2f && !play.down() && acted < 1.0f)
                play.knockPlayer({std::sin(camera.yaw) * 7.0f, 3.0f, -std::cos(camera.yaw) * 7.0f});
            phys::DriveInput drive = readDriveInput();
            if (opt.act == "drive") {  // into the nearest car, then away
                if (!play.driving() && play.settled()) play.toggleCar(40.0f);
                drive.throttle = 1.0f;
            }
            play.setDrive(drive);
            play.update(in, looking ? mouseDelta : glm::vec2(0.0f), dt, camera);
            if (opt.act == "watch") camera = viewCamera;
        } else {
            camera.update(readCameraInput(looking, mouseDelta), dt);
        }
        {
            glm::dvec3 feet;
            std::vector<glm::mat4> joints;
            std::vector<glm::dvec3> feetOf;
            std::vector<int> variants;
            if (playing && opt.act != "watch" && play.body(feet, joints)) feetOf.push_back(feet), variants.push_back(0);
            if (playing) play.walkers(variants, feetOf, joints);
            if (opt.lineup)  // every variant in rows from the view's target on
                lineup(game->people, {view->target.x, world.island().ground({view->target.x, view->target.z}), view->target.z},
                       viewCamera.yaw, opt.shot.empty() ? float(SDL_GetTicks()) / 1000.0f : 0.0f, variants, feetOf, joints);
            renderer.setCharacters(variants, feetOf, joints);
            std::vector<VehicleDraw> cars;
            if (playing) play.vehicles(cars);
            renderer.setVehicles(cars);
            renderer.setHiddenCars(playing ? play.hiddenCars() : std::vector<glm::dvec3>{});
            std::vector<phys::FenceDraw> panels;
            std::vector<phys::FenceHole> holes;
            if (playing) play.fences(panels, holes);
            renderer.setFences(panels, holes);
        }

        World::Changes changes = world.update({camera.pos.x, camera.pos.z}, kUploadBudget);
        for (const grid::CellCoord c : changes.evictions) renderer.evictCell(c);
        for (CellMesh& m : changes.uploads)
            renderer.uploadCell(m.cell, m.lod, std::move(m.mesh), std::move(m.plants));
        renderer.stream(kUploadBudget, double(SDL_GetTicks()) / 1000.0);
        const bool shotPhase = fly == Fly::Off || (fly == Fly::Done && frame >= shotFrom);
        acted = playing && play.settled() ? acted + dt : 0.0f;
        settled = shotPhase && world.idle() && !renderer.busy() && (!playing || play.settled()) &&
                          (opt.act.empty() || acted > (opt.act == "watch" ? 25.0f : 2.0f))
                      ? settled + 1 : 0;

        if (playing && play.aiming() && !menu.open) drawCrosshair();
        switch (menu.draw(SDL_GetPerformanceCounter())) {
            case MenuAction::NewGame:
                if (menu.inGame || menu.seed() != game->seed) {  // a new world: rebuilt from scratch
                    game.reset();
                    renderer = Renderer();
                    if (!renderer.init(TOWN_SHADER_DIR)) return false;
                    if (type) renderer.setShowcase(showcase.mesh());
                    game = std::make_unique<Game>(menu.seed(), threads);
                    std::printf("new game, seed %lu\n", menu.seed());
                    setUp();
                }
                playing = true;
                game->play.spawn({camera.pos.x, camera.pos.z}, camera.yaw);
                menu.open = false, menu.inGame = true;
                ImGui::EndFrame();
                continue;  // the old world's references are gone
            case MenuAction::Resume: menu.open = false; break;
            case MenuAction::Quit: running = false; break;
            case MenuAction::None: break;
        }
        if (opt.shot.empty() && !menu.open) {
            drawOverlay(stats, camera, playing ? "play" : "fly", world.stats(), renderer.stats(),
                        lodTint, debugOff);
            if (showcase.drawPanel()) renderer.setShowcase(showcase.mesh());
        }
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        renderer.setDebugOff(debugOff);
        // Shots freeze the cloud clock, so the sky is the same every run.
        const double now = double(SDL_GetTicks()) / 1000.0;
        renderer.draw(camera, w, h, lodTint, now, opt.shot.empty() ? now : 0.0);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        const bool shotTimeout = shotPhase && frame == shotFrom + kShotTimeoutFrames;
        if (!opt.shot.empty() && (settled == kShotSettleFrames || shotTimeout)) {
            if (settled < kShotSettleFrames) std::printf("streaming not idle, shooting anyway\n");
            shotOk = gl::saveScreenshot(opt.shot, w, h);
            std::printf(shotOk ? "saved %s (%dx%d, frame %ld)\n"
                               : "FAILED to save %s (%dx%d, frame %ld)\n",
                        opt.shot.c_str(), w, h, frame);
            if (playing && play.crowd())
                std::printf("people %d, ragdolls %d, shots %d\n", play.crowd()->count(), play.crowd()->ragdolls(), play.shotsFired());
            const World::Stats& ws = world.stats();
            const Renderer::Stats& rs = renderer.stats();
            std::printf("cells L0 %d  L1 %d  L2 %d  %.0f MB; drawn %d meshes + %lld plants "
                        "%.2f Mtri, shadow %.2f Mtri\n",
                        ws.resident[0], ws.resident[1], ws.resident[2],
                        double(ws.bytes) / (1 << 20), rs.meshes[0], rs.plants[0],
                        double(rs.triangles[0]) * 1e-6,
                        double(rs.triangles[1] + rs.triangles[2]) * 1e-6);
            std::printf("gpu plants %.2f ms, clouds %.2f ms, frame %.2f ms\n", rs.gpuMs[Renderer::kGpuPlants],
                        rs.gpuMs[Renderer::kGpuClouds], std::accumulate(rs.gpuMs.begin(), rs.gpuMs.end(), 0.0f));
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
