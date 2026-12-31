#pragma once
#include "regional_style.hpp"
#include "camera.hpp"
#include "road_demo.hpp"
#include "game_actions.hpp"
#include "replay.hpp"
#include "travel_survey.hpp"
#include "input.hpp"
#include "boot_menu.hpp"
#include "options.hpp"
#include "overlay.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "sounds.hpp"
#include "speaker.hpp"
#include "street_capture.hpp"
#include "views.hpp"
#include "world.hpp"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include "game_start.hpp"
#include "world_travel.hpp"
namespace {
using views::kViews, views::View;
constexpr long kShotSettleFrames = 3, kShotTimeoutFrames = 3000;
bool runLoop(Options opt,SDL_Window* window,const View* view,const town::RegionFrame& region,
             std::chrono::steady_clock::time_point launched) {
    const unsigned regionId = opt.region.value_or(0u);
    bool quitAsked = false; BootMenu boot(opt.menu() && !opt.play && !opt.roadDemo, opt.play, opt.seed);
    Menu& menu = boot.menu;
    const auto loading = [&] { boot.present(window, quitAsked, false, launched); };
    if (menu.open) loading();
    const bool showImmediately = !opt.roadDemo && (opt.flyover || !opt.shot.empty() || (opt.frames >= 0 && !opt.play));
    const float drawDistanceScale = opt.shortDrawDistance ? 0.5f : 1.0f;
    RegionCache regions;
    const auto startGame=gameLauncher(opt,drawDistanceScale,showImmediately,regions);
    const bool ticketAct=opt.act=="tickets" || opt.act=="travel" || opt.act=="travel-home" || (opt.review && opt.act=="train");
    views::TravelSurvey survey(opt);
    if (survey.active()) view=survey.current();
    auto pending=startGame(region,*view,ticketAct,ticketAct && opt.view=="air-tickets");
    Renderer renderer;
    if (!renderer.init(TOWN_SHADER_DIR, loading, opt.debugOff, drawDistanceScale, opt.treeLook)) return false;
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
    Speaker speaker(opt.shot.empty() && !opt.flyover && !street && opt.frames < 0);
    double dayClock = game->initialClock(double(opt.time),opt.overrideTime);
    weather::Current climate;
    Sounds sounds;
    TicketMenu tickets;
    const auto panelOpen=[&] { return tickets.open() || game->shop.open(); };
    MapScript mapScript; WorldTravel travel;
    bool mapLoading = false, sceneVisible = showImmediately, playing = opt.play, travelled = false;
    startScene(*game,camera,opt,street,ticketAct);
    const Camera viewCamera = camera;
    replay::Playback replay;
    std::optional<RoadDemo> demo;
    ControlNotice notice;
    Camera savedCamera;
    bool savedPlay=false;
    const auto toggleDemo=[&] {
        if(demo) {
            demo.reset(); camera=savedCamera; playing=savedPlay;
        } else {
            const auto eye=camera.precisePosition();
            demo.emplace(game->world.plan(),glm::dvec2(eye.x,eye.z));
            if(!demo->ready()) { demo.reset(); return; }
            savedCamera=camera; savedPlay=playing; playing=false;
            demo->advance(camera,0.);
        }
        sceneVisible=false; menu.open=false; menu.inGame=true; menu.touring=bool(demo);
    };
    if(opt.roadDemo) toggleDemo();
    FrameStats stats;
    bool running=!quitAsked, shotOk=true, captured=false, rightHeld=false, aimOn=false, showCoordinates=false;
    long settled = 0, shotFrom = 0; float acted=0.f,rode=0.f;
    Fly fly = opt.flyover ? Fly::Warmup : Fly::Off;
    FlyoverReport report; FrameTimeReport gameplay; float previousWorkMs = 0.0f;
    FadeCapture fadeCapture;
    auto path = flyoverPath(game->world.plan(), view->name, opt.descent);
    if (opt.fastFlyover) path.speed = 8000.0f;
    for (long frame = 0; running && frame != opt.frames; frame += sceneVisible) {
        const auto workStarted = std::chrono::steady_clock::now();
        World& world = game->world;
        Play& play = game->play;
        play.setTrafficDensity(menu.trafficPercent);
        play.fires().summer=opt.treeLook.season==gen::TreeSeason::Summer;
        play.world().ice={world.plan().seed(),weather::icyRoads(opt.treeLook.season,opt.weatherMode)};
        glm::vec2 mouseDelta{0.0f};
        std::optional<TicketDestination> destination;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (replay.event(event,sceneVisible && playing && !menu.open &&
                             !panelOpen() && !game->map.open() && !game->lift.open())) {
                rightHeld=false;
                continue;
            }
            const bool uiMouse = ImGui::GetIO().WantCaptureMouse;
            switch (event.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN:
                    if (playing && game->shop.key(play,event.key.key,event.key.repeat)) break;
                    if (tickets.open()) { if (!event.key.repeat) destination = tickets.key(event.key.key); break; }
                    if (playing && game->lift.key(play, event.key.key)) break;
                    if (event.key.key == SDLK_ESCAPE) {
                        if (travel.manual() && !menu.open) { travel.cancel(); break; }
                        if (opt.menu()) {
                            menu.open = !(menu.open && menu.inGame);
                            captured = false;
                        } else if (captured) captured = false;
                        else running = false;
                    }
                    if (event.key.key == SDLK_F5) renderer.reloadShaders();
                    if(event.key.key==SDLK_F9 && !event.key.repeat && fly==Fly::Off && !game->map.open()) {
                        toggleDemo(); captured=rightHeld=aimOn=false; break;
                    }
                    if (menu.open) break;
                    if (event.key.key == SDLK_L && !event.key.repeat) showCoordinates = !showCoordinates;
                    if (event.key.key == SDLK_M && !event.key.repeat && (playing || fly == Fly::Off))
                        game->toggleMap(playing ? game->at() : glm::dvec2(camera.precisePosition().x, camera.precisePosition().z), !playing), captured = false;
                    if (game->map.open() || event.key.key == SDLK_M) break;
                    if (const int step=roadDemoSpeedStep(event.key.key); demo && step) {
                        demo->changeSpeed(step);
                        notice.demoSpeed(demo->multiplier());
                    }
                    if (event.key.key == SDLK_O && !event.key.repeat) renderer.setSeason(opt.treeLook.nextSeason());
                    if (event.key.key == SDLK_P && !event.key.repeat) notice.show(cycleWeather(opt.weatherMode));
                    if (event.key.key == SDLK_E && playing && !event.key.repeat) play.toggleHolster();
                    if (event.key.key == SDLK_F && playing && !game->map.open() && !event.key.repeat &&
                        game->useKey(tickets,(event.key.mod & SDL_KMOD_SHIFT)!=0)) captured=rightHeld=false;
                    if (event.key.key == SDLK_BACKSPACE && playing) game->missions.quit();
                    if (event.key.key == SDLK_I && !event.key.repeat)
                        dayClock = toggleDayNightOrFlip(play, playing, dayClock);
                    if (event.key.key == SDLK_Q && playing) play.toggleGear();
                    if (event.key.key==SDLK_H && !event.key.repeat && playing && play.flying())
                        notice.show(holdMessage(play));
                    if (event.key.key==SDLK_C && playing && !event.key.repeat && !ImGui::GetIO().WantCaptureKeyboard)
                        play.firePayload();
                    if (playing && !event.key.repeat && !game->map.open()) playerNumberKey(play, event.key.key);
                    if (playing && captured && !event.key.repeat && !game->map.open() &&
                        (event.key.key == SDLK_LGUI || event.key.key == SDLK_RGUI)) aimOn = !aimOn;
                    if (event.key.key == SDLK_TAB && !event.key.repeat && fly == Fly::Off) {
                        demo.reset(); menu.touring=false; playing = !playing;
                        if (playing) play.landFromDebugFlight(camera, game->missions.run() != nullptr);
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if ((uiMouse && !captured) || menu.open || panelOpen() || game->map.open()) break;
                    if (event.button.button == SDL_BUTTON_LEFT && captured && playing) play.shoot(camera);
                    if (event.button.button == SDL_BUTTON_LEFT) captured = true;
                    if (event.button.button == SDL_BUTTON_RIGHT && captured && playing) rightClick(play, aimOn);
                    else if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = true;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (event.button.button == SDL_BUTTON_RIGHT) rightHeld = false;
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if ((!uiMouse || captured) && !menu.open && !game->map.open() && !panelOpen()) playerWheel(play, camera, playing, event.wheel.y);
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: captured = rightHeld = false; break;
                case SDL_EVENT_MOUSE_MOTION:
                    mouseDelta += glm::vec2(event.motion.xrel, event.motion.yrel);
                    break;
                default: break;
            }
        }
        if (ticketAct && !travelled && opt.act!="tickets") destination=scriptedTicket(opt,world.plan(),play,tickets,travelled);
        play.allowFlareIgnition(weather::flareIgnition(opt.treeLook.season,opt.weatherMode,climate.sky.w));
        OceanTravel ocean;
        const auto trip=game->map.takeTrip();
        const auto localPoint=game->map.takeTeleport();
        if (trip) {
            travel.select(*trip,false);
            demo.reset(); menu.touring=rightHeld=aimOn=false; captured=playing;
        } else if (destination) {
            if (destination->local(world.plan().frame())) {
                travel.cancel(); replay.reset(world); sceneVisible=showImmediately;
                game->missions.quit();
                if (!game->arrive(destination->station,camera,destination->airport)) tickets.unavailable();
                mapLoading=false;
            } else travel.select(*destination);
        }
        if (!trip && !destination && !localPoint && sceneVisible && !menu.open && !panelOpen() && !game->map.open() &&
            !demo && !replay.active() && fly==Fly::Off) {
            if (!travel.manual()) {
                ocean.check(*game,camera,playing,regions);
                if (ocean.trip) travel.select(*ocean.trip,true);
                else travel.cancel();
            }
            if (auto next=travel.poll(*game,camera,playing,ocean,regions,startGame,*view,tickets,renderer.drawDistanceScale())) {
                replay.reset(world);
                travel.switchLandscape(renderer,next->world.plan());
                game=std::move(next);
                sceneVisible=showImmediately || bool(ocean.trip);
                mapLoading=playing && !ocean.trip;
                if (!ocean.trip) { speaker.with([](audio::Mixer& m) { m.stopAll(); }); sounds=Sounds{}; }
                acted=0.f; settled=0; shotFrom=frame+1;
                continue;
            }
        }
        if (const auto point=localPoint) {
            travel.cancel(); replay.reset(world); game->teleport(*point,camera,!playing);
            if (demo) { demo->restart(*point); demo->advance(camera,0.); }
            rightHeld=aimOn=false; captured=playing; sceneVisible=false; mapLoading=playing; mouseDelta={};
        }
        const bool looking = captured || rightHeld || replay.active();
        if (looking != SDL_GetWindowRelativeMouseMode(window))
            SDL_SetWindowRelativeMouseMode(window, looking);
        beginUiFrame();
        const float dt = ImGui::GetIO().DeltaTime;
        const double now = double(SDL_GetTicks()) / 1000.0;
        if (replay.active()) {
            replay.render(window,renderer,world,speaker,camera,dt,now,opt.lodTint);
            if (!replay.active() && (opt.review || opt.act=="fly-replay") && !opt.shot.empty()) return replay.verify(play);
            continue;
        }
        const double sceneTime=replay.sceneTime(now), waterTime=opt.shot.empty() || street ? sceneTime : 0.0;
        play.setWaterTime(float(waterTime));
        if (sceneVisible) stats.add(dt * 1000.0f);
        if (opt.profileView && settled==30) gameplay=FrameTimeReport{};
        if ((opt.profileView && settled>=30) || (opt.frames > 0 && frame >= opt.frames / 2 && sceneVisible))
            gameplay.add(dt * 1000, renderer.stats(), world.stats(), previousWorkMs, presentationTiming());
        if (street) street->advance(dt, sceneVisible && play.settled() && world.idle() && !renderer.busy(),
                                    renderer, world, play, previousWorkMs, presentationTiming());
        if (fly == Fly::Warmup) {
            path.pose(camera, 0.0f);
            if (world.idle() && !renderer.busy()) fly = Fly::Flying;
        } else if (fly == Fly::Flying) {
            if (report.advance(path, camera, dt, renderer.stats(), world.stats(), opt.descent, previousWorkMs, presentationTiming())) {
                report.print();
                fly = Fly::Done;
                shotFrom = frame + 1;
            }
        } else if (menu.open || panelOpen() || game->map.open()) {
        } else if (!sceneVisible) {
            if (playing) {
                if (!mapLoading || !play.controllable()) play.update({}, glm::vec2(0.0f), dt, camera);
                if (opt.act == "watch" || opt.act == "train") camera = viewCamera;
                populateScene(play, camera, dt, true);
            }
        } else if (playing) {
            liveControls(*game,opt,camera,dt,acted,aimOn,captured,looking ? mouseDelta : glm::vec2{});
            scriptedInteriorView(opt, play, camera, acted);
            if (opt.act == "train" && !play.riding() && trainHere(play)) play.board(200.0f);
            if (opt.act == "train" && play.riding()) rode += dt;
            if (street) street->pose(camera);
            else if (opt.act == "watch" || (opt.act == "train" && !play.riding())) camera = viewCamera;
            if (opt.act == "tickets" && play.settled() && (play.atTicketMachine() || play.atAirTicket())) tickets.show(world.plan(),play.atAirTicket(),play.travelPosition());
            populateScene(play, camera, dt);
        } else {
            if(demo) demo->advance(camera,dt);
            else camera.update(readCameraInput(looking, mouseDelta), dt);
            if (opt.shot.empty() && !opt.lineup && !(demo && savedPlay)) play.debugFlight(camera, dt);
        }
        const bool active=sceneVisible && !menu.open && !panelOpen() && !game->map.open() &&
                          (opt.shot.empty() || street || fly==Fly::Flying);
        if (active && (fly==Fly::Flying || (demo && savedPlay))) play.spectatorFires(camera.precisePosition(),dt);
        game->battle.update(play,camera.precisePosition(),active ? dt : 0.f,playing);
        replay::Frame draws;
        const bool recording=replay.prepare(*game,playing && sceneVisible,draws);
        feedRenderer(renderer,*game,playing,camera,float(waterTime),dt,draws);
        drawCharacters(*game,renderer,camera,opt,*view,viewCamera.yaw,playing,float(sceneTime),draws);
        const bool loadingInitialFrame = !sceneVisible;
        if (sceneVisible && !menu.open && (opt.shot.empty() || street)) renderer.updateTreeDetail(previousWorkMs + presentationTiming()[0], dt);
        renderer.setTreeViewer(playing && (play.onFoot() || play.driving()) ? glm::dvec3(play.focus()) : camera.precisePosition());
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
        mapLoading = false;
        const bool shotPhase = fly == Fly::Off || (fly == Fly::Done && frame >= shotFrom);
        const bool waitForFade = !opt.shot.empty() && opt.act.empty() && !street && !demo && !opt.flyover;
        const bool ready = world.idle() && !renderer.busy() && (!waitForFade || !renderer.fadingCells());
        acted=advanceCapture(*game,opt,playing,shotPhase && ready,mapScript,acted,dt,rode,settled);
        if ((opt.act=="pause" || opt.act=="damages") && acted>1.5f && !opt.shot.empty()) menu.open=menu.inGame=true;
        if (playing && play.aiming() && !menu.open) drawCrosshair();
        if (playing && !menu.open) game->overlay(camera);
        else if ((!demo || game->map.open()) && fly == Fly::Off && !menu.open && (opt.shot.empty() || game->map.open())) game->overlay(camera, true);
        if (playing && !menu.open && !game->map.open() && play.atLadder()) ImGui::GetForegroundDrawList()->AddText({24,122},IM_COL32_WHITE,"F   Climb ladder");
        if (playing && !menu.open && !game->map.open() && !game->shop.open()) tickets.draw(play.atTicketMachine(),play.atAirTicket());
        if (opt.shot.empty() || street) dayClock = dayclock::advance(dayClock, dt);
        if (game->save && active) game->save->tick(dt,dayClock);
        auto light = town::regionalLight(world.plan(), camera.precisePosition(), dayClock);
        const bool cabin = playing && play.cameraInCabin();
        climate.update(light, weather::forecast(opt.treeLook.season, opt.weatherMode, game->seed, dayClock, world.plan().island().desert(),world.plan().island().jungle()), dt, camera.pos.y, playing && (play.insideBuilding() || play.sheltered(camera.pos.y) || town::travel::sheltered(world.plan(),camera.precisePosition())), cabin, opt.weatherMode);
        speaker.pause(menu.open || panelOpen());
        speaker.with([&](audio::Mixer& m) { sounds.update(*game, playing, camera, dt, dayclock::isNight(dayClock), light.weather.y * weather::audibility(light), active, m); });
        if (recording) replay.record(*game,std::move(draws),camera,light,waterTime,sounds);
        if (!replay.checkCapture(opt,play,acted,rode)) return false;
        speaker.pump(dt);
        menu.totalDamage=play.policeRecord().history().total;
        menu.spawnDamage=play.policeRecord().history().spawn;
        menu.trophy = game->missions.progress().trophy(game->seed);
        const auto action=boot.action();
        switch (action) {
            case MenuAction::Demo:
                captured=rightHeld=aimOn=false;
                if(menu.inGame || menu.seed()==game->seed) { toggleDemo(); break; }
                [[fallthrough]];
            case MenuAction::NewGame: {
                travel.cancel(); replay.reset(world);
                demo.reset(); menu.touring=false;
                ImGui::EndFrame();
                if (menu.inGame || menu.seed() != game->seed || regionId != world.plan().frame().id) {
                    game.reset();
                    renderer = Renderer();
                    auto nextRegion=town::planet(menu.seed())[regionId];
                    if (region.streaming) nextRegion=town::province::startingWindow(nextRegion);
                    auto next = startGame(nextRegion,*view);
                    if (!renderer.init(TOWN_SHADER_DIR, loading, opt.debugOff, drawDistanceScale, opt.treeLook)) return false;
                    game = finishGame(next, loading);
                    dayClock=game->initialClock(double(opt.time),opt.overrideTime);
                    std::printf("new game, seed %u, region %u\n", unsigned(menu.seed()), regionId);
                    setUp(*view);
                    running = !quitAsked;
                }
                if(action==MenuAction::Demo) { toggleDemo(); continue; }
                playing = true;
                if (!game->play.spawnStarter()) {
                    float yaw = camera.yaw;
                    const glm::dvec2 at = Play::onSidewalk(game->world.plan(), {camera.precisePosition().x, camera.precisePosition().z}, yaw);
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
        if (!menu.open && !game->map.open() && !panelOpen()) { notice.draw(); travel.draw(); }
        if ((!demo && opt.shot.empty()) || kmh || showCoordinates)
            drawFps(stats, kmh, opt.shot.empty(), showCoordinates ? std::optional(camera.precisePosition()) : std::nullopt);
        ImGui::Render();
        int w = 0, h = 0; SDL_GetWindowSizeInPixels(window, &w, &h);
        renderer.setDaylight(light);
        renderer.draw(camera, w, h, opt.lodTint, now, waterTime);
        previousWorkMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - workStarted).count();
        const bool shotTimeout = shotPhase && frame >= shotFrom + kShotTimeoutFrames * (opt.act == "train" ? 3 : 1);
        const bool streetDone = street && street->done();
        const bool mapReady = mapScript.ready(*game, opt) || shotTimeout;
        const bool waiting=travel.waiting() && !game->map.open() && !panelOpen() && !menu.open;
        const bool takeShot = !opt.shot.empty() && !waiting && mapReady && (street ? streetDone : demo ? frame>=100 :
            opt.profileView ? settled>=210 : (!opt.review && captureAction(opt,play,settled>=kShotSettleFrames)) || shotTimeout);
        if (opt.profileView && shotTimeout && !takeShot) { std::fprintf(stderr,"view did not settle\n"); return false; }
        if (takeShot && (opt.review || opt.act=="fly-replay" || failedAirTrip(opt,world.plan(),play,travelled,region.id))) return false;
        if (takeShot || (opt.captureFades && fly == Fly::Flying)) requestFrameCapture();
        presentWindow(window);
        renderer.collectGpuTimes();
        if (opt.captureFades && fly == Fly::Flying) {
            if (opt.view == "beach" || opt.view == "warehouse-seam" || opt.view == "clouds-in") fadeCapture.sampleRoute(report.flown / path.length(), w, h, camera);
            else if (report.flown > .70f * path.length()) fadeCapture.sample(now, w, h, renderer);
        }
        if (takeShot) {
            if (opt.carAction() && play.driving())
                std::printf("eye to car %.2f m\n", glm::distance(camera.precisePosition(), glm::dvec3(play.focus())));
            if (!street && settled < kShotSettleFrames) std::printf("streaming not idle, shooting anyway\n");
            shotOk = captureScene(survey.filename(opt.shot), w, h, frame, world, renderer, playing ? &play : nullptr)
                     && checkStreetCull(opt,survey.filename(opt.shot),window,renderer,camera,w,h,now,waterTime)
                     && mapScript.verify(*game, opt) && (!opt.captureFades || fadeCapture.save(opt.shot));
            if (shotOk && survey.next()) {
                view=survey.current();
                views::placeView(camera,regionalView(*game,*view),world.island());
                settled=0; shotFrom=frame+1;
            } else running=false;
        }
        if (loadingInitialFrame) boot.scenePresented(playing && !menu.open, launched, initialStreaming);
        if (!showImmediately && world.idle() && !renderer.busy()) boot.streamingIdle(launched);
        if (streetDone) { street->print(w, h); break; }
    }
    reportFrames(opt,renderer,gameplay);
    return shotOk && (!street || street->done());
}
}
