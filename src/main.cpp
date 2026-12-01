// town: window, GL 4.6 core context, input, ImGui overlay, main loop. Flags: options.hpp.
// Controls (CLAUDE.md): click to capture the mouse (Esc frees it, menu.hpp) or hold the right
// button to look; fly with WASD, Q/E, Shift, wheel = speed; Tab: third person (play.hpp) and
// back; M the map (map_view.hpp); F5 reloads shaders.
#include "app_window.hpp"
#include "camera.hpp"
#include "flyover.hpp"
#include "game.hpp"
#include "gen/building.hpp"
#include "gl.hpp"
#include "hud.hpp"
#include "input.hpp"
#include "loading.hpp"
#include "menu.hpp"
#include "missions/generate.hpp"
#include "options.hpp"
#include "overlay.hpp"
#include "people.hpp"
#include "plan.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "sounds.hpp"
#include "speaker.hpp"
#include "terrain.hpp"
#include "views.hpp"
#include "world.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <memory>
#include <numeric>
#include <optional>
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

constexpr double kTownMapHalf = 8192.0;  // --map: the town's 16 km square (-region: 32 km, -world: all of it)

// A train standing at the platforms nearest the player (--act train waits for one).
bool trainHere(const Play& play) {
    for (const Trains::Train& t : play.trains().trains())
        if (t.stopped >= 0 && glm::length(glm::vec2(play.trains().car(t, 4).pos.x, play.trains().car(t, 4).pos.z) -
                                          glm::vec2(play.focus().x, play.focus().z)) < 150.0f)
            return true;
    return false;
}

