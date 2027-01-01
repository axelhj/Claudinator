#pragma once

#include "plan.hpp"
#include "rng.hpp"

namespace town {

// Metres inland from the centre of a beach walk. The parking apron
// includes both driveway tapers from the edge of a 7 m street.
inline constexpr double kBeachRoadOffset=22.;
inline constexpr double kBeachStopOffset=kBeachRoadOffset+5.5+29.;

// Trace a dry, gently sloping stretch just above the high-water line.
// Each footprint uses the same survey in the street mesh and collision.
template<class Access>
inline std::optional<Waterfront> beachWalk(const Plan& plan,const Metro& city,Access access) {
    const auto& land=plan.island();
    const double limit=std::min(city.radius+1100.,13200.);
    if (city.population<100000 || land.shore(city.centre)>limit*1.65) return {};
    Rng r(rng::hash(plan.seed(),0xBEAC,int(city.centre.x),int(city.centre.y)));
    const double half=std::array{1.82,3.04,5.08}[r.below(3)];
    const double phase=r.uniform(0.f,6.283185f);
    const int n=r.range(22,56);
    using P=glm::dvec2;
    const auto normal=[&](P p) {
        const P dx{12.,0.},dz{0.,12.};
        const P d{land.shore(p+dx)-land.shore(p-dx),land.shore(p+dz)-land.shore(p-dz)};
        return glm::length(d)>.01 ? glm::normalize(d) : P{};
    };
    for (int i=0;i<32;++i) {
        const double a=phase+i*2.39996323;
        P lo=city.centre,hi=lo+P(std::cos(a),std::sin(a))*limit;
        if (land.shore(hi)>0.) continue;
        for (int step=0;step<16;++step) {
            const auto p=(lo+hi)*.5;
            (land.shore(p)>0. ? lo : hi)=p;
        }
        const P inland=normal(lo);
        if (glm::length(inland)<.9 || land.ground(lo+inland*10.)>1.98) continue;
        const double distance=78.+half;
        P p=lo+inland*distance;
        std::vector<const Road*> roads;
        for (const auto& road:plan.roads().roads)
            for (std::size_t k=1;k<road.pts.size();++k) {
                if (segmentDistance(p,road.pts[k-1],road.pts[k])>570.) continue;
                roads.push_back(&road);
                break;
            }
        Waterfront walk{~0u,2.38f,half,{},{},{}};
        for (int j=0;j<=n;++j) {
            const auto dir=normal(p);
            if (glm::dot(dir,inland)<.72) break;
            p+=dir*glm::clamp(distance-land.shore(p),-2.,2.);
            const double elevation=land.ground(p);
            if (elevation<.08 || elevation>3.7 || land.ground(p-dir*12.)>2. || land.reservesWater(p,half)) break;
            bool blocked=false;
            for (const Road* ref:roads) {
                const auto& road=*ref;
                if (road.layer>0) continue;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    if (segmentDistance(p,road.pts[k-1],road.pts[k])>road.halfCorridor()+half+6.) continue;
                    blocked=true;
                    break;
                }
                if (blocked) break;
            }
            if (blocked) break;
            walk.height=std::max(walk.height,float(land.ground(p+dir*half)+1.08));
            walk.ring.push_back({p,dir});
            p+=P(-dir.y,dir.x)*9.;
        }
        if (walk.ring.size()>=17 && access(walk)) return walk;
    }
    return {};
}

inline float seafrontHeight(const terrain::Island& land,const Waterfront& path,unsigned i) {
    const auto& s=path.ring[i];
    const unsigned steps=std::min(i,unsigned(path.ring.size()-1)-i);
    if (path.boulevard() || steps>=5) return path.height;
    const double start=std::min(land.ground(s.edge(-path.width)),land.ground(s.edge(path.width)))-.09;
    return float(glm::mix(start,double(path.height),steps*.2));
}

}
