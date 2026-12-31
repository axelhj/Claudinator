                                                                                         
                                                                                
                              
                                                                
                                                                                     
                                                              
                                                                                               
                                                                          
                                       
                                                                                          
                                                                                           
                                        
                                                                          
                                                                                      
                                                                                       
                                                                                      
                                                                                          
                                                                                       
                                                                                          
                                                                                    
                                                                                       
                                                                                            
                                                                                               
                                                                                              
                                                            
                                               
                                                                                          
                                                                                        
                                                                               
                                                
#pragma once

#include "renderer.hpp"
#include "weather.hpp"
#include "regions.hpp"
#include "province.hpp"
#include "views.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

struct Options {
    std::uint32_t seed = 42;
    std::optional<unsigned> region;
    std::optional<town::province::Key> province;
    town::Showcase showcase = town::Showcase::None;
    bool transitions = false, vehicles = false, garage = false, buildings = false;
    std::string view = "default", treeStage, treeStudy, hillStage;
    std::string shot, map;                                        
    std::string act;                                                                              
    long frames = -1;                          
    bool lodTint = false, flyover = false, play = false, lineup = false, noMenu = false;
    bool streetBenchmark = false, descent = false, fastFlyover = false, captureFades = false, watersheds = false;
    bool referenceWorld=false, review=false;
    bool roadDemo=false, profileView=false, profileBlasts=false, checkStreetCull=false;
    bool help = false, shortDrawDistance = false, headless = false;
    int mission = -1;                              
    bool overrideTime = false;
    long time = 60;                                                                               
    unsigned renderScale = 0; // Automatic unless --render-scale fixes a percentage.
    gen::TreeLook treeLook{};
    weather::Mode weatherMode = weather::Mode::Auto;
    unsigned debugOff = 0;                            
                                                                     
    bool carAction() const { return act == "drive" || act == "drive-far" || act == "side" || act == "roadside" || act == "cockpit"; }
    bool menu() const { return !noMenu && shot.empty() && !flyover && frames < 0; }
};

inline constexpr const char* kUsage =
    "usage: town [flags]\n"
    "  --province X Z  choose a planning window for a headless capture\n"
    "  --headless --garage-stage DIRECTORY --view burnout  capture a standing burnout at night\n"
    "  --headless --view downtown-race --shot PATH  stage the same shots in the largest city\n"
    "  --headless --view street-race --shot PATH  capture the race start on a generated city street\n"
    "  --headless --garage-stage DIRECTORY --view riders  capture riding positions and tyre slides\n"
    "  --headless --garage-stage DIRECTORY --view fire-snag  compare wreck and stump weathering\n"
    "  --headless --building-stage DIRECTORY --view towers  compare tower styles and roof details\n"
    "  --headless --shot PATH  render directly to an image without opening a desktop window\n"
    "  --check-street-cull --headless --shot PATH  compare full and culled pixels at one fixed view\n"
    "  --profile-blasts --shot PATH  measure 180 frames of bomb impacts and spreading fires\n"
    "  --profile-view --shot PATH  measure 180 settled frames at the selected fixed view\n"
    "  --review --play --shot PATH  inspect a short replay of the selected action\n"
    "  --road-demo  tour the road network from the selected view (F9 to toggle, +/- for speed)\n"
    "  --tree-age young|mature|old  --tree-season spring|summer|autumn|winter  --weather auto|clear|rain|snow|sunshine|scattered|overcast\n"
    "  --seed N  --region N  --reference-world  --view NAME  --shot PATH  --hill-stage DIRECTORY  --transition-stage DIRECTORY  --vehicle-stage DIRECTORY  --garage-stage DIRECTORY  --building-stage DIRECTORY  --tree-stage DIRECTORY [--tree-study portraits|roadside|seasons|shadows|distance|forest|close|grass]  --frames N  --map PATH  --lod-tint\n"
    "  --showcase highways|farms|industry|airports|dirt (requires --shot)\n"
    "  --watersheds (with --map, preview drainage on the mainland)\n"
    "  --off shadows,cloud-shadows,forest-shade,woodland-shade,forest-view,distant-forest,tree-close,street-cull,coast-reflection,mullions,interior,painted  --short-draw-distance  --render-scale 60\n"
    "  --flyover  --flyover-descent  --flyover-fast  --capture-fades  --street-benchmark  --lineup  --play  --act pause|help|damages|run|aim|patrol|patrol-van|patrol-bike|patrol-map|patrol-foot|patrol-air|flare|flame|drive|drive-far|shoot|knock|enter|shop|watch|talk|fly|fly-cockpit|fly-hover|fly-hold|fly-replay|freefall|tuck|parachute|chute-dive|swim|train|boat|eyes|knife|knife-third|tickets|travel|travel-home|map|map-travel|atlas|atlas-continent|atlas-pass|atlas-coast|atlas-rescue|atlas-travel|atlas-local|atlas-local-city|atlas-local-corner  --mission N  --time S  --no-menu  --help\n"
    "(details at the top of src/options.hpp)\n";

                                                                       
