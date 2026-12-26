#pragma once

#include "gen/interior.hpp"

#include <algorithm>

namespace gen {

// Keep the hall on the room side of the stair wall, even when the facade's
// door bay is off centre. Both landings must connect on intermediate floors.
struct HouseAccess {
    float x;
    std::optional<Footprint> front, rear;

    HouseAccess(const InteriorPlan& p, Footprint b, int floor) {
        x=b.size().x>6.f ? std::clamp(p.door.x,b.min.x+2.55f,b.max.x-2.55f) : b.centre().x;
        if (!p.stairs) return;
        const auto& s=*p.stairs;
        const bool left=s.centre().x<b.centre().x;
        x=left ? std::max(x,s.max.x+.84f) : std::min(x,s.min.x-.84f);
        const float lo=std::min(s.min.x,x-.49f), hi=std::max(s.max.x,x+.49f);
        const bool up=floor+1<int(p.floors.size()), down=floor>0;
        if (!p.switchback && (p.reverse ? up : down))
            front=Footprint{{lo,s.max.y},{hi,s.max.y+1.16f}};
        if (p.switchback || (p.reverse ? down : up))
            rear=Footprint{{lo,s.min.y-1.16f},{hi,s.min.y}};
    }
};

} // namespace gen
