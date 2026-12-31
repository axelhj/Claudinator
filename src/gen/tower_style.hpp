#pragma once

#include "gen/building.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cstdint>

namespace gen::towers {

enum class Style : std::uint8_t { Classic, Deco, Sail, Arcade, Truss, Pagoda, Lantern, Twins };

inline Style style(std::uint64_t seed,Footprint box) {
    const auto size=box.size();
    if (std::min(size.x,size.y)<16.f) return Style::Classic;
    const auto index=rng::hash(seed,0x71A9E)%10;
    return index<7 ? Style(1+index) : Style::Classic;
}

inline Style style(const HighRiseParams& p) { return style(p.seed,p.box); }

}
