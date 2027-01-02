#pragma once

#include "game_session.hpp"
#include "ticket_menu.hpp"
#include "loading.hpp"
#include "vulkan_startup.hpp"

#include <thread>

inline std::filesystem::path worldDirectory(const Options& opt) {
    if (!opt.shot.empty() || opt.frames>=0 || opt.flyover || opt.roadDemo || opt.lineup ||
        opt.streetBenchmark || !opt.act.empty() || opt.showcase!=town::Showcase::None) return {};
    auto* directory=SDL_GetPrefPath("Claudinator","town");
    if (!directory) {
        std::fprintf(stderr,"World saves unavailable: %s\n",SDL_GetError());
        return {};
    }
    auto path=std::filesystem::path(reinterpret_cast<const char8_t*>(directory))/"worlds";
    SDL_free(directory);
    return path;
}

inline std::unique_ptr<Game> warmGame(RegionCache& regions, town::RegionFrame frame, int threads,
                                     const views::View& view, bool station, bool airport, bool warm,
                                     bool flyover, bool descent, bool timeStartup, town::Showcase showcase,
                                     float drawDistanceScale, const std::filesystem::path& directory,
                                     std::optional<glm::dvec2> point, std::shared_future<People> roster,
                                     saves::Read scope) {
    const auto started = std::chrono::steady_clock::now();
    if (!roster.valid()) roster=std::async(std::launch::async,
        [seed=std::uint32_t(frame.worldSeed)] { return People(seed); }).share();
    auto game = showcase == town::Showcase::None ? std::make_unique<Game>(frame, threads, roster, regions, directory)
                                                : std::make_unique<Game>(frame, threads, showcase, roster);
    glm::dvec2 at;
    double height = 0.0;
    if (point) at=*point;
    else if (flyover) {
        const glm::vec3 p = flyoverPath(game->world.plan(), view.name, descent).from;
        at = {p.x, p.z};
        height = p.y - std::max(0.0, game->world.island().ground(at));
    } else if (airport) {
        const auto gate=town::travel::arrival(game->world.plan(),0,true);
        at=gate ? glm::dvec2(gate->at.x,gate->at.z) : glm::dvec2(0);
    } else if (station && game->mainStation() >= 0) {
        const auto& rail = game->world.plan().railway();
        const auto& stop = rail.stations[std::size_t(game->mainStation())];
        const auto p = rail.platform(stop, stop.side).arrival;
        at = {p.x, p.z};
    } else {
        const glm::vec3 p = regionalView(*game, view).pos;
        at = {p.x, p.z};
        height = warm ? 0.0 : p.y;
    }
    if (!directory.empty()) {
        game->save=std::make_unique<WorldSave>(directory,game->world.plan(),game->play,game->battle,scope,at);
        game->world.applyDamage(game->play.fires().takeUpdates());
    }
    if (timeStartup) std::printf("world and gameplay data ready in %.2f s\n",
                                std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
    game->world.update(at, 0, warm || point || station || airport, height, {}, drawDistanceScale);
    return game;
}
inline std::unique_ptr<Game> finishGame(std::future<std::unique_ptr<Game>>& pending, const std::function<void()>& loading) {
    while (pending.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready) loading();
    return pending.get();
}

inline auto gameLauncher(const Options& opt,float scale,bool immediate,RegionCache& regions) {
    const int threads = opt.headless && !opt.streetBenchmark && !opt.flyover && !opt.profileView ? 2 :
                        std::clamp(int(std::thread::hardware_concurrency()) - 2, 1, 6);
    return [cache=&regions,threads,scale,immediate,showcase=opt.showcase,fly=opt.flyover,descent=opt.descent,directory=worldDirectory(opt)]
        (town::RegionFrame frame,const views::View& pose,bool station=false,bool airport=false,
         std::optional<glm::dvec2> point={},std::shared_future<People> roster={},
         saves::Read scope=saves::Read::World) {
        return std::async(std::launch::async,[=] {
            return warmGame(*cache,frame,threads,pose,station,airport,!immediate,fly,descent,!immediate,showcase,scale,directory,point,roster,scope);
        });
    };
}

inline bool startGraphics(SDL_Window* window,Renderer& renderer,const Options& opt,float scale,
                          bool& quit,const auto& loading) {
    std::filesystem::path path;
    if (auto* base=SDL_GetPrefPath("Claudinator","town")) {
        path=std::filesystem::path(reinterpret_cast<const char8_t*>(base))/"shader-cache.bin";
        SDL_free(base);
    }
    const auto init=[&] {
        vk::StartupCache cache(appGraphicsContext(),path);
        if (!renderer.init(TOWN_SHADER_DIR,{},opt.debugOff,scale,opt.treeLook)) return false;
        cache.save();
        return true;
    };
    if (opt.headless) {
        if (!init()) return false;
    } else {
        SDL_SetWindowRelativeMouseMode(window,false);
        StartupShaders shaders;
        loading(&shaders);
        if (quit) return false;
        const bool ready=startupTask([&] {
            const ShaderProgress::Watch watch(shaders);
            return init();
        },[&] {
            if (!quit) loading(&shaders);
            else loadingEvents(quit);
            if (quit && !(SDL_GetWindowFlags(window)&SDL_WINDOW_HIDDEN)) SDL_HideWindow(window);
        });
        if (!ready || quit) return false;
        if (shaders.current().done!=shaders.total)
            std::fprintf(stderr,"Expected %u startup shader pipelines, created %u\n",shaders.total,shaders.current().done);
    }
    loading();
    return !quit;
}
