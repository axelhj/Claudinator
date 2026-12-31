#pragma once

#include "province_survey.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

namespace town::province {

// Keep seeds and seam positions independent of the order in which the map
// and player visit a continent. Group the existing tiles in 1,310 km regions.
inline constexpr int regionSide=5;
inline Key regionOf(Key tile) {
    return {grid::floorDiv(tile.x+regionSide/2,regionSide),grid::floorDiv(tile.y+regionSide/2,regionSide)};
}

class Plains;
class Continent {
public:
    struct Entry {
        Sketch area;
        std::vector<Airfield> fields;
        void append(std::vector<Sketch>& areas,std::vector<Airfield>& airports) const {
            auto& local=areas.emplace_back(area);
            for (auto& i:local.airfields) i+=int(airports.size());
            airports.insert(airports.end(),fields.begin(),fields.end());
        }
    };
    using Ref=std::shared_ptr<const Entry>;
    static constexpr int radius=int(.5*kChartSpan/span),side=2*radius+1;
    explicit Continent(RegionFrame frame);
    bool matches(const RegionFrame& frame) const {
        return frame.id==frame_.id && frame.terrainSeed==frame_.terrainSeed &&
               frame.worldSeed==frame_.worldSeed && frame.population==frame_.population;
    }
    Ref lookup(Key key) const {
        if (!valid(key)) return {};
        std::lock_guard guard(mutex_);
        return data_[index(key)];
    }
    const Plains& plains() const { return *plains_; }
    int surveyed() const { return count_.load(std::memory_order_relaxed); }

private:
    static bool valid(Key key) {
        return key.x>=-radius && key.x<=radius && key.y>=-radius && key.y<=radius;
    }
    static int index(Key key) { return key.x+radius+(key.y+radius)*side; }
    RegionFrame frame_;
    const std::shared_ptr<const Plains> plains_;
    mutable std::mutex mutex_;
    std::array<Ref,side*side> data_{};
    std::atomic_int count_{0};
    std::jthread worker_;
};

}
