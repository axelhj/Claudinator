#pragma once

#include "grid.hpp"

#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

namespace town {
class Plan;

struct Waterfront {
    struct Station {
        glm::dvec2 at, outward;
        glm::dvec2 edge(double offset) const { return at + outward * offset; }
    };
    struct Entrance {
        unsigned station;
        glm::dvec2 end;
        bool sidewalk;
    };
    enum class Use { Counter, Pavilion, Terrace, Lookout };
    struct Bay { unsigned station; Use use; };

    unsigned pond;
    float height;
    double width;
    std::vector<Station> ring;
    std::vector<Entrance> entrances;
    std::vector<Bay> bays;
    bool clearOfGates(glm::dvec2 p,double radius) const;
};

// One survey for rendering, collision, ground cover and pedestrian routes.
// Cell entries include the approaches even if the pond is several cells away.
class Waterfronts {
    struct Record;
    std::vector<std::shared_ptr<Record>> sites_;
    std::unordered_map<std::uint64_t,std::vector<unsigned>> index_;
public:
    void survey(const Plan& plan);
    unsigned size() const { return unsigned(sites_.size()); }
    const Waterfront* find(const Plan& plan,unsigned id) const;
    std::span<const unsigned> in(grid::CellCoord cell) const {
        const auto it=index_.find(grid::key(cell));
        if (it==index_.end()) return {};
        return it->second;
    }
};
}
