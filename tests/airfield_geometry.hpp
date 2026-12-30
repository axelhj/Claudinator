#pragma once

#include "gen/airfield.hpp"
#include "gen/airfield_entry.hpp"
#include <doctest.h>

// The ticket hall now has solid glazing, walls, seating and check-in islands.
// Verify the physical placement of each part belonging to this cell, even
// when the building's centre is on the other side of a streaming boundary.
inline std::size_t airportFixtureColliders(const town::Plan& plan,const town::Airfield& field,
                                     grid::CellCoord cell,const std::vector<gen::ColliderBox>& boxes) {
    std::size_t count=0;
    const auto solidPart=[&](Surface,glm::vec3 local,glm::vec3 half,bool solid) {
        const auto world=field.at(local.x,local.z);
        if (!solid || grid::cellAt(world.x,world.y)!=cell) return;
        ++count;
        const auto offset=world-grid::cellOrigin(cell);
        const glm::vec3 centre{offset.x,field.height+gen::kApronLift+local.y,offset.y};
        CHECK(std::count_if(boxes.begin(),boxes.end(),[&](const auto& b) {
            return glm::length(b.centre-centre)<.001f && glm::length(b.half-half)<.001f &&
                   glm::length(b.forward-glm::vec2(field.side))<.001f;
        })==1);
    };
    gen::airside::pylons(field,[&](glm::vec3 at,glm::vec3 half) {
        solidPart({},at,half,true);
    });
    if (town::largeAirport(field) || town::travel::fallbackKiosk(plan,field))
        gen::terminal::hall(field,0,solidPart);
    return count;
}
