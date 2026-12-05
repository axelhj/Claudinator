// The app's command line. Unknown flags, missing or bad values and unknown --off / --act
// items print the usage (kUsage) and exit 1, so a typo never runs a wrong shot.
//   --seed N       world seed
//   --view NAME    start at a named camera pose (see views.hpp)
//   --shot PATH    wait until streaming is idle, save PATH as PNG (no overlay), exit
//   --frames N     quit after N frames (for automated checks)
//   --map PATH     write the seed's town plan map (town::debugMap, 1024 px, 16 km) as PNG, and
//                  the whole world's beside it (PATH-world.png), and exit
//   --lod-tint     cells tinted by LOD
//   --off LIST     debug: turn off shadows, mullions, interior, painted (comma separated)
//   --flyover      scripted pass over the town, vsync off, prints frame times; --shot then
//                  shoots its last pose
//   --flyover-fast follows the descent path at 8 km/s to stress streaming
//   --street-benchmark  uncapped downtown road pass with live traffic and pedestrians
//   --lineup       every person variant in rows from the view's target on (people.hpp)
//   --play         start in third person at the view's position (--shot waits for the
//                  player to stand); --act run / aim / drive keeps the player doing that,
//                  --act shoot fires at the nearest pedestrian, --act knock throws the
//                  player as if hit by a car, --act watch stands 25 s (traffic comes by),
//                  --act talk stands 2 s (a mission giver close by starts talking),
//                  --act fly boards the plane at hand, full throttle, up, shot at 30 s
//                  (fly-cockpit: from the pilot's seat), --act eyes stands in first person,
//                  --act knife or knife-third displays the held knife from either foot camera,
//                  --act train keeps the view's camera until a train stands at the platforms,
//                  boards it and shoots 25 s into the ride,
//                  the camera kept at the view
//   --mission N    with --play: start mission N, the player 12 m short of its first point
//   --time S       start S seconds into the day (420-540 is night; shots keep the time)
//   --no-menu      no start menu (shots, --flyover and --frames never show it)
//   --help         print the flag list and exit
#pragma once

#include "renderer.hpp"
#include "regions.hpp"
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
    town::Showcase showcase = town::Showcase::None;
    std::string view = "default";
    std::string shot, map;  // empty = interactive / no island map
    std::string act;        // with --play: run, aim, drive, shoot, knock, watch, talk (for shots)
    long frames = -1;  // -1 = run until closed
    bool lodTint = false, flyover = false, play = false, lineup = false, noMenu = false;
    bool streetBenchmark = false, descent = false, fastFlyover = false, captureFades = false, watersheds = false;
    bool help = false;     // --help: usage printed, nothing to run
    int mission = -1;  // --mission: start this run
    long time = 60;    // --time: seconds into the day at the start (daylight.hpp; night from 420)
    unsigned debugOff = 0;  // Renderer::DebugOff bits
    // The start menu shows unless turned off or the run is scripted.
    bool menu() const { return !noMenu && shot.empty() && !flyover && frames < 0; }
};

inline constexpr const char* kUsage =
    "usage: town [flags]\n"
    "  --seed N  --region N  --view NAME  --shot PATH  --frames N  --map PATH  --lod-tint\n"
    "  --showcase highways|farms|industry|airports|dirt (requires --shot)\n"
    "  --watersheds (with --map, preview drainage on the mainland)\n"
    "  --off shadows,mullions,interior,painted\n"
    "  --flyover  --flyover-descent  --flyover-fast  --capture-fades  --street-benchmark  --lineup  --play  --act run|aim|drive|shoot|knock|enter|watch|talk|fly|fly-cockpit|train|boat|eyes|knife|knife-third|tickets|travel  --mission N  --time S  --no-menu  --help\n"
    "(details at the top of src/options.hpp)\n";

// Comma-separated Renderer::DebugOff names; nullopt on an unknown one.
inline std::optional<unsigned> parseDebugOff(std::string_view list) {
    unsigned mask = 0;
    while (!list.empty()) {
        const std::size_t comma = list.find(',');
        const std::string_view item = list.substr(0, comma);
        if (item == "shadows") mask |= Renderer::kNoShadows;
        else if (item == "mullions") mask |= Renderer::kNoMullions;
        else if (item == "interior") mask |= Renderer::kNoInterior;
        else if (item == "painted") mask |= Renderer::kNoPainted;
        else return std::nullopt;
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
    }
    return mask;
}

// nullopt (after printing why and the usage) on any bad argument.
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
        else if (a == "--flyover") o.flyover = true;
        else if (a == "--capture-fades") o.captureFades = true;
        else if (a == "--watersheds") o.watersheds = true;
        else if (a == "--flyover-descent") o.flyover = o.descent = true;
        else if (a == "--flyover-fast") o.flyover = o.descent = o.fastFlyover = true;
        else if (a == "--street-benchmark") o.streetBenchmark = true;
        else if (a == "--play") o.play = true;
        else if (a == "--lineup") o.lineup = true;
        else if (a == "--no-menu") o.noMenu = true;
        else if (a == "--seed" || a == "--view" || a == "--shot" || a == "--act" || a == "--map" ||
                 a == "--showcase" || a == "--frames" || a == "--region" || a == "--off" || a == "--mission" || a == "--time") {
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
            else if (a == "--time") ok = number(v, o.time);
            else if (a == "--view") o.view = v;
            else if (a == "--shot") o.shot = v;
            else if (a == "--map") o.map = v;
            else if (a == "--act") {
                o.act = v;
                ok = o.act == "run" || o.act == "aim" || o.act == "drive" || o.act == "shoot" ||
                     o.act == "knock" || o.act == "enter" || o.act == "watch" || o.act == "talk" || o.act == "map" ||
                     o.act == "roadside" || o.act == "cockpit" || o.act == "side" || o.act == "fly" || o.act == "train" ||  // drive, seen from cameras 5, 6, 8
                     o.act == "boat" || o.act == "eyes" || o.act == "fly-cockpit" || o.act == "tickets" || o.act == "travel" ||
                     o.act == "knife" || o.act == "knife-third";
            } else if (const std::optional<unsigned> off = parseDebugOff(v)) o.debugOff = *off;
            else ok = false;
            if (!ok) return bad("bad value for", argv[i - 1]);
        } else {
            return bad("unknown flag", argv[i]);
        }
    }
    if (o.showcase != town::Showcase::None &&
        (o.shot.empty() || !o.map.empty() || o.play || !o.act.empty() || o.flyover || o.lineup ||
         o.streetBenchmark || o.frames >= 0 || o.region || o.mission >= 0))
        return bad("requires a standalone --shot", "--showcase");
    if (o.watersheds && o.map.empty()) return bad("requires --map", "--watersheds");
    if (o.captureFades && (!o.flyover || o.shot.empty()))
        return bad("requires a flyover and --shot", "--capture-fades");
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
