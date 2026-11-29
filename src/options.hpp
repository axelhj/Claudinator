// The app's command line. Unknown flags, missing or bad values and unknown --off / --act
// items print the usage (kUsage) and exit 1, so a typo never runs a wrong shot.
//   --seed N       world seed
//   --view NAME    start at a named camera pose (see views.hpp)
//   --shot PATH    wait until streaming is idle, save PATH as PNG (no overlay), exit
//   --frames N     quit after N frames (for automated checks)
//   --map PATH     write the seed's town plan map (town::debugMap, 1024 px, 16 km) as PNG, and
//                  the whole world's beside it (PATH-world.png), and exit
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
//                  --act talk stands 2 s (a mission giver close by starts talking),
//                  --act fly boards the plane at hand, full throttle, up, shot at 30 s,
//                  --act train keeps the view's camera until a train stands at the platforms,
//                  boards it and shoots 25 s into the ride,
//                  the camera kept at the view
//   --mission N    with --play: start mission N, the player 12 m short of its first point
//   --time S       start S seconds into the day (420-540 is night; shots keep the time)
//   --no-menu      no start menu (shots, --flyover and --frames never show it)
//   --help         print the flag list and exit
#pragma once

#include "renderer.hpp"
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
    std::string view = "default";
    std::string shot, map;  // empty = interactive / no island map
    std::string act;        // with --play: run, aim, drive, shoot, knock, watch, talk (for shots)
    long frames = -1;  // -1 = run until closed
    bool lodTint = false, flyover = false, play = false, lineup = false, noMenu = false;
    bool help = false;     // --help: usage printed, nothing to run
    std::string building;  // showcase type, empty = none
    std::uint32_t bseed = 1;
    int blod = 0;
    int mission = -1;  // --mission: start this run
    long time = 60;    // --time: seconds into the day at the start (daylight.hpp; night from 420)
    unsigned debugOff = 0;  // Renderer::DebugOff bits
    // The start menu shows unless turned off or the run is scripted.
    bool menu() const { return !noMenu && shot.empty() && !flyover && frames < 0; }
};

inline constexpr const char* kUsage =
    "usage: town [flags]\n"
    "  --seed N  --view NAME  --shot PATH  --frames N  --map PATH  --lod-tint\n"
    "  --off shadows,mullions,interior,painted  --building TYPE  --bseed N  --blod L\n"
    "  --flyover  --lineup  --play  --act run|aim|drive|shoot|knock|watch|talk|fly|train  --mission N  --time S  --no-menu  --help\n"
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
        else if (a == "--play") o.play = true;
        else if (a == "--lineup") o.lineup = true;
        else if (a == "--no-menu") o.noMenu = true;
        else if (a == "--seed" || a == "--view" || a == "--shot" || a == "--act" || a == "--map" ||
                 a == "--frames" || a == "--building" || a == "--bseed" || a == "--off" ||
                 a == "--blod" || a == "--mission" || a == "--time") {
            if (i + 1 >= argc) return bad("missing value for", argv[i]);
            const char* v = argv[++i];
            bool ok = true;
            if (a == "--seed") ok = number(v, o.seed);
            else if (a == "--bseed") ok = number(v, o.bseed);
            else if (a == "--frames") ok = number(v, o.frames);
            else if (a == "--blod") ok = number(v, o.blod);
            else if (a == "--mission") ok = number(v, o.mission);
            else if (a == "--time") ok = number(v, o.time);
            else if (a == "--view") o.view = v;
            else if (a == "--shot") o.shot = v;
            else if (a == "--map") o.map = v;
            else if (a == "--building") o.building = v;
            else if (a == "--act") {
                o.act = v;
                ok = o.act == "run" || o.act == "aim" || o.act == "drive" || o.act == "shoot" ||
                     o.act == "knock" || o.act == "watch" || o.act == "talk" || o.act == "map" ||
                     o.act == "roadside" || o.act == "cockpit" || o.act == "side" || o.act == "fly" || o.act == "train";  // drive, seen from cameras 5, 6, 8
            } else if (const std::optional<unsigned> off = parseDebugOff(v)) o.debugOff = *off;
            else ok = false;
            if (!ok) return bad("bad value for", argv[i - 1]);
        } else {
            return bad("unknown flag", argv[i]);
        }
    }
    return o;
}

inline const views::View* findView(const std::string& name) {
    for (const views::View& v : views::kViews)
        if (name == v.name) return &v;
    return nullptr;
}
