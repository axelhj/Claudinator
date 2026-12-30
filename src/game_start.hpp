#pragma once

#include "game_session.hpp"
#include "ticket_menu.hpp"

#include <thread>

// Captures and benchmarks are reproducible and never touch a player's world.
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

inline std::unique_ptr<Game> warmGame(RegionCache& regions, town::RegionFrame frame, int threads, const views::View& view, bool station, bool airport, bool warm, bool flyover, bool descent, bool timeStartup, town::Showcase showcase, float drawDistanceScale, const std::filesystem::path& directory, std::optional<glm::dvec2> point) {
    const auto started = std::chrono::steady_clock::now();
    const auto buildPeople = [seed = std::uint32_t(frame.worldSeed)] { return People(seed); };
    auto game = showcase == town::Showcase::None ? std::make_unique<Game>(frame, threads,
        std::async(std::launch::async, buildPeople), regions) : std::make_unique<Game>(frame, threads, showcase);
    if (!directory.empty()) {
        game->save=std::make_unique<WorldSave>(directory,game->world.plan(),game->play,game->battle);
        game->world.applyDamage(game->play.fires().takeUpdates());
    }
    if (timeStartup) std::printf("world and gameplay data ready in %.2f s\n",
                                std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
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
    game->world.update(at, 0, warm, height, {}, drawDistanceScale);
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
        (town::RegionFrame frame,const views::View& pose,bool station=false,bool airport=false,std::optional<glm::dvec2> point={}) {
        return std::async(std::launch::async,[=] {
            return warmGame(*cache,frame,threads,pose,station,airport,!immediate,fly,descent,!immediate,showcase,scale,directory,point);
        });
    };
}

// Airport transfers and direct world-map jumps go through the same save,
// loading and inventory handoff. Keep the old game alive until arrival is valid.
template<class Launcher>
std::unique_ptr<Game> loadDestination(Game& from,TicketDestination destination,std::optional<glm::dvec2> point,
                                      const Launcher& start,const views::View& view,const std::function<void()>& loading) {
    if (from.save) from.save->flush();
    auto pending=start(town::planet(from.seed)[destination.region],view,true,destination.airport,point);
    auto next=finishGame(pending,loading);
    const int target=destination.airport ? destination.station : next->mainStation();
    if (!point && !town::travel::arrival(next->world.plan(),target,destination.airport)) return {};
    from.missions.quit();
    next->play.inheritInventory(from.play);
    next->play.inheritCameraModes(from.play);
    return next;
}

inline bool localArrival(Game& game,Camera& camera,TicketDestination destination,bool map,bool playing) {
    game.missions.quit();
    if (!map) return game.arrive(destination.station,camera,destination.airport);
    const auto gates=town::travel::gateways(game.world.plan());
    if (gates.empty()) return false;
    game.teleport(gates.front()->gate(),camera,!playing);
    return true;
}
