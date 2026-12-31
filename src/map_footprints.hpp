#pragma once

#include "gen/cell.hpp"
#include "plan.hpp"

namespace town {

// The two closest raster levels resolve roofs within their lots. Reuse
// actual placed buildings, including rotated and joined homes, without
// loading a render cell or instantiating physics.
struct MapFootprint {
    using Point=glm::dvec2;
    Point centre,right,front,half;
    glm::dvec3 roof;

    MapFootprint(const gen::Placement& p,grid::CellCoord cell) {
        const auto bounds=p.grounds();
        const Point mid(bounds.centre());
        half=Point(bounds.size())*.5;
        front=Point(p.forward);
        right={front.y,-front.x};
        centre=grid::cellOrigin(cell)+Point(p.centre)+right*mid.x+front*mid.y;
        using Type=gen::BuildingType;
        const bool tower=p.type==Type::Office || p.type==Type::HighRise;
        const bool industrial=p.type==Type::Warehouse || p.type==Type::Shed;
        roof=tower ? glm::dvec3(.62,.67,.71) : industrial ? glm::dvec3(.56,.60,.63) : glm::dvec3(.77,.71,.64);
    }

    double edge(Point p) const {
        const auto q=p-centre;
        return std::max(std::abs(glm::dot(q,right))-half.x,std::abs(glm::dot(q,front))-half.y);
    }
};

template<class Blend>
inline void mapFootprints(const Plan& plan,int size,double pitch,glm::dvec2 origin,Blend blend) {
    const double extent=size*pitch*.5;
    const auto lo=origin-extent,hi=origin+extent;
    const auto a=grid::cellAt(lo.x-96.,lo.y-96.),b=grid::cellAt(hi.x+96.,hi.y+96.);
    std::vector<MapFootprint> buildings;
    for (int z=a.z;z<=b.z;++z) for (int x=a.x;x<=b.x;++x) {
        const grid::CellCoord cell{x,z};
        if (!plan.bounds().contains(cell)) continue;
        for (const auto& p:gen::planCell(plan,cell)) {
            MapFootprint box(p,cell);
            if (glm::distance(box.centre,glm::clamp(box.centre,lo,hi))>glm::length(box.half)+3.) continue;
            buildings.push_back(box);
        }
    }
    const auto pixel=[&](glm::dvec2 p){return glm::ivec2(glm::clamp((p-lo)/pitch,0.,double(size)));};
    for (bool shadow:{true,false}) for (const auto& box:buildings) {
        const double radius=glm::length(box.half)+3.;
        const auto first=pixel(box.centre-radius),last=pixel(box.centre+radius+pitch);
        for (int y=first.y;y<last.y;++y) for (int x=first.x;x<last.x;++x) {
            const auto at=lo+(glm::dvec2(x,y)+.5)*pitch;
            const double d=box.edge(shadow ? at-glm::dvec2(.8,1.3) : at);
            const double mask=1.-glm::smoothstep(-.5*pitch,.5*pitch,d);
            if (mask<=0.) continue;
            if (shadow) blend(x,y,{.15,.18,.23},.44*mask);
            else {
                const double rim=glm::smoothstep(-1.3*pitch,-.25*pitch,d);
                blend(x,y,glm::mix(box.roof,glm::dvec3(.29,.32,.35),rim),mask);
            }
        }
    }
}

}
