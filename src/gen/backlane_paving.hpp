#pragma once

#include "gen/backlane.hpp"
#include "gen/drain_grate.hpp"
#include "gen/historic_paving.hpp"
#include "gen/terrain_drape.hpp"

namespace gen::backlane {

// Each neighbouring cell drapes the same four corners over its own
// terrain triangles. Distances in the masonry stay anchored to the
// lane, including the two halves of a grate split by a cell boundary.
inline void pave(std::vector<Vertex>& out,const TerrainSurface& ground,Point origin,
                 const Gap& lane,std::uint64_t seed,int lod) {
    if (lod>1) return;
    const auto midpoint=lane.at(0.,.5);
    const auto axis=glm::normalize(lane.at(1.,.5)-midpoint);
    const Point normal(-axis.y,axis.x);
    const double length=lane.length,minimum=std::min(lane.width0,lane.width1);
    const auto start=out.size();
    const auto slab=[&](double l,double r,double lo,double hi,double endLo,double endHi,
                        Surface stone,float repeat) {
        const auto corner=[&](double x,double y) { return midpoint-origin+axis*x+normal*y; };
        drape::polygon(out,ground,{corner(l,lo),corner(l,hi),corner(r,endHi),corner(r,endLo)},
                       lod ? .071 : .029,[&](Point q,double y,glm::vec3 n) {
            const auto v=q-(midpoint-origin);
            const auto u=glm::dot(v,axis),d=glm::dot(v,normal);
            const auto toWall=.5*lane.width(u/length)-std::abs(d);
            const auto light=glm::smoothstep(.0,.68,toWall);
            const auto end=glm::smoothstep(0.,1.4,std::min(u,length-u));
            const float shade=float(glm::mix(.87,.55+.31*light,end));
            return Vertex{{float(q.x),float(y),float(q.y)},n,glm::vec2(u,d)*repeat,
                          stone.tint*shade,unsigned(stone.material),0};
        });
    };
    const bool warm=seed%4<2;
    const auto floor=warm ? Surface{Material::Brick,{.815f,1.18f,1.10f}}
                          : Surface{Material::Paving,{.89f,.91f,.86f}};
    constexpr Surface border{Material::Kerb,{.51f,.53f,.52f}};
    constexpr Surface gutter{Material::Kerb,{.338f,.35f,.348f}};
    const double a=.5*lane.width0,b=.5*lane.width1;
    const double rim=lod || minimum<.58 ? 0. : std::min(.2,minimum*.155);
    const float repeat=warm ? .69f : 1.42f;
    if (rim) {
        slab(0,length,-a,-a+rim,-b,-b+rim,border,1.8f);
        slab(0,length,a-rim,a,b-rim,b,border,1.8f);
    }
    if (minimum<1.15 || lod) slab(0,length,-a+rim,a-rim,-b+rim,b-rim,floor,repeat);
    else {
        constexpr double channel=drain::radius;
        slab(0,length,-a+rim,-channel,-b+rim,-channel,floor,repeat);
        slab(0,length,channel,a-rim,channel,b-rim,floor,repeat);
        const float grate=float(length*(seed%2 ? .372 : .628));
        slab(0,grate-drain::half,-channel,channel,-channel,channel,gutter,2.4f);
        drain::cover(grate,0,true,lod,[&](float l,float r,float u,float v,Surface iron) {
            slab(l,r,u,v,u,v,iron,1.f);
        });
        slab(grate+drain::half,length,-channel,channel,-channel,channel,gutter,2.4f);
    }
    stone::HistoricPaving::finish(out,start);
}

inline void paving(std::vector<Vertex>& out,const TerrainSurface& ground,Point origin,
                   std::vector<Site>& sites,int lod) {
    each(sites,[&](const Site& a,const Site& b,const Gap& gap) {
        const auto half=gap.length*.5+reach;
        const auto d=glm::abs(gap.at(.5,.5)-origin-grid::kCellSize*.5);
        if (std::max(d.x,d.y)>grid::kCellSize*.5+half) return;
        pave(out,ground,origin,gap,rng::hash(a.seed,b.seed,0xC19F),lod);
    });
}

}
