#include "app_window.hpp"
#include "camera.hpp"
#include "flyover.hpp"
#include "game_session.hpp"
#include "ticket_menu.hpp"
#include "input.hpp"
#include "boot_menu.hpp"
#include "options.hpp"
#include "overlay.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "sounds.hpp"
#include "speaker.hpp"
#include "street_benchmark.hpp"
#include "views.hpp"
#include "world.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#ifndef TOWN_SHADER_DIR
#error "TOWN_SHADER_DIR must be defined by the build"
#endif
namespace {
using views::kViews;
using views::View;
constexpr long kShotSettleFrames = 3;                                              
constexpr long kShotTimeoutFrames = 3000;
bool run(const Options& opt) {
    const auto launched = std::chrono::steady_clock::now();
    const View* view = findView(opt.view);
    if (!view) {
        std::fprintf(stderr, "unknown --view %s; known:", opt.view.c_str());
        for (const View& v : kViews) std::fprintf(stderr, " %s", v.name);
        std::fprintf(stderr, "\n");
        return false;
    }
    const unsigned regionId = opt.region.value_or(0u);
    const town::RegionFrame region = opt.showcase == town::Showcase::None ? town::catalogue(opt.seed)[regionId]
        : showcaseFrame(opt.seed, opt.showcase);
    if (!opt.map.empty()) return savePlanMaps(opt, region);
    Teardown teardown;
    SDL_Window* window = openWindow(opt, teardown);
    if (!window) return false;
    startUi(window);
    bool quitAsked = false;
    BootMenu boot(opt.menu() && !opt.play, opt.play, opt.seed);
    Menu& menu = boot.menu;
    const auto loading = [&] { boot.present(window, quitAsked, false, launched); };
    if (menu.open) loading();
    const int threads = std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    const bool showImmediately = opt.flyover || !opt.shot.empty() || (opt.frames >= 0 && !opt.play);
    const float drawDistanceScale = opt.shortDrawDistance ? 0.5f : 1.0f;
    const auto startGame = [threads, drawDistanceScale, showImmediately, showcase = opt.showcase, fly = opt.flyover, descent = opt.descent, timeStartup = !showImmediately](town::RegionFrame frame, const View& pose, bool station = false) {
        return std::async(std::launch::async, [=] { return warmGame(frame, threads, pose, station, !showImmediately, fly, descent, timeStartup, showcase, drawDistanceScale); });
    };
    auto pending = startGame(region, *view, opt.act == "tickets" || opt.act == "travel");
    Renderer renderer;
    if (!renderer.init(TOWN_SHADER_DIR, loading, opt.debugOff, drawDistanceScale)) return false;
    std::unique_ptr<Game> game = finishGame(pending, loading); Camera camera;
    const auto setUp = [&](const View& pose) { prepareView(*game, renderer, camera, pose, loading); };
    setUp(*view);
    bool loggedFar = false;
    const auto initialStreaming = std::chrono::steady_clock::now();
    std::optional<StreetBenchmark> street;
    if (opt.streetBenchmark) {
        street.emplace(game->world.plan(), glm::dvec2(view->target.x, view->target.z));
        if (!street->valid()) { std::fprintf(stderr, "no suitable downtown benchmark road\n"); return false; }
        street->pose(camera);
    }
    const Camera viewCamera = camera;
    Speaker speaker(opt.shot.empty() && !opt.flyover && !street && opt.frames < 0);                                
    double dayClock = double(opt.time);                                        
    Sounds sounds;
    TicketMenu tickets;
    const bool ticketAct = opt.act == "tickets" || opt.act == "travel";
    bool sceneVisible = showImmediately, playing = opt.play, travelled = false;
    if (playing && ticketAct && game->mainStation() >= 0) game->arrive(game->mainStation(), camera);
    else if (street) {
        float yaw = camera.yaw;
        const auto at = Play::onSidewalk(game->world.plan(), street->focus(), yaw);
        game->play.spawn(at, yaw);
    } else if (playing && opt.act == "watch") {                                               
        const glm::vec2 t(view->target.x, view->target.z), back = glm::vec2(view->pos.x, view->pos.z) - t;
        const glm::vec2 at = glm::vec2(view->pos.x, view->pos.z) +
                             (glm::length(back) > 1.0f ? glm::normalize(back) : glm::vec2(0.0f, 1.0f)) * 50.0f;
        game->play.spawn({at.x, at.y}, camera.yaw);
    } else if (playing && !(opt.mission >= 0 && game->begin(opt.mission)) &&
               !(opt.view == "default" && game->play.spawnStarter())) {
        const glm::dvec2 at(camera.pos.x, camera.pos.z);
        float yaw = camera.yaw;
        game->play.spawn(opt.view == "default" || std::string_view(view->name) == "megacity" ? Play::onSidewalk(game->world.plan(), at, yaw) : at, yaw);
    }
    FrameStats stats;
    bool running = !quitAsked, shotOk = true;
    bool captured = false;                                                  
    bool rightHeld = false;                                     
    bool aimOn = false;                                                      
    long settled = 0;                                                               
    float acted = 0.0f;                                                 
    float rode = 0.0f;                                 
    long shotFrom = 0;                                         
    Fly fly = opt.flyover ? Fly::Warmup : Fly::Off;
    FlyoverReport report;
    FrameTimeReport gameplay;
    float previousWorkMs = 0.0f;
    FadeCapture fadeCapture;
    auto path = flyoverPath(game->world.plan(), view->name, opt.descent);
    if (opt.fastFlyover) path.speed = 8000.0f;
    for (long frame = 0; running && frame != opt.frames; frame += sceneVisible) {
        const auto workStarted = std::chrono::steady_clock::now();
        World& world = game->world;
        Play& play = game->play;
        glm::vec2 mouseDelta{0.0f};
        std::optional<TicketDestination> destination;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            const bool uiMouse = ImGui::GetIO().WantCaptureMouse;
            switch (event.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN:
                    if (tickets.open()) { if (!event.key.repeat) destination = tickets.key(event.key.key); break; }
                    if (playing && game->lift.key(play, event.key.key)) break;
                    if (event.key.key == SDLK_ESCAPE) {
                        if (opt.menu()) {                                                   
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
                    if (event.key.key == SDLK_M && !event.key.repeat && (playing || fly == Fly::Off))                        
                        game->toggleMap(playing ? game->at() : glm::dvec2(camera.pos.x, camera.pos.z), !playing), captured = false;
                    if (event.key.key == SDLK_F && playing) play.toggleHolster();
                    if (event.key.key == SDLK_E && playing && !game->map.open() && !event.key.repeat) {
                        if (play.boating() && (event.key.mod & SDL_KMOD_SHIFT)) play.hijackBoat();
                        else if (play.atTicketMachine()) tickets.show(world.plan()), captured = rightHeld = false;
                        else game->interact();
                    }
                    if (event.key.key == SDLK_BACKSPACE && playing) game->missions.quit();
                    if (event.key.key == SDLK_I && !event.key.repeat)
                        dayClock = skipNightOrFlip(play, playing, dayClock);
                    if (event.key.key == SDLK_Q && playing) play.toggleGear();
                    if (playing && !event.key.repeat && !game->map.open()) playerNumberKey(play, event.key.key);
                    if (event.key.key == SDLK_TAB && fly == Fly::Off) {
                        playing = !playing;
                        if (playing && !(game->missions.run() && play.spawned())) play.spawn({camera.precisePosition().x, camera.precisePosition().z}, camera.yaw);
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if ((uiMouse && !captured) || menu.open || tickets.open() || game->map.open()) break;
                    if (event.button.button == SDL_BUTTON_LEFT && captured && playing) play.shoot(camera);
                    if (event.button.button == SDL_BUTTON_LEFT) captured = true;
                    if (event.button.button == SDL_BUTTON_RIGHT && captured && playing) aimOn = !aimOn;
                    else if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = true;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = false;
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if ((!uiMouse || captured) && !menu.open && !game->map.open() && !tickets.open()) playerWheel(play, camera, playing, event.wheel.y);
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: captured = rightHeld = false; break;
                case SDL_EVENT_MOUSE_MOTION:
                    mouseDelta += glm::vec2(event.motion.xrel, event.motion.yrel);
                    break;
                default: break;
            }
        }
        if (ticketAct && !travelled && opt.act == "travel" && play.atTicketMachine())
            destination = TicketDestination{(world.plan().frame().id + 1) % town::kRegionCount, -1}, travelled = true;
        if (destination) {
            sceneVisible = showImmediately;
            if (destination->region == world.plan().frame().id) { game->missions.quit(); game->arrive(destination->station, camera); }
            else {
                auto pending = startGame(town::catalogue(game->seed)[destination->region], *view, true);
                auto next = finishGame(pending, loading);
                if (next->mainStation() < 0) { tickets.unavailable(); continue; }
                game->missions.quit();
                next->play.inheritInventory(play);
                game = std::move(next);
                renderer = Renderer();
                if (!renderer.init(TOWN_SHADER_DIR, loading, opt.debugOff, drawDistanceScale)) return false;
                setUp(*view);
                game->arrive(game->mainStation(), camera);
                speaker.with([](audio::Mixer& m) { m.stopAll(); });
                sounds = Sounds{};
                running = !quitAsked;
                acted = 0.0f;
                continue;
            }
        }
        const bool looking = captured || rightHeld;
        if (looking != SDL_GetWindowRelativeMouseMode(window))
            SDL_SetWindowRelativeMouseMode(window, looking);
        beginUiFrame();
        const float dt = ImGui::GetIO().DeltaTime;
        const double now = double(SDL_GetTicks()) / 1000.0;
        play.setWaterTime(float(now));
        if (sceneVisible) stats.add(dt * 1000.0f);
        if (opt.frames > 0 && frame >= opt.frames / 2 && sceneVisible)
            gameplay.add(dt * 1000, renderer.stats(), world.stats(), previousWorkMs, presentationTiming());
        if (street) street->advance(dt, sceneVisible && play.settled() && world.idle() && !renderer.busy(),
                                    renderer, world, play, previousWorkMs, presentationTiming());
        if (fly == Fly::Warmup) {
            path.pose(camera, 0.0f);
            if (world.idle() && !renderer.busy()) fly = Fly::Flying;                         
        } else if (fly == Fly::Flying) {
            if (report.advance(path, camera, dt, renderer.stats(), world.stats(), opt.descent)) {
                report.print();
                fly = Fly::Done;
                shotFrom = frame + 1;
            }
        } else if (menu.open || tickets.open() || game->map.open()) {                               
        } else if (!sceneVisible) {
            if (playing) {
                play.update({}, glm::vec2(0.0f), dt, camera);
                if (opt.act == "watch" || opt.act == "train") camera = viewCamera;
                populateScene(play, camera, dt);
            }
        } else if (playing) {
            phys::PlayerInput in = game->lift.open() ? phys::PlayerInput{} : readPlayerInput(camera.yaw);
            scriptedWalk(opt, camera, in, acted);
            if (play.driving() || play.flying() || play.boating() || play.down()) aimOn = false;
            play.setAiming((captured && aimOn) || opt.act == "aim" || opt.act == "shoot");
            updateTrigger(play, camera, captured);
            if (opt.act == "shoot" && acted > 0.3f * float(play.shotsFired() + 1) && play.shotsFired() < 5) play.shootNearest();
            if (opt.act == "knock" && acted > 0.2f && !play.down() && acted < 1.0f)
                demoCarHit(play, camera.yaw);
            phys::DriveInput drive = readDriveInput();
            const int carView = opt.act == "roadside" ? 0 : opt.act == "cockpit" ? 1 : opt.act == "side" ? 3 : -1;
            if (opt.act == "drive" || opt.act == "boat" || carView >= 0) {                                    
                if (!play.driving() && !play.boating() && play.settled() && play.toggleCar(40.0f) && carView >= 0)
                    play.setCarView(CarCamera::View(carView));
                drive.throttle = 1.0f;
            }
            play.setDrive(drive);
            phys::FlightInput flight = readFlightInput();
            if (opt.act == "eyes" || opt.act == "fly-cockpit" || opt.act == "knife") play.setCarView(CarCamera::View::FirstPerson);
            if (opt.act.starts_with("knife")) play.selectWeapon(1);
            if (opt.act == "fly" || opt.act == "fly-cockpit") {                                                      
                if (!play.flying() && play.settled()) play.toggleCar();
                flight.throttle = 1.0f;
                const phys::Aircraft* a = play.plane();
                flight.pitch = a && a->heli() ? (a->altitude() > 40.0f ? -1.0f : 0.0f)                                
                               : a && a->altitude() < 60.0f && glm::length(a->velocity()) > 60.0f ? 0.6f : 0.0f;
                if (a && !a->heli()) flight.roll = std::clamp(-3.0f * a->body(1.0f)[0].y, -1.0f, 1.0f);                                                     
            }
            play.setFlight(flight);
            play.update(in, looking ? mouseDelta : glm::vec2(0.0f), dt, camera);
            game->updateMissions(dt, camera);
            scriptedInteriorView(opt, play, camera, acted);
            if (opt.act == "train" && !play.riding() && trainHere(play)) play.board(200.0f);
            if (opt.act == "train" && play.riding()) rode += dt;
            if (street) street->pose(camera);
            else if (opt.act == "watch" || (opt.act == "train" && !play.riding())) camera = viewCamera;
            if (opt.act == "tickets" && play.settled() && play.atTicketMachine()) tickets.show(world.plan());
            populateScene(play, camera, dt);
        } else {
            camera.update(readCameraInput(looking, mouseDelta), dt);
        }
        {
            glm::dvec3 feet;
            std::vector<glm::mat4> joints;
            std::vector<glm::dvec3> feetOf;
            std::vector<int> variants;
            const bool talk = game->givers.talking() >= 0;                                          
            if (playing && opt.act != "watch" && !talk && play.body(feet, joints)) feetOf.push_back(feet), variants.push_back(0);
            if (playing) play.walkers(variants, feetOf, joints), game->givers.draws(variants, feetOf, joints);
            if (opt.lineup)                                                    
                lineup(game->people, {view->target.x, world.island().ground({view->target.x, view->target.z}), view->target.z},
                       viewCamera.yaw, opt.shot.empty() ? float(now) : 0.0f, variants, feetOf, joints,
                       opt.view.starts_with("player-face"));
            renderer.setCharacters(variants, feetOf, joints, camera.precisePosition());
            feedRenderer(renderer, *game, playing, camera, float(now));
        }
        const bool loadingInitialFrame = !sceneVisible;
        if (sceneVisible && !menu.open && (opt.shot.empty() || street)) renderer.updateTreeDetail(previousWorkMs + presentationTiming()[0], dt);
        streamWorld(world, renderer, camera, !sceneVisible);
        if (!sceneVisible) {
            if (loadingInitialFrame) reportFarCoverage(world, loggedFar, initialStreaming);
            const auto eye = camera.precisePosition();
            const auto cell = grid::cellAt(eye.x, eye.z);
            const bool groundReady = world.residentLod(cell) == 0 ? renderer.cellCoverageComplete(cell) : world.farReady();
            sceneVisible = world.startupReady() && groundReady && (!playing || menu.open || play.controllable());
            if (!sceneVisible) {
                ImGui::EndFrame();
                boot.present(window, quitAsked, true, launched);
                running = running && !quitAsked;
                continue;
            }
        }
        const bool shotPhase = fly == Fly::Off || (fly == Fly::Done && frame >= shotFrom);
        acted = playing && (play.settled() || play.flying()) ? acted + dt : 0.0f;                                  
        openScriptedMap(*game, opt, acted);
        settled = shotPhase && world.idle() && !renderer.busy() && (!playing || play.settled() || play.flying()) &&
                          (opt.act.empty() || acted > (opt.act == "watch" ? 25.0f : opt.act.starts_with("fly") ? 30.0f : opt.act == "boat" ? 9.0f : 2.0f)) &&
                          (opt.act != "train" || rode > 25.0f) && (opt.act != "boat" || play.boating()) && (opt.act != "enter" || play.insideBuilding()) &&
                          ((opt.act != "drive" && opt.act != "side" && opt.act != "roadside" && opt.act != "cockpit") || play.driving() || play.boating()) && (!opt.act.starts_with("fly") || play.flying())
                      ? settled + 1 : 0;
        if (playing && play.aiming() && !menu.open) drawCrosshair();
        if (playing && !menu.open) game->overlay(camera);
        else if (fly == Fly::Off && !menu.open && (opt.shot.empty() || game->map.open())) game->overlay(camera, true);           
        if (playing && !menu.open && !game->map.open()) tickets.draw(play.atTicketMachine(), game->mainStation());
        speaker.pause(menu.open || tickets.open());
        speaker.with([&](audio::Mixer& m) { sounds.update(*game, playing, camera, dt, m); });
        speaker.pump(dt);
        menu.trophy = game->missions.progress().trophy(game->seed);
        switch (boot.action()) {
            case MenuAction::NewGame: {
                ImGui::EndFrame();
                if (menu.inGame || menu.seed() != game->seed || regionId != world.plan().frame().id) {
                    game.reset();
                    renderer = Renderer();
                    auto next = startGame(town::catalogue(menu.seed())[regionId], *view);
                    if (!renderer.init(TOWN_SHADER_DIR, loading, opt.debugOff, drawDistanceScale)) return false;
                    game = finishGame(next, loading);
                    std::printf("new game, seed %u, region %u\n", unsigned(menu.seed()), regionId);
                    setUp(*view);
                    running = !quitAsked;
                }
                playing = true;
                if (!game->play.spawnStarter()) {
                    float yaw = camera.yaw;
                    const glm::dvec2 at = Play::onSidewalk(game->world.plan(), {camera.pos.x, camera.pos.z}, yaw);
                    game->play.spawn(at, yaw);
                }
                sceneVisible = showImmediately; menu.open = false, menu.inGame = true;
                continue;                                        
            }
            case MenuAction::Resume: menu.open = false; break;
            case MenuAction::Quit: running = false; break;
            case MenuAction::None: break;
        }
        const std::optional<float> kmh = playing && !menu.open ? std::optional(play.speed() * 3.6f) : std::nullopt;
        if (opt.shot.empty() || kmh) drawFps(stats, kmh, camera.precisePosition(), opt.shot.empty());
        ImGui::Render();
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        if (opt.shot.empty() || street) dayClock = dayclock::advance(dayClock, dt);                                        
        renderer.setDaylight(dayclock::at(dayClock));
        renderer.draw(camera, w, h, opt.lodTint, now, opt.shot.empty() || street ? now : 0.0);
        previousWorkMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - workStarted).count();
        const bool shotTimeout = shotPhase && frame >= shotFrom + kShotTimeoutFrames * (opt.act == "train" ? 3 : 1);
        const bool streetDone = street && street->done();
        const bool mapReady = opt.act != "map" || game->map.captureReady();
        const bool takeShot = !opt.shot.empty() && mapReady
                           && (street ? streetDone : settled >= kShotSettleFrames || shotTimeout);
        if (takeShot || (opt.captureFades && fly == Fly::Flying)) requestFrameCapture();
        presentWindow(window);
        renderer.collectGpuTimes();
        if (opt.captureFades && fly == Fly::Flying) {
            if (opt.view == "warehouse-seam" || opt.view == "clouds-in") fadeCapture.sampleRoute(report.flown / path.length(), w, h, camera);
            else if (report.flown > .70f * path.length()) fadeCapture.sample(now, w, h, renderer);
        }
        if (takeShot) {
            if (!street && settled < kShotSettleFrames) std::printf("streaming not idle, shooting anyway\n");
            shotOk = captureScene(opt.shot, w, h, frame, world, renderer, playing ? &play : nullptr)
                     && (!opt.captureFades || fadeCapture.save(opt.shot));
            running = false;
        }
        if (loadingInitialFrame) boot.scenePresented(playing && !menu.open, launched, initialStreaming);
        if (!showImmediately && world.idle() && !renderer.busy()) boot.streamingIdle(launched);
        if (streetDone) { street->print(w, h); break; }
    }
    if (opt.frames > 0) {
        const auto size = renderer.sceneSize();
        std::printf("final scene %dx%d%c", size.x, size.y, 10);
        std::printf("draw-distance budget %.0f%%, trees %.0f / %.0f m, canopy end %.0f m%c", renderer.drawDistanceScale() * 100.0f, renderer.treeDetail().nearDistance() * renderer.drawDistanceScale(),
                    renderer.treeDetail().farDistance() * renderer.drawDistanceScale(), gen::kTreeCanopyEnd * renderer.drawDistanceScale(), 10);
        gameplay.print(opt.play ? "gameplay second half" : "view second half");
    }
    return shotOk && (!street || street->done());                                
}
}              
int main(int argc, char** argv) {
    const std::optional<Options> opt = parseArgs(argc, argv);
    if (!opt) return 1;
    if (opt->help) return 0;
    try {
        return run(*opt) ? 0 : 1;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
