#pragma once

#include "gen/armoury.hpp"
#include "weapons.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <array>

namespace weapons::shop {

inline constexpr std::array stock{
    Id::Pistol,Id::HeavyPistol,Id::Compact,Id::Machine,Id::Pump,
    Id::Auto,Id::Rocket,Id::Flame,Id::Rotary
};

inline constexpr int count=int(stock.size());

// Three bays. A local +Z axis on the wall points into the brick,
// while the guns' long axes follow the face of the rack.
inline void display(std::vector<Draw>& draws,const gen::armoury::Site& s,glm::dvec2 origin) {
    const auto turn=std::atan2(s.front.x,s.front.y)-1.57079633f;
    const auto pose=glm::rotate(glm::mat4(1),turn,glm::vec3(0,1,0));
    for (int i=0;i<count;++i) {
        const auto id=stock[i];
        const float h=2.024f-.394f*(i%3);
        const float grip=id==Id::Rotary || id==Id::Flame ? .44f : i<3 ? .07f : .155f;
        const auto at=s.world({2.32f*(1-i/3)-grip,h,4.466f},origin);
        draws.push_back({id,at,pose});
    }
}

// One small fraction of a cell around the stairs. During regular play
// use the active physics cell, without any procedural queries per frame.
inline void shelves(std::vector<Draw>& out,const std::vector<gen::Placement>& buildings,
                    grid::CellCoord cell,glm::dvec3 eye) {
    const auto origin=grid::cellOrigin(cell);
    for (const auto& p:buildings) {
        if (!gen::armoury::fits(p)) continue;
        const auto s=gen::armoury::locate(p);
        const auto q=s.local(eye,origin);
        if (q.y>8.f || q.y<-.3f || std::abs(q.x)>12.f || q.z< -9.f || q.z>7.f) continue;
        display(out,s,origin);
    }
}

}
