#pragma once

#include "fire.hpp"
#include "play_cell.hpp"

#include <optional>
#include <unordered_map>

namespace weapons {

class AirBuildings {
public:
    static constexpr double margin=96.;
    explicit AirBuildings(const town::Plan& plan) : plan_(plan) {}

    struct Hit {
        grid::CellCoord cell;
        gen::Placement building;
        glm::dvec3 point;
    };
    using Owners=std::unordered_map<std::uint64_t,PlayCell>;
    std::optional<Hit> trace(glm::dvec3 start,glm::dvec3 end,const Owners& owners,const fire::Scene& fires);

private:
    struct Plot {
        gen::Placement building;
        glm::vec2 reach;
        std::vector<gen::ColliderBox> boxes{};
    };
    struct Block {
        std::uint64_t used=0;
        std::vector<Plot> plots;
    };
    Block& block(grid::CellCoord cell);
    const town::Plan& plan_;
    std::uint64_t clock_=0;
    std::unordered_map<std::uint64_t,Block> cache_;
};

inline bool breachCladding(fire::Scene& fires,grid::CellCoord cell,const gen::Placement& p,glm::dvec3 hit) {
    if (!fire::ignite(p,cell,hit,0.,false).view.steel) return false;
    fires.light(p,cell,hit,true,1.8f);
    return true;
}

}
