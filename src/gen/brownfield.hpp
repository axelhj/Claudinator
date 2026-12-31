#pragma once

#include "gen/historic_paving.hpp"
#include "gen/terrain_drape.hpp"
#include "gen/placement.hpp"
#include "layout.hpp"
#include "plan.hpp"

#include <span>

namespace gen::brownfield {

using Point=glm::dvec2;

// Never take a forecourt, parking area, rail reserve or open park.
// Fences in the yard pass already surround vacant industrial plots.
inline bool vacant(const town::PlotRef& ref,std::span<const Placement> sites) {
    const auto& p=*ref.plot;
    return ref.index< -1 && p.zone==grid::Zone::Industrial && !p.flex && !p.civic && !p.park &&
        !p.square && !p.news && p.parking==town::ParkingUse::None && p.site==town::PublicSite::None &&
        p.size.x>=15. && p.size.y>=20. && (ref.hood->density<.6f || p.seed%3) &&
        std::none_of(sites.begin(),sites.end(),[&](const Placement& b){return b.plot==ref.index;});
}

// A broken loading apron, gravel and dusty wheel tracks. All finishes
// follow the collision terrain exactly. Allow weeds to reclaim cracks.
inline void draw(std::vector<Vertex>& out,const TerrainSurface& ground,Point origin,
                 const town::Plot& p,int lod) {
    if (lod>1) return;
    const auto seed=rng::hash(p.seed,0xF061F);
    const auto o=p.centre-origin,right=p.right();
    const auto start=out.size();
    const double x=std::min(p.size.x*.43,24.),z=std::min(p.size.y*.422,28.);
    const auto patch=[&](const std::vector<Point>& points,Surface s,double lift) {
        std::vector<Point> local;
        for (auto v:points) local.push_back(o+right*v.x+p.front*v.y);
        drape::polygon(out,ground,local,(lod ? .071 : .02)+lift,[&](Point q,double y,glm::vec3 normal) {
            const Point v=q-o;
            const auto t=Point(glm::dot(v,right),glm::dot(v,p.front));
            const auto tint=float(.83+.17*std::cos(.29*t.x-.2*t.y));
            return Vertex{{float(q.x),float(y),float(q.y)},normal,glm::vec2(t),s.tint*tint,
                          unsigned(s.material),0};
        });
    };
    constexpr Surface soil{Material::DirtTrack,{.81f,.81f,.74f}};
    constexpr Surface gravel{Material::Concrete,{.58f,.538f,.483f}};
    constexpr Surface rut{Material::DirtTrack,{.51f,.48f,.44f}};
    patch({{-x,-.6*z},{-.73*x,-z},{.9*x,-z},{x,.4*z},{.61*x,z},{-.89*x,.78*z}},soil,0.);
    const double side=(seed&1) ? 1. : -1.;
    if (seed%4) {
        const double a=.16*z,b=-.84*z;
        patch({{-.81*x,b},{-.8*x,a},{.28*x,a},{.81*x,a-.22*z},{.81*x,b}},gravel,.014);
        if (!lod) for (int i=0;i<5;++i) {
            if (rng::hash(seed,i)%5<2) continue;
            const double l=-.78*x+.31*x*i,r=l+.295*x;
            const double stop=a-.2-.28*z*double(i>2);
            patch({{l,b+.24},{l,stop},{r-.17*x,stop},{r,stop-.83},{r,b+.24}},
                  {Material::Concrete,{.81f,.765f,.69f}},.025);
        }
    }
    if (!lod) for (double offset:{-1.,1.}) {
        const auto track=[&](double v,double width){return Point(offset+side*v*std::min(1.,.72*x/(.26*z))+width,.39*z-v);};
        patch({track(0.,-.25),track(0.,.25),track(.26*z,.21),track(.26*z,-.21)},rut,.011);
        const double gate=.5*p.size.y-.41;
        patch({{offset-.24,gate},{offset+.24,gate},track(0.,.25),track(0.,-.25)},rut,.011);
    }
    stone::HistoricPaving::finish(out,start);
}

}
