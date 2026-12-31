#pragma once

#include "gen/front_walk.hpp"
#include "gen/hillside.hpp"

namespace gen {

inline void portHouses(const town::Plan& plan,grid::CellCoord cell,std::vector<Placement>& out) {
    const auto origin=grid::cellOrigin(cell);
    for (const auto& h:plan.harbours()) {
        if (!h.iberian() || glm::distance(origin+grid::kCellSize*.5,h.at(0,-151))>350.) continue;
        const auto key=rng::hash(plan.seed(),0xC057,int(h.shore.x),int(h.shore.y));
        const auto row=[&](double u,double v,glm::dvec2 front,int count,double pitch,int id) {
            for (int i=0;i<count;++i) {
                town::Plot plot;
                plot.centre=h.at(u,v)+glm::dvec2(front.y,-front.x)*(pitch*(i-.5*(count-1)));
                if (grid::cellAt(plot.centre.x,plot.centre.y)!=cell) continue;
                plot.front=front;
                plot.verge=1.6f;
                plot.size={pitch-.48,16.};
                Placement p;
                p.type=BuildingType::Loft;
                p.seed=rng::hash(key,id,i);
                p.mediterranean=true;
                p.rowFloors=std::uint8_t(2+(p.seed%3));
                p.lot={-glm::vec2(plot.size)*.5f,glm::vec2(plot.size)*.5f};
                p.centre=glm::vec2(plot.centre-origin);
                p.forward=glm::vec2(front);
                p.footprint=footprintOf(p.model());
                if (!fitPad(plan.island(),origin,p,8.f)) continue;
                planWalk(p,plot,origin);
                out.push_back(p);
            }
        };
        row(-15,-152,h.along(),6,13.4,0);
        row(-39,-152,-h.along(),7,11.5,1);
        row(-69,-152,h.along(),6,13.3,2);
        row(99,-152,-h.along(),7,11.4,3);
        for (double u:{-31.,43.}) {
            row(u<0 ? -40. : u,-216,h.sea,5,11.6,u<0 ? 4 : 5);
            row(u,-88,-h.sea,4,11.6,u<0 ? 6 : 7);
        }
    }
}

}