bool run(const Options& opt) {
    const town::RegionFrame region = town::catalogue(opt.seed)[opt.region];
    if (!opt.map.empty()) {
        const town::Plan plan(region);
        std::vector<std::uint8_t> rgb = town::debugMap(plan, 1024, kTownMapHalf);
        missions::mapMissions(missions::generateMissions(plan), rgb, 1024, kTownMapHalf);
        const std::vector<std::uint8_t> region = town::debugMap(plan, 1024, 2.0 * kTownMapHalf);
        const std::vector<std::uint8_t> world = town::debugMap(plan, 1024);
        const std::size_t dot = opt.map.rfind('.');
        const auto named = [&](const char* tag) {
            return opt.map.substr(0, dot) + tag + (dot == std::string::npos ? "" : opt.map.substr(dot));
        };
        return gl::writePng(opt.map, 1024, 1024, rgb.data()) && gl::writePng(named("-region"), 1024, 1024, region.data()) &&
               gl::writePng(named("-world"), 1024, 1024, world.data());
    }
    const View* view = findView(opt.view);
    if (!view) {
        std::fprintf(stderr, "unknown --view %s; known:", opt.view.c_str());
        for (const View& v : kViews) std::fprintf(stderr, " %s", v.name);
        std::fprintf(stderr, "\n");
        return false;
    }
    Teardown teardown;
    SDL_Window* window = openWindow(opt, teardown);
    if (!window) return false;

    startUi(window, teardown.context);
    teardown.imgui = true;

    // The town builds on a worker (Game is pure) while the renderer compiles and bakes.
    bool quitAsked = false;
    const auto loading = [&] { loadingFrame(window, quitAsked); };
    const int threads = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    const auto startGame = [threads](town::RegionFrame frame) {
        return std::async(std::launch::async, [frame, threads] { return std::make_unique<Game>(frame, threads); });
    };
    const auto finishGame = [&](std::future<std::unique_ptr<Game>>& pending) {
        while (pending.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready) loading();
        return pending.get();
    };
    auto pending = startGame(region);

    Renderer renderer;
    if (!renderer.init(TOWN_SHADER_DIR, loading)) return false;

    std::unique_ptr<Game> game = finishGame(pending);
    Camera camera;
    const auto setUp = [&] {  // the renderer and camera for the game's seed
        const terrain::Island& island = game->world.island();
        renderer.setPlazaHeight(island.plazaHeight());
        // The player (variant 0) and the pedestrians: procedural people (people.hpp).
        const People& people = game->people;
        renderer.initCharacters(people.rigs(), people.close(), anim::Animator::itemMesh(people.joints() - 1), people.joints(), loading);
        camera = Camera{};
        camera.ground = &island;
        placeView(camera, *view, island);
    };
    setUp();
    const Camera viewCamera = camera;  // --act watch keeps looking from here
    Speaker speaker(opt.shot.empty() && !opt.flyover && opt.frames < 0);  // no device in automated runs
    Sounds sounds;
    double dayClock = double(opt.time);  // seconds into the day (daylight.hpp)
    Menu menu;
    menu.open = opt.menu();
    menu.setSeed(opt.seed);
    bool playing = opt.play;
    if (playing && opt.act == "watch") {  // out of the picture, 50 m behind the camera
        const glm::vec2 t(view->target.x, view->target.z), back = glm::vec2(view->pos.x, view->pos.z) - t;
        const glm::vec2 at = glm::vec2(view->pos.x, view->pos.z) +
                             (glm::length(back) > 1.0f ? glm::normalize(back) : glm::vec2(0.0f, 1.0f)) * 50.0f;
        game->play.spawn({at.x, at.y}, camera.yaw);
    } else if (playing && !(opt.mission >= 0 && game->begin(opt.mission))) {
        // The start (no --view): on the sidewalk nearest the camera.
        const glm::dvec2 at(camera.pos.x, camera.pos.z);
        float yaw = camera.yaw;
        game->play.spawn(opt.view == "default" ? Play::onSidewalk(game->world.plan(), at, yaw) : at, yaw);
    }

    FrameStats stats;
    bool running = !quitAsked, shotOk = true;
    bool captured = false;   // mouse captured by a left click; Esc releases
    bool rightHeld = false;  // right button held over the scene
    bool aimOn = false;      // aiming (right click toggles it while playing)
    long settled = 0;  // consecutive frames with streaming idle (after the flyover)
    float acted = 0.0f;  // s the --act has run since the player settled
    float rode = 0.0f;   // --act train: s on the train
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
                        if (opt.menu()) {  // toggles the menu in game; the start menu stays
                            menu.open = !(menu.open && menu.inGame);
                            captured = false;
                        } else if (captured) {
                            captured = false;
                        } else {
                            running = false;
                        }
                    }
                    if (event.key.key == SDLK_F5) renderer.reloadShaders();
                    if (menu.open) break;
                    if (event.key.key == SDLK_M && (playing || fly == Fly::Off))  // the free camera too
                        game->map.toggle(playing ? game->at() : glm::dvec2(camera.pos.x, camera.pos.z)), captured = false;
                    if (event.key.key == SDLK_F && playing) play.toggleHolster();
                    if (event.key.key == SDLK_E && playing && !game->accept()) play.toggleCar();
                    if (event.key.key == SDLK_BACKSPACE && playing) game->missions.quit();
                    if (event.key.key == SDLK_I && playing) play.flipCar();
                    if (event.key.key == SDLK_Q && playing) play.toggleGear();
                    if (playing && event.key.key >= SDLK_5 && event.key.key <= SDLK_8)  // car cameras
                        play.setCarView(CarCamera::View(int(event.key.key - SDLK_5)));
                    if (event.key.key == SDLK_TAB && fly == Fly::Off) {
                        playing = !playing;
                        // In a run, back to the player where they are; else a new spawn here.
                        if (playing && !(game->missions.run() && play.spawned())) play.spawn({camera.pos.x, camera.pos.z}, camera.yaw);
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if ((uiMouse && !captured) || menu.open || game->map.open()) break;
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
        } else if (menu.open || game->map.open()) {  // paused (the menu, the map)
        } else if (playing) {
            phys::PlayerInput in = readPlayerInput(camera.yaw);
            if (opt.act == "run") in.move = {std::sin(camera.yaw), -std::cos(camera.yaw)};
            if (play.driving() || play.flying() || play.down()) aimOn = false;
            play.setAiming((captured && aimOn) || opt.act == "aim" || opt.act == "shoot");
            if (opt.act == "shoot" && acted > 0.3f * float(play.shotsFired() + 1) && play.shotsFired() < 5) play.shootNearest();
            if (opt.act == "knock" && acted > 0.2f && !play.down() && acted < 1.0f)
                play.knockPlayer({std::sin(camera.yaw) * 7.0f, 3.0f, -std::cos(camera.yaw) * 7.0f});
            phys::DriveInput drive = readDriveInput();
            const int carView = opt.act == "roadside" ? 0 : opt.act == "cockpit" ? 1 : opt.act == "side" ? 3 : -1;
            if (opt.act == "drive" || carView >= 0) {  // into the nearest car, then away
                if (!play.driving() && play.settled() && play.toggleCar(40.0f) && carView >= 0)
                    play.setCarView(CarCamera::View(carView));
                drive.throttle = 1.0f;
            }
            play.setDrive(drive);
            phys::FlightInput flight = readFlightInput();
            if (opt.act == "eyes" || opt.act == "fly-cockpit") play.setCarView(CarCamera::View::FirstPerson);
            if (opt.act == "fly" || opt.act == "fly-cockpit") {  // into the airfield's plane, full throttle, then up
                if (!play.flying() && play.settled()) play.toggleCar();
                flight.throttle = 1.0f;
                const phys::Aircraft* a = play.plane();
                flight.pitch = a && a->heli() ? (a->altitude() > 40.0f ? -1.0f : 0.0f)  // up, then nose down: forward
                               : a && a->altitude() < 60.0f && glm::length(a->velocity()) > 60.0f ? 0.6f : 0.0f;
                if (a && !a->heli()) flight.roll = std::clamp(-3.0f * a->body(1.0f)[0].y, -1.0f, 1.0f);  // wings held level (let go, they stay as they are)
            }
            play.setFlight(flight);
            play.update(in, looking ? mouseDelta : glm::vec2(0.0f), dt, camera);
            game->updateMissions(dt, camera);
            if (opt.act == "train" && !play.riding() && trainHere(play)) play.board(200.0f);
            if (opt.act == "train" && play.riding()) rode += dt;
            if (opt.act == "watch" || (opt.act == "train" && !play.riding())) camera = viewCamera;
            const ImVec2 size = ImGui::GetIO().DisplaySize;
            if (size.y > 0.0f) play.populate(camera, size.x / size.y, dt);
        } else {
            camera.update(readCameraInput(looking, mouseDelta), dt);
        }
        {
            glm::dvec3 feet;
            std::vector<glm::mat4> joints;
            std::vector<glm::dvec3> feetOf;
            std::vector<int> variants;
            const bool talk = game->givers.talking() >= 0;  // the camera stands where the player is
            if (playing && opt.act != "watch" && !talk && play.body(feet, joints)) feetOf.push_back(feet), variants.push_back(0);
            if (playing) play.walkers(variants, feetOf, joints), game->givers.draws(variants, feetOf, joints);
            if (opt.lineup)  // every variant in rows from the view's target on
                lineup(game->people, {view->target.x, world.island().ground({view->target.x, view->target.z}), view->target.z},
                       viewCamera.yaw, opt.shot.empty() ? float(SDL_GetTicks()) / 1000.0f : 0.0f, variants, feetOf, joints);
            renderer.setCharacters(variants, feetOf, joints, glm::dvec3(camera.pos));
            feedRenderer(renderer, *game, playing);
        }

        World::Changes changes = world.update({camera.pos.x, camera.pos.z}, kUploadBudget);
        for (const grid::CellCoord c : changes.evictions) renderer.evictCell(c);
        for (const world::FarTile& t : changes.farEvictions) renderer.evictFar(t.key());
        for (const FarMesh& m : changes.farUploads) renderer.uploadFar(m.tile.key(), m.tile.origin(), m.mesh);
        for (CellMesh& m : changes.uploads)
            renderer.uploadCell(m.cell, m.lod, std::move(m.mesh), std::move(m.plants));
        renderer.stream(kUploadBudget, double(SDL_GetTicks()) / 1000.0);
        const bool shotPhase = fly == Fly::Off || (fly == Fly::Done && frame >= shotFrom);
        acted = playing && (play.settled() || play.flying()) ? acted + dt : 0.0f;  // a plane outruns the colliders
        if (opt.act == "map" && acted > 1.0f && !game->map.open()) game->map.toggle(game->at());
        settled = shotPhase && world.idle() && !renderer.busy() && (!playing || play.settled() || play.flying()) &&
                          (opt.act.empty() || acted > (opt.act == "watch" ? 25.0f : opt.act.starts_with("fly") ? 30.0f : 2.0f)) &&
                          (opt.act != "train" || rode > 25.0f) &&
                          ((opt.act != "drive" && opt.act != "side" && opt.act != "roadside" && opt.act != "cockpit") || play.driving())
                      ? settled + 1 : 0;

        if (playing && play.aiming() && !menu.open) drawCrosshair();
        if (playing && !menu.open) game->overlay(camera);
        else if (fly == Fly::Off && !menu.open && (opt.shot.empty() || game->map.open())) game->overlay(camera, true);  // flying
        speaker.pause(menu.open);
        speaker.with([&](audio::Mixer& m) { sounds.update(*game, playing, camera, dt, m); });
        speaker.pump(dt);
        menu.trophy = game->missions.progress().trophy(game->seed);
        switch (menu.draw(SDL_GetPerformanceCounter())) {
            case MenuAction::NewGame:
                ImGui::EndFrame();
                if (menu.inGame || menu.seed() != game->seed || !world.plan().frame().home()) {  // a new world: rebuilt from scratch
                    game.reset();
                    renderer = Renderer();
                    auto next = startGame(town::catalogue(menu.seed()).front());
                    if (!renderer.init(TOWN_SHADER_DIR, loading)) return false;
                    game = finishGame(next);
                    std::printf("new game, seed %u\n", unsigned(menu.seed()));
                    setUp();
                    running = !quitAsked;
                }
                playing = true;
                {
                    float yaw = camera.yaw;
                    const glm::dvec2 at = Play::onSidewalk(game->world.plan(), {camera.pos.x, camera.pos.z}, yaw);
                    game->play.spawn(at, yaw);
                }
                menu.open = false, menu.inGame = true;
                continue;  // the old world's references are gone
            case MenuAction::Resume: menu.open = false; break;
            case MenuAction::Quit: running = false; break;
            case MenuAction::None: break;
        }
        // The speedometer also in shots (the frame rate not, so checkpoints stay comparable).
        const std::optional<float> kmh = playing && !menu.open ? std::optional(play.speed() * 3.6f) : std::nullopt;
        if (opt.shot.empty() || kmh) drawFps(stats, kmh, opt.shot.empty());
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        renderer.setDebugOff(opt.debugOff);
        if (opt.shot.empty()) dayClock += dt;  // shots keep the time they were given
        renderer.setDaylight(dayclock::at(dayClock));
        // Shots freeze the cloud clock, so the sky is the same every run.
        const double now = double(SDL_GetTicks()) / 1000.0;
        renderer.draw(camera, w, h, opt.lodTint, now, opt.shot.empty() ? now : 0.0);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        const bool shotTimeout = shotPhase && frame == shotFrom + kShotTimeoutFrames * (opt.act == "train" ? 3 : 1);  // a train comes at 42 s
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

    return shotOk;  // the renderer, then teardown
}

}  // namespace

int main(int argc, char** argv) {
    const std::optional<Options> opt = parseArgs(argc, argv);
    if (!opt) return 1;
    if (opt->help) return 0;
    return run(*opt) ? 0 : 1;
}
