#pragma once

#include "district_junctions.hpp"
#include "gen/road_parts.hpp"
#include "gen/front_walk.hpp"

namespace gen {

// Carry the concrete lane up to the end of a district access road. The
// extra ten metres replace a step between draped concrete and the raised
// pavement. A farm served by a parcel track already follows the ground.
inline void yardApron(std::vector<Vertex>& out,const town::Plan& plan,glm::dvec2 origin,
                      const TerrainSurface& surface,int lod) {
    const auto tile=town::layoutAt(origin+grid::kCellSize*.5);
    if (plan.metro().tile(tile) || town::settlementDistrict(plan,tile)!=town::District::Farmstead) return;
    const auto farm=plan.farmAt(town::layoutCentre(tile));
    const auto gate=farm.site+farm.v*18.;
    if (glm::distance(gate,glm::clamp(gate,origin,origin+grid::kCellSize))>14. || !plan.farmstead(farm)) return;
    const auto net=plan.roadLayout(tile);
    if (!net || std::none_of(net->roads.begin(),net->roads.end(),[&](const auto& road){
        return !road.pts.empty() && road.pts.front()==gate;
    })) return;
    const auto side=farm.u*1.72;
    const auto target=town::roadHeight(plan.island(),gate)+roadparts::liftOf(town::RoadKind::Collector)
                      +roadparts::roadLodLift(lod);
    for (int i=0;i<5;++i) {
        const auto a=gate-origin-farm.v*(10.-2.*i), b=a+farm.v*2.;
        const std::vector<glm::dvec2> band{a-side,b-side,b+side,a+side};
        drape::polygon(out,surface,band,walkLift(lod)+.014,[&](auto p,double y,auto n) {
            const auto v=p+origin-gate;
            const double along=glm::dot(v,farm.v);
            const double h=glm::mix(y,target-.01,glm::smoothstep(-10.,-1.,along));
            return Vertex{{p.x,h,p.y},n,{glm::dot(v,farm.u),along},{.78f,.61f,.41f},
                          std::uint32_t(Material::Concrete),0};
        },[&](const auto& x,const auto& y) { driveWall(out,x,y,band,false,false); });
    }
}


// A single-property lane stays on the terrain until the last few metres.
// At its gate, follow the road mesh across the width of the fill bank.
struct TrackApproach {
    const town::Road* road=nullptr;
    glm::dvec2 gate{}, axis{};
    double arc=0., alongGate=0., segment=0., blend=0.;
    const terrain::Island& land;

    TrackApproach(const town::Plan& plan,glm::dvec2 target,glm::dvec2 origin)
        : gate(target),land(plan.island()) {
        if (glm::distance(gate,glm::clamp(gate,origin,origin+grid::kCellSize))>90.) return;
        const auto& net=plan.roads();
        for (std::size_t id=0;id<net.roads.size();++id) {
            if (!net.near(id,gate,.01)) continue;
            const auto& r=net.roads[id];
            if (r.slip || (road && r.width<=road->width)) continue;
            double offset=0.;
            for (std::size_t k=1;k<r.pts.size();++k) {
                const auto a=r.pts[k-1], b=r.pts[k];
                if (glm::distance(a,b)>.001 && town::segmentDistance(gate,a,b)<.01 && town::atGrade(net,id,gate)) {
                    road=&r;
                    axis=glm::normalize(b-a);
                    alongGate=glm::distance(a,gate);
                    segment=glm::distance(a,b);
                    arc=offset+alongGate;
                    break;
                }
                offset+=glm::distance(a,b);
            }
        }
        if (road) {
            const double rise=(road->grade ? road->gradeAt(arc) : town::roadHeight(land,gate))-land.ground(gate);
            blend=std::clamp(14.+std::abs(rise)*13.,18.,64.);
        }
    }

    double height(glm::dvec2 p,double ground,int lod) const {
        if (!road) return ground;
        const auto offset=p-gate;
        const double along=glm::dot(offset,axis);
        const double edge=std::max(glm::length(offset-axis*along),glm::length(offset)-10.)-.5*road->width;
        if (edge>=blend) return ground;
        // Interpolate the same stations as the through road. Sampling its
        // raw 4 m profile between two 8 m mesh sections can leave a ledge.
        const double step=kRoadPiece*(road->highwayRoute() ? 1 : 1<<lod);
        const double t=std::clamp(alongGate+along,0.,segment);
        const double a=std::floor(t/step)*step, b=std::min(segment,a+step);
        const auto level=[&](double x) {
            return road->grade ? road->gradeAt(arc-alongGate+x) : town::roadHeight(land,p+axis*(x-t));
        };
        const double through=glm::mix(level(a),level(b),b>a ? (t-a)/(b-a) : 0.)
            +roadparts::liftOf(road->kind)+town::kLayerLift*road->layer
            +(road->highwayRoute() ? 0. : roadparts::roadLodLift(lod));
        // At a bend, mitred highway sections shift the grade stations
        // across the lanes. Sink only the buried part of the track so a
        // draped triangle cannot project through a cambered carriageway.
        const double bury=road->kind==town::RoadKind::Highway ? .14*glm::smoothstep(.2,3.8,-edge) : 0.;
        const double target=through-.012-bury+.045*glm::smoothstep(-.1,.9,edge);
        // Keep the draped approach clear of the uphill verge, but tuck
        // its end beneath the carriageway, preserving through-road paint.
        if (edge<=0.) return target;
        return std::max(ground,glm::mix(target,ground,glm::smoothstep(1.6,blend,edge)));
    }
};

}
