#pragma once

#include "map_image.hpp"
#include "map_places.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <vector>

namespace town {

// The same immutable plan backs the minimap and map. Build one spatial
// index away from the render thread, then reuse it for both projections.
class MapIndex {
    static constexpr std::size_t batch=64;
    std::vector<RoadNet::Box> bounds_;
    std::vector<MapLine> highways_;
public:
    MapPlaces places;
    MapIndex()=default;
    explicit MapIndex(const Plan& plan):highways_(mapHighways(plan)),places(plan) {
        for (std::size_t i=0;i<highways_.size();i+=batch) {
            RoadNet::Box box;
            for (auto k=i;k<std::min(i+batch,highways_.size());++k) {
                box.lo=glm::min(box.lo,glm::min(highways_[k].a,highways_[k].b));
                box.hi=glm::max(box.hi,glm::max(highways_[k].a,highways_[k].b));
            }
            bounds_.push_back(box);
        }
    }

    template<class Emit>
    void visit(glm::dvec2 lo,glm::dvec2 hi,Emit emit) const {
        for (std::size_t i=0;i<bounds_.size();++i) {
            const auto& box=bounds_[i];
            if (glm::any(glm::greaterThan(box.lo,hi)) || glm::any(glm::lessThan(box.hi,lo))) continue;
            for (auto k=i*batch;k<std::min((i+1)*batch,highways_.size());++k) emit(highways_[k]);
        }
    }
};

class PendingMapIndex {
    MapIndex index_;
    std::future<MapIndex> future_;
public:
    explicit PendingMapIndex(const Plan& plan):future_(std::async(std::launch::async,
        [source=&plan]{ return MapIndex(*source); })) {}
    bool ready() const { return !future_.valid(); }
    bool idle() const { return ready() || future_.wait_for(std::chrono::seconds(0))==std::future_status::ready; }
    MapIndex& poll() {
        if (!ready() && idle()) index_=future_.get();
        return index_;
    }
};

}
