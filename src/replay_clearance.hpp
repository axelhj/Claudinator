#pragma once

#include "gen/cell.hpp"
#include "gen/ruins.hpp"
#include "replay_follow.hpp"
#include "replay_room.hpp"
#include "world.hpp"

#include <algorithm>
#include <deque>
#include <vector>

namespace replay {

// Clip the camera arm in a local frame. The live physics world may
// already be kilometres away from this frame of a drive or flight.
inline double beforeBox(const gen::ColliderBox& box,glm::dvec3 from,glm::dvec3 ray,double limit) {
    const glm::dvec3 front(box.forward.x,0.,box.forward.y);
    const glm::dmat3 basis(glm::dvec3(front.z,0.,-front.x),glm::dvec3(0.,1.,0.),front);
    const auto at=(from-glm::dvec3(box.centre))*basis;
    const auto v=ray*basis;
    double near=0.,far=limit;
    for (int i=0;i<3;++i) {
        const double half=double(box.half[i])+.18;
        if (std::abs(v[i])<1.e-7) {
            if (std::abs(at[i])>half) return limit;
        } else {
            const auto lo=(-at[i]-half)/v[i],hi=(half-at[i])/v[i];
            near=std::max(near,std::min(lo,hi));
            far=std::min(far,std::max(lo,hi));
            if (near>=far) return limit;
        }
    }
    return near>.001 ? near : limit;
}

class Clearance {
    struct Buildings {
        grid::CellCoord cell;
        fire::Snapshot state;
        std::vector<gen::ColliderBox> boxes;
    };
    std::deque<Buildings> cells_;
    std::shared_ptr<const gen::InteriorPlan> room_;
    gen::CellColliders shell_;
    int floor_=-1;

    const auto& boxes(const World& world,grid::CellCoord cell) {
        const auto state=world.damage(cell);
        for (const auto& entry:cells_)
            if (entry.cell==cell && entry.state==state) return entry.boxes;
        if (cells_.size()>=16) cells_.pop_front();
        auto& next=cells_.emplace_back(Buildings{cell,state,{}});
        for (const auto& p:gen::planCell(world.plan(),cell)) {
            const auto* damage=state ? state->find(p.seed) : nullptr;
            if (damage && gen::useRemains(p,*damage)) continue;
            const auto solid=gen::buildingBoxes(p);
            next.boxes.insert(next.boxes.end(),solid.begin(),solid.end());
        }
        return next.boxes;
    }

public:
    glm::dvec3 clip(const World& world,Subject subject,const Room& room,
                    glm::dvec3 target,glm::dvec3 eye) {
        const auto& ground=world.island();
        const glm::dvec2 at(eye.x,eye.z);
        const bool indoors=subject.inside && bool(room.plan);
        if (!indoors) {
            const double level=std::max(ground.ground(at),ground.inlandWaterLevel(at).value_or(0.));
            eye.y=std::max(eye.y,level+.42);
        }
        const auto ray=eye-target;
        double limit=1.;
        const auto sweep=[&](grid::CellCoord c,const auto& obstacles) {
            const auto origin=grid::cellOrigin(c);
            const auto base=target-glm::dvec3(origin.x,0.,origin.y);
            for (const auto& box:obstacles) limit=beforeBox(box,base,ray,limit);
        };
        if (indoors) {
            if (room.plan!=room_ || room.floor!=floor_) {
                room_=room.plan;
                floor_=room.floor;
                shell_=gen::interiorCollision(*room_,floor_);
            }
            sweep(shell_.cell,shell_.boxes);
        } else if (glm::length(ray)<175.) {
            const auto lo=grid::cellAt(std::min(eye.x,target.x)-52.,std::min(eye.z,target.z)-52.);
            const auto hi=grid::cellAt(std::max(eye.x,target.x)+52.,std::max(eye.z,target.z)+52.);
            for (int x=lo.x;x<=hi.x;++x) for (int z=lo.z;z<=hi.z;++z) {
                const grid::CellCoord c{x,z};
                if (world.plan().bounds().contains(c)) sweep(c,boxes(world,c));
            }
        }
        return target+ray*limit;
    }
};

}
