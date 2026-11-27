// The app's command line (main.cpp lists the flags).
#pragma once

#include "renderer.hpp"
#include "views.hpp"

#include <cstdlib>
#include <cstring>
#include <string>

struct Options {
    unsigned long seed = 42;
    std::string view = "default";
    std::string shot, map;  // empty = interactive / no island map
    std::string act;        // with --play: run, aim, drive, shoot, knock, watch (for shots)
    long frames = -1;  // -1 = run until closed
    bool lodTint = false, flyover = false, play = false, lineup = false, noMenu = false;
    std::string building;  // showcase type, empty = none
    unsigned long bseed = 1;
    int blod = 0;
    unsigned debugOff = 0;  // Renderer::DebugOff bits
    // The start menu shows unless turned off or the run is scripted.
    bool menu() const { return !noMenu && shot.empty() && !flyover && frames < 0; }
};

inline unsigned parseDebugOff(const std::string& list) {
    unsigned mask = 0;
    if (list.find("shadows") != std::string::npos) mask |= Renderer::kNoShadows;
    if (list.find("mullions") != std::string::npos) mask |= Renderer::kNoMullions;
    if (list.find("interior") != std::string::npos) mask |= Renderer::kNoInterior;
    if (list.find("painted") != std::string::npos) mask |= Renderer::kNoPainted;
    return mask;
}

inline Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool hasValue = i + 1 < argc;
        if (!std::strcmp(a, "--lod-tint")) o.lodTint = true;
        else if (!std::strcmp(a, "--flyover")) o.flyover = true;
        else if (!std::strcmp(a, "--play")) o.play = true;
        else if (!std::strcmp(a, "--lineup")) o.lineup = true;
        else if (!std::strcmp(a, "--no-menu")) o.noMenu = true;
        else if (!hasValue) break;
        else if (!std::strcmp(a, "--seed")) o.seed = std::strtoul(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--view")) o.view = argv[++i];
        else if (!std::strcmp(a, "--shot")) o.shot = argv[++i];
        else if (!std::strcmp(a, "--act")) o.act = argv[++i];
        else if (!std::strcmp(a, "--map")) o.map = argv[++i];
        else if (!std::strcmp(a, "--frames")) o.frames = std::strtol(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--building")) o.building = argv[++i];
        else if (!std::strcmp(a, "--bseed")) o.bseed = std::strtoul(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--off")) o.debugOff = parseDebugOff(argv[++i]);
        else if (!std::strcmp(a, "--blod")) o.blod = int(std::strtol(argv[++i], nullptr, 10));
    }
    return o;
}

inline const views::View* findView(const std::string& name) {
    for (const views::View& v : views::kViews)
        if (name == v.name) return &v;
    return nullptr;
}