inline std::optional<unsigned> parseDebugOff(std::string_view list) {
    unsigned mask = 0;
    while (!list.empty()) {
        const std::size_t comma = list.find(',');
        const std::string_view item = list.substr(0, comma);
        if (item == "shadows") mask |= Renderer::kNoShadows;
        else if (item == "street-cull") mask |= Renderer::kNoStreetCull;
        else if (item == "coast-reflection") mask |= Renderer::kNoCoastReflection;
        else if (item == "tree-close") mask |= Renderer::kNoTreeClose;
        else if (item == "forest-view") mask |= Renderer::kNoForestView;
        else if (item == "distant-forest") mask |= Renderer::kNoDistantForest;
        else if (item == "woodland-shade") mask |= Renderer::kNoWoodlandShade;
        else if (item == "forest-shade") mask |= Renderer::kNoForestShade;
        else if (item == "cloud-shadows") mask |= Renderer::kNoCloudShadows;
        else if (item == "mullions") mask |= Renderer::kNoMullions;
        else if (item == "interior") mask |= Renderer::kNoInterior;
        else if (item == "painted") mask |= Renderer::kNoPainted;
        else return std::nullopt;
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
    }
    return mask;
}

                                                                  
inline std::optional<Options> parseArgs(int argc, char** argv) {
    Options o;
    const auto bad = [](const char* what, const char* arg) {
        std::fprintf(stderr, "%s: %s\n%s", what, arg, kUsage);
        return std::nullopt;
    };
    const auto number = [](const char* s, auto& out) {
        char* end = nullptr;
        const unsigned long long v = std::strtoull(s, &end, 10);
        using T = std::remove_reference_t<decltype(out)>;
        if (*s == '\0' || *s == '-' || *end != '\0') return false;
        if (v > static_cast<unsigned long long>(std::numeric_limits<T>::max())) return false;
        out = static_cast<T>(v);
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--help" || a == "-h") {
            std::printf("%s", kUsage);
            o.help = true;
            return o;
        }
        if (a == "--lod-tint") o.lodTint = true;
        else if (a == "--headless") o.headless = true;
        else if (a == "--check-street-cull") o.checkStreetCull=true;
        else if (a == "--profile-blasts") o.profileBlasts=true;
        else if (a == "--profile-view") o.profileView=true;
        else if (a == "--road-demo") o.roadDemo=true;
        else if (a == "--flyover") o.flyover = true;
        else if (a == "--capture-fades") o.captureFades = true;
        else if (a == "--watersheds") o.watersheds = true;
        else if (a == "--flyover-descent") o.flyover = o.descent = true;
        else if (a == "--flyover-fast") o.flyover = o.descent = o.fastFlyover = true;
        else if (a == "--province") {
            town::province::Key key{};
            for (auto component:{&key.x,&key.y}) {
                if (++i>=argc) return bad("requires X and Z","--province");
                char* end=nullptr;
                const long v=std::strtol(argv[i],&end,10);
                constexpr int edge=int(town::kChartSpan/(2.*town::province::span));
                if (end==argv[i] || *end || v< -edge || v>edge) return bad("invalid planning window",argv[i]);
                *component=int(v);
            }
            o.province=key;
        }
        else if (a == "--review") o.review=true;
        else if (a == "--reference-world") o.referenceWorld=true;
        else if (a == "--short-draw-distance") o.shortDrawDistance = true;
        else if (a == "--street-benchmark") o.streetBenchmark = true;
        else if (a == "--play") o.play = true;
        else if (a == "--lineup") o.lineup = true;
        else if (a == "--no-menu") o.noMenu = true;
        else if (a == "--building-stage" || a == "--garage-stage" || a == "--vehicle-stage" || a == "--transition-stage" || a == "--hill-stage" || a == "--tree-stage" || a == "--tree-study" || a == "--tree-age" || a == "--tree-season" || a == "--weather" || a == "--seed" || a == "--view" || a == "--shot" || a == "--act" || a == "--map" ||
                 a == "--showcase" || a == "--frames" || a == "--region" || a == "--off" || a == "--mission" || a == "--time" || a == "--render-scale") {
            if (i + 1 >= argc) return bad("missing value for", argv[i]);
            const char* v = argv[++i];
            bool ok = true;
            if (a == "--seed") ok = number(v, o.seed);
            else if (a == "--region") {
                unsigned region = 0;
                ok = number(v, region) && region < town::kRegionCount;
                if (ok) o.region = region;
            }
            else if (a == "--showcase") {
                const std::string_view name = v;
                if (name == "highways") o.showcase = town::Showcase::Highways;
                else if (name == "farms") o.showcase = town::Showcase::Farms;
                else if (name == "industry") o.showcase = town::Showcase::Industry;
                else if (name == "airports") o.showcase = town::Showcase::Airports;
                else if (name == "dirt") o.showcase = town::Showcase::Dirt;
                else ok = false;
            }
            else if (a == "--frames") ok = number(v, o.frames);
            else if (a == "--mission") ok = number(v, o.mission);
            else if (a == "--time") ok = o.overrideTime = number(v, o.time);
            else if (a == "--render-scale") ok = number(v, o.renderScale) && o.renderScale >= 25 && o.renderScale <= 100;
            else if (a == "--view") o.view = v;
            else if (a == "--tree-age") {
                const std::string_view age=v;
                if (age=="young") o.treeLook.age=gen::TreeAge::Young;
                else if (age=="mature") o.treeLook.age=gen::TreeAge::Mature;
                else if (age=="old") o.treeLook.age=gen::TreeAge::Old;
                else ok=false;
            }
            else if (a == "--tree-season") {
                const std::string_view season=v;
                if (season=="spring") o.treeLook.season=gen::TreeSeason::Spring;
                else if (season=="summer") o.treeLook.season=gen::TreeSeason::Summer;
                else if (season=="autumn" || season=="fall") o.treeLook.season=gen::TreeSeason::Autumn;
                else if (season=="winter") o.treeLook.season=gen::TreeSeason::Winter;
                else ok=false;
            }
            else if (a == "--weather") {
                const std::string_view mode = v;
                if (mode == "auto") o.weatherMode = weather::Mode::Auto;
                else if (mode == "clear") o.weatherMode = weather::Mode::Clear;
                else if (mode == "rain") o.weatherMode = weather::Mode::Rain;
                else if (mode == "snow") o.weatherMode = weather::Mode::Snow;
                else if (mode == "sunshine") o.weatherMode = weather::Mode::Sunshine;
                else if (mode == "scattered") o.weatherMode = weather::Mode::Scattered;
                else if (mode == "overcast") o.weatherMode = weather::Mode::Overcast;
                else ok = false;
            }
            else if (a == "--tree-study") {
                o.treeStudy=v;
                ok=o.treeStudy=="roadside" || o.treeStudy=="seasons" || o.treeStudy=="portraits" || o.treeStudy=="shadows" || o.treeStudy=="distance" || o.treeStudy=="forest" || o.treeStudy=="close" || o.treeStudy=="grass";
            }
            else if (a == "--tree-stage") o.treeStage = v;
            else if (a == "--building-stage") o.hillStage = v, o.buildings = true;
            else if (a == "--garage-stage") o.hillStage = v, o.garage = true;
            else if (a == "--vehicle-stage") o.hillStage = v, o.vehicles = true;
            else if (a == "--hill-stage" || a == "--transition-stage") o.hillStage = v, o.transitions = a == "--transition-stage";
            else if (a == "--shot") o.shot = v;
            else if (a == "--map") o.map = v;
            else if (a == "--act") {
                o.act = v;
                ok = o.act == "pause" || o.act == "help" || o.act == "damages" || o.act == "run" || o.act == "aim" || o.act == "drive" || o.act == "drive-far" || o.act == "shoot" ||
                     o.act == "knock" || o.act == "enter" || o.act == "shop" || o.act == "watch" || o.act == "talk" || o.act == "map" || o.act == "map-travel" ||
                     o.act == "atlas" || o.act == "atlas-continent" || o.act == "atlas-pass" || o.act == "atlas-local" || o.act == "atlas-local-city" || o.act == "atlas-local-corner" ||
                     o.act == "atlas-travel" || o.act == "atlas-coast" || o.act == "atlas-rescue" ||
                     o.act == "roadside" || o.act == "cockpit" || o.act == "side" || o.act == "fly" || o.act == "train" ||                                     
                     o.act == "boat" || o.act == "eyes" || o.act == "fly-cockpit" || o.act == "fly-hover" || o.act == "fly-hold" || o.act == "fly-replay" || o.act == "tickets" || o.act == "travel" || o.act == "travel-home" ||
                     o.act == "parachute" || o.act == "swim" || o.act == "freefall" || o.act=="tuck" || o.act=="chute-dive" ||
                     o.act=="patrol" || o.act=="patrol-air" || o.act=="patrol-bike" || o.act=="patrol-van" ||
                     o.act=="patrol-map" || o.act=="patrol-foot" ||
                     o.act == "flare" || o.act == "flame" || o.act == "knife" || o.act == "knife-third";
            } else if (const std::optional<unsigned> off = parseDebugOff(v)) o.debugOff |= *off;
            else ok = false;
            if (!ok) return bad("bad value for", argv[i - 1]);
        } else {
            return bad("unknown flag", argv[i]);
        }
    }
    if (o.province && (!o.headless || o.referenceWorld || o.showcase!=town::Showcase::None))
        return bad("requires a regional --headless capture","--province");
    if (o.review && (!o.play || o.shot.empty() || o.streetBenchmark || o.flyover || o.roadDemo || o.lineup))
        return bad("requires --play and --shot","--review");
    const bool study=(o.garage || (o.buildings && o.view=="towers")) &&
                     !o.hillStage.empty() && o.shot.empty();
    if (o.headless && (!o.map.empty() || !o.treeStage.empty() || (!study && (o.shot.empty() || !o.hillStage.empty()))))
        return bad("requires a game --shot, --building-stage DIRECTORY --view towers or --garage-stage DIRECTORY", "--headless");
    if (o.showcase != town::Showcase::None &&
        (o.shot.empty() || !o.map.empty() || o.play || !o.act.empty() || o.flyover || o.lineup ||
         o.streetBenchmark || o.frames >= 0 || o.region || o.mission >= 0))
        return bad("requires a standalone --shot", "--showcase");
    if (!o.treeStudy.empty() && o.treeStage.empty()) return bad("requires --tree-stage", "--tree-study");
    if (o.watersheds && o.map.empty()) return bad("requires --map", "--watersheds");
    if (o.captureFades && (!o.flyover || o.shot.empty()))
        return bad("requires a flyover and --shot", "--capture-fades");
    if (o.profileBlasts) {
        if (o.profileView || o.checkStreetCull || o.view!="default" || o.showcase!=town::Showcase::None)
            return bad("incompatible options for","--profile-blasts");
        o.profileView=true;
        o.view="fire-bomb";
    }
    if(o.checkStreetCull && (!o.headless || (o.debugOff & Renderer::kNoStreetCull)))
        return bad("requires --headless and street culling enabled","--check-street-cull");
    if((o.profileView || o.checkStreetCull) && (o.shot.empty() || o.play || !o.act.empty() || o.streetBenchmark || o.flyover ||
        o.roadDemo || o.frames>=0 || !o.map.empty() || !o.treeStage.empty() || !o.hillStage.empty() || o.mission>=0))
        return bad("requires a standalone --shot",o.profileBlasts ? "--profile-blasts" : o.profileView ? "--profile-view" : "--check-street-cull");
    if(o.roadDemo && (o.streetBenchmark || o.play || !o.act.empty() || o.flyover || o.lineup ||
                       !o.map.empty() || o.mission>=0 || o.showcase!=town::Showcase::None))
        return bad("incompatible options for","--road-demo");
    if (o.streetBenchmark) {
        if (o.flyover || o.lineup || !o.map.empty() || !o.act.empty() || o.frames >= 0 ||
            o.mission >= 0 || o.view != "default" || o.region.value_or(0u) != 0u)
            return bad("incompatible options for", "--street-benchmark");
        o.play = true;
        o.noMenu = true;
        o.view = "crossing";
        o.act = "watch";
    }
    return o;
}

inline const views::View* findView(std::string_view name) {
    std::string alias;
    if (name == "metropolis") name = "megacity-wide";
    if (name == "metro" || name.starts_with("metro-")) {
        alias = "megacity";
        alias.append(name.substr(5));
        name = alias;
    }
    for (const views::View& v : views::kViews)
        if (name == v.name) return &v;
    return nullptr;
}
