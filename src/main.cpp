#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <exception>
#include "tree_stage.hpp"
#include "transition_stage.hpp"
#include "building_stage.hpp"
#include "game_loop.hpp"
#include "province_survey.hpp"
#include "air_shadow_stage.hpp"
#include "sky_stage.hpp"
#include "burn_stage.hpp"
#include "facade_stage.hpp"

namespace {
bool run(Options opt) {
    const auto launched = std::chrono::steady_clock::now();
    const bool riders = opt.garage && opt.view == "riders";
    const bool shadowRun=opt.garage && opt.view=="shadow-run";
    const View* view = findView((riders || shadowRun) ? "default" : opt.view);
    if (!view) {
        std::fprintf(stderr, "unknown --view %s; known:", opt.view.c_str());
        for (const View& v : kViews) std::fprintf(stderr, " %s", v.name);
        std::fprintf(stderr, "\n");
        return false;
    }
    const unsigned regionId = opt.region.value_or(0u);
    town::RegionFrame region = opt.showcase == town::Showcase::None ? town::planet(opt.seed)[regionId]
        : showcaseFrame(opt.seed, opt.showcase);
    if (opt.showcase==town::Showcase::None && !opt.referenceWorld)
        region=opt.province ? town::province::window(region,*opt.province) :
               opt.view=="default" ? town::province::startingArea(region) : town::province::startingWindow(region);
    if (!opt.map.empty()) return savePlanMaps(opt, region);
    Teardown teardown;
    SDL_Window* window = openWindow(opt, teardown);
    if (!window) return false;
    startUi(window);
    if (opt.garage && opt.view=="fire-snag") return vehicle_lab::burnStudy(window,opt.hillStage,TOWN_SHADER_DIR);
    if (shadowRun) return vehicle_lab::shadowRun(window,opt.hillStage,TOWN_SHADER_DIR);
    if (opt.garage && opt.view=="sky") return vehicle_lab::skyStudy(window,opt.hillStage,TOWN_SHADER_DIR);
    if (riders) return vehicle_lab::riders(window,opt.hillStage,TOWN_SHADER_DIR,opt.seed);
    if (opt.buildings && opt.view=="fire-highrise") return building_lab::facadeStudy(window,opt.hillStage,TOWN_SHADER_DIR);
    if (opt.buildings) return building_lab::run(window,opt.hillStage,TOWN_SHADER_DIR,opt.seed);
    if (!opt.hillStage.empty()) return (opt.garage ? vehicle_lab::garage : opt.vehicles ? vehicle_lab::run : opt.transitions ? transition_lab::run : hill_lab::run)(window, opt.hillStage, TOWN_SHADER_DIR, opt.seed);
    if (!opt.treeStage.empty()) return treeStage(window, opt.treeStage, TOWN_SHADER_DIR, opt.treeStudy, opt.treeLook, opt.debugOff, opt.shortDrawDistance, opt.weatherMode);
    return runLoop(opt,window,view,region,launched);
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
