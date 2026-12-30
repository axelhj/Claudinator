#pragma once
#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "gen/rural.hpp"
#include "gen/parcel_ground.hpp"
#include "gen/mews.hpp"
#include "gen/car.hpp"
#include <algorithm>

namespace gen {

inline std::vector<Placement> buildingsAround(const town::Plan& plan, grid::CellCoord cell) {
    std::vector<Placement> out;
    const glm::dvec2 origin = grid::cellOrigin(cell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const grid::CellCoord n{cell.x + dx, cell.z + dz};
            const glm::vec2 shift(grid::cellOrigin(n) - origin);
            for (Placement p : planCell(plan, n)) {
                p.centre += shift;
                out.push_back(p);
            }
        }
    return out;
}

class Driveways {
    struct Mouth {
        glm::vec2 at, front;
        float halfWidth;
        float length, innerWidth, reach;
    };
    std::vector<Mouth> lanes;
    std::vector<FarmLane> farm;
    std::vector<mews::Path> passages;

    void add(glm::vec2 at, glm::vec2 front, float width, float length = 0,
             float innerWidth = 0, float reach = 10.f) {
        const auto d=glm::abs(at-float(grid::kCellSize)*.5f);
        if (std::max(d.x,d.y)<float(grid::kCellSize)*.5f+width+54.f)
            lanes.push_back({at,front,width,length,innerWidth,reach});
    }
public:
    Driveways(const town::Plan& plan, grid::CellCoord cell, const std::vector<Placement>& nearby)
        : farm(farmLanesNear(plan,cell,nearby)), passages(mews::paths(nearby)) {
        for (const auto& b : nearby) {
            // A pair of shops has two public entrances to the service lane.
            // Protect these on both sides of the cell boundary, including the
            // kerb where a lamp, post box or parked car could choke the turn.
            if (b.outline.shape==town::Profile::StreetWing) {
                const auto centre=b.centre+b.forward*(b.lot.max.y-.95f);
                const auto side=glm::vec2(b.forward.y,-b.forward.x)*
                    (b.lot.max.x+parcel::kSidePassage-parcel::kGateInset);
                for (float sign:{-1.f,1.f})
                    add(centre+side*sign,b.forward,.92f,0,0,b.walk.verge+5.f);
            }
            // Preserve a sightline from the verandah down the path to the lake.
            if (b.cottage) add(b.centre+b.forward*b.walk.gate.y,b.forward,4.f,b.walk.gate.y+5.f,5.6f);
            if (b.facility != Facility::None && b.walk.width>0)
                add(b.centre+b.walk.at(1),b.walk.front,b.walk.mouth,b.walk.gate.y-b.walk.start.y+1.f,b.walk.width);
            const auto& d = b.drive;
            if (d.width>0 && !b.worksParking()) add(b.centre+d.at(1), d.front, d.mouth, d.gate.y-d.start.y,
                               std::max(d.mouth,d.width+std::abs(d.start.x-d.gate.x)));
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

    bool blocked(glm::vec2 p, float room, bool vehicle = false, float spread = 0.f) const {
        for (const auto& path:passages) if (path.covers(p,std::max(room,spread))) return true;
        if (!vehicle) for (const auto& lane : farm)
            if (lane.covers(p,std::max(room,spread))) return true;
        for (const auto& lane : lanes) {
            const auto delta=p-lane.at;
            const float depth=glm::dot(delta,lane.front);
            // The resident car belongs inside the gate. Keep other objects
            // out all the way back to its bay, including in adjacent cells.
            const bool inside = !vehicle && lane.length > 0 && depth < 0;
            if (depth < (inside ? -lane.length-room : -.7f) || depth>lane.reach) continue;
            const glm::vec2 right(lane.front.y,-lane.front.x);
            const float width = inside ? lane.innerWidth : lane.halfWidth;
            if (std::abs(glm::dot(delta,right))<width+room) return true;
        }
        return false;
    }

    void clear(std::vector<Plant>& objects, std::size_t first = 0) const {
        if (lanes.empty() && farm.empty() && passages.empty()) return;
        objects.erase(std::remove_if(objects.begin()+first,objects.end(),[&](const Plant& p) {
            const bool vehicle = isCar(p.model);
            const float room = vehicle ? carHalfExtents(p.model).z :
                               p.model == Model::Timber ? 1.8f : p.model == Model::Bench ? 1.1f : .65f;
            // Rural scrub and low saplings can cover the whole track
            // even with their trunks well outside the travelled strip.
            float spread = 0.f;
            if (!farm.empty() || !passages.empty()) {
                if (shrub(p.model)) spread = 1.7f * p.scale;
                if (hasImpostor(p.model)) spread = std::min(3.f,crownRadius(p.model)*p.scale);
            }
            return blocked({p.pos.x,p.pos.z},room,vehicle,spread);
        }),objects.end());
    }
};
}
