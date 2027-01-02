#pragma once

#include "province_survey.hpp"
#include <optional>
#include <string_view>

namespace town {

// The normal launch and the generator regression tests share the same
// selection of a starting area. Named survey views need the wider window.
inline RegionFrame startRegion(std::uint64_t seed,unsigned id=0,
                               std::optional<province::Key> requested={},
                               bool reference=false,std::string_view view="default") {
    const auto frame=planet(seed)[id];
    if (reference) return frame;
    if (requested) return province::window(frame,*requested);
    return (view=="default" || view.starts_with("horse-")) ? province::startingArea(frame) : province::startingWindow(frame);
}

}
