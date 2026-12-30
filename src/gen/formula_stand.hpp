#pragma once

#include "gen/airfield.hpp"
#include "gen/formula.hpp"
#include "rng.hpp"

namespace gen::formula {

// The outer apron edge has a clear run around the hangar. Leave over
// four metres between the closest tyre and the back wall for boarding.
inline glm::dvec2 standUV(const town::Airfield& field) {
    const auto h=hangarOf(field);
    return {h.u,h.back+5.25};
}
inline glm::dvec2 stand(const town::Airfield& field) {
    const auto p=standUV(field);
    return field.at(p.x,p.y);
}

inline Model livery(std::uint64_t seed,const town::Airfield& field) {
    constexpr Model colours[]{Model::FormulaRed,Model::FormulaGreen,Model::FormulaBlue};
    return colours[rng::hash(seed,0xF017,std::int64_t(field.centre.x),std::int64_t(field.centre.y))%3];
}

inline void park(std::vector<Plant>& cars,const town::Airfield& field,grid::CellCoord cell,std::uint64_t seed) {
    if (field.military) return;
    const auto site=stand(field);
    if (grid::cellAt(site.x,site.y)!=cell) return;
    const auto model=livery(seed,field);
    const glm::vec2 p(site-grid::cellOrigin(cell));
    cars.push_back({model,{p.x,float(field.height)+kApronLift,p.y},
                    float(std::atan2(-field.along.x,-field.along.y)),1.f,paint(model)});
}

inline void markings(const auto& c) {
    const auto p=standUV(c.a);
    const double u=p.x, v=p.y;
    for (double z:{v-1.6,v+1.6}) c.paint(u-3.15,u+3.15,z-.049,z+.049);
    c.paint(u+3.052,u+3.15,v-1.55,v+1.55);
    for (int i=0;i<10;++i) {
        const double x=u-4.1+(i%2)*.32;
        c.paint(x,x+.32,v-1.6+.32*i,v-1.28+.32*i);
    }
}

}
