#pragma once
#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "gen/car.hpp"

namespace gen {

// Project the gate out across the sidewalk and the kerb lane. Use the same
// visible instance list that supplies parked cars and prop collision shapes.
class Driveways {
    struct Mouth { glm::vec2 at, front; float halfWidth; };
    std::vector<Mouth> lanes;

    void add(glm::vec2 at, glm::vec2 front, float width) {
        const auto d=glm::abs(at-float(grid::kCellSize)*.5f);
        if (std::max(d.x,d.y)<float(grid::kCellSize)*.5f+width+54.f)
            lanes.push_back({at,front,width});
    }
public:
    Driveways(const town::Plan& plan, grid::CellCoord cell, const std::vector<Placement>& nearby) {
        for (const auto& b : nearby) {
            if (b.drive.width>0) add(b.centre+b.drive.at(1),b.drive.front,b.drive.mouth);
            if (b.walk.truck && b.walk.verge>0)
                add(b.centre+b.walk.at(1),b.walk.front,b.walk.mouth);
        }
        const auto o=grid::cellOrigin(cell);
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const auto view=plan.plotsAt({cell.x+x,cell.z+z});
            for (const auto& ref : view.plots) {
                const auto& p=*ref.plot;
                if (p.parking!=town::ParkingUse::None)
                    add(glm::vec2(p.centre-o+p.front*(.5*p.size.y)),p.front,3.85f);
            }
        }
    }

    bool blocked(glm::vec2 p, float room) const {
        for (const auto& lane : lanes) {
            const auto delta=p-lane.at;
            const float depth=glm::dot(delta,lane.front);
            if (depth < -.7f || depth>10.f) continue;
            const glm::vec2 right(lane.front.y,-lane.front.x);
            if (std::abs(glm::dot(delta,right))<lane.halfWidth+room) return true;
        }
        return false;
    }

    void clear(std::vector<Plant>& objects) const {
        if (lanes.empty()) return;
        std::erase_if(objects,[&](const Plant& p) {
            return blocked({p.pos.x,p.pos.z},isCar(p.model) ? carHalfExtents(p.model).z : .55f);
        });
    }
};
} // namespace gen
