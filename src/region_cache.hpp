#pragma once

#include "regions.hpp"

#include <memory>

class WorldContent;
std::shared_ptr<const WorldContent> generateRegion(const town::RegionFrame&);

// Owned by one game launcher, whose loading jobs run sequentially. Keep
// only the current and previous immutable layouts. Each trip constructs
// fresh streaming workers, damage history, collision and gameplay state.
class RegionCache {
    struct Entry {
        town::RegionFrame frame{};
        std::shared_ptr<const WorldContent> layout;
        bool matches(const town::RegionFrame& f) const {
            return layout && frame.id==f.id && frame.worldSeed==f.worldSeed &&
                   frame.terrainSeed==f.terrainSeed && frame.population==f.population &&
                   frame.origin==f.origin && frame.bounds.halfCells==f.bounds.halfCells;
        }
    };
    Entry current_,previous_;
public:
    using Loader=decltype(&generateRegion);
    std::shared_ptr<const WorldContent> get(const town::RegionFrame& frame, Loader load=generateRegion) {
        if (previous_.matches(frame)) std::swap(current_,previous_);
        if (!current_.matches(frame)) {
            previous_=std::move(current_);
            current_={frame,load(frame)};
        }
        return current_.layout;
    }
};
