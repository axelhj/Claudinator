#pragma once

#include "gen/city_meadow.hpp"
#include "gen/front_walk.hpp"

namespace gen::greenway {

// Sidewalks sit above the natural ground at the edge of a street.
// Carry the last few metres of each path up that step on a small
// apron. Keep the terrain's crossfall and share the exact Jolt mesh.
inline void approaches(std::vector<Vertex>& out,const terrain::Island& land,
                       const TerrainSurface& terrain,const Park& park,int lod) {
    if (lod>=2) return;
    for (const auto& w:park.paths) {
        if (!w.sidewalk) continue;
        const auto axis=glm::normalize(w.to-w.from);
        const Point side{-axis.y,axis.x};
        const auto length=std::min(5.,glm::length(w.to-w.from)-1.);
        const auto b=w.to-park.origin,a=b-axis*length;
        const auto edge=side*half;
        const std::vector<Point> strip{a-edge,b-edge,b+edge,a+edge};
        const auto lift=lod ? .095 : .047;
        const auto rise=[&](Point p) {
            return town::roadHeight(land,p)+.162+(lod ? .25 : 0.)-land.ground(p)-lift;
        };
        const double left=rise(w.to-edge),right=rise(w.to+edge);
        drape::polygon(out,terrain,strip,lift,[&](Point p,double h,glm::vec3 normal) {
            const auto across=glm::dot(p-a,side),along=glm::dot(p-a,axis);
            const auto delta=glm::mix(left,right,.5+.5*across/half);
            h+=along/length*delta;
            const auto uphill=glm::vec3(axis.x,0.f,axis.y)*float(delta/length);
            return Vertex{{float(p.x),float(h),float(p.y)},glm::normalize(normal-uphill),
                          {float(along),float(across)},{.77f,.714f,.617f},
                          std::uint32_t(Material::Paving),0};
        },[&](const auto& x,const auto& y) { driveWall(out,x,y,strip,false,false); });
    }
}
} // namespace gen::greenway
