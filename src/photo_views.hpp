#pragma once

#include "beach_planes.hpp"
#include "esplanade.hpp"
#include "gen/airfield.hpp"
#include "gen/road_parts.hpp"
#include "view_catalogue.hpp"

namespace views {
inline bool raceView(std::string_view name) {
    return name=="street-race" || name=="downtown-race";
}

struct Straight {
    glm::dvec3 centre;
    glm::dvec2 direction;
};

// The action needs the full carriageway, clear of median strips and grade changes.
inline std::optional<Straight> cityStraight(const town::Plan& plan,std::string_view name) {
    const auto& cities=plan.metro().metros();
    const auto home=name=="downtown-race" && !cities.empty() ? cities.front().centre : plan.startCentre();
    double best=-1.e9;
    std::optional<Straight> choice;
    for (int ring=0;ring<=3 && !choice;++ring)
        for (int x=-ring;x<=ring;++x) for (int z=-ring;z<=ring;++z) {
            if (std::max(std::abs(x),std::abs(z))!=ring) continue;
            const auto layout=plan.roadLayout(town::layoutAt(home)+glm::ivec2(x,z));
            if (!layout) continue;
            for (const auto& road:layout->roads) {
                if (road.grade || road.width<9.5 || road.sidewalk<1. || road.dirt ||
                    road.slip || town::esplanade::divided(road)) continue;
                for (std::size_t i=1;i<road.pts.size();++i) {
                    const auto a=road.pts[i-1],b=road.pts[i],p=.5*(a+b);
                    const double length=glm::distance(a,b);
                    if (length<48.) continue;
                    const double rank=std::min(length,90.)+.8*road.width-.003*glm::distance(p,home);
                    if (rank<best) continue;
                    const auto axis=glm::normalize(b-a);
                    const auto height=[&](glm::dvec2 at){ return town::roadHeight(plan.island(),at); };
                    const double y=height(p);
                    double rise=0.;
                    for (double d:{-10.,0.,10.}) for (double w:{-4.,4.})
                        rise=std::max(rise,std::abs(height(p+d*axis+w*glm::dvec2(axis.y,-axis.x))-y));
                    if (rank-120.*rise<=best) continue;
                    best=rank-120.*rise;
                    choice=Straight{{p.x,y+gen::roadparts::liftOf(road.kind),p.y},axis};
                }
            }
        }
    return choice;
}

inline View photoView(View v,const town::Plan& plan) {
    const auto local=[&](glm::dvec3 p) {
        return glm::vec3(p.x,p.y-plan.island().ground({p.x,p.z}),p.z);
    };
    const std::string_view name=v.name;
    if (name.starts_with("apron-")) {
        const bool military=name=="apron-fighter" || name=="apron-wing";
        const bool wide=name=="apron-wide";
        for (const auto& a:plan.airfields()) {
            if (military!=a.military || (!military && !a.widebodyAirport())) continue;
            const auto stand=wide ? gen::widebodyStand(a) : gen::aircraftStand(a,military ? 0 : 1);
            const auto at=[&](double forward,double side,double h){
                const auto p=stand+glm::dvec2(-a.side.y,a.side.x)*side-a.side*forward;
                return local({p.x,a.height+gen::kApronLift+h,p.y});
            };
            v.target=at(.6,0.,wide ? 5. : 1.94);
            v.pos=wide ? at(49.,-46.,10.) : at(12.5,-11.,3.55);
            if (name=="apron-wing") {
                v.pos=at(6.6,6.1,1.58);
                v.target=at(0.,2.3,1.51);
            }
            if (name=="apron-nose") {
                v.pos=at(9.7,6.45,2.9);
                v.target=at(4.5,0.,1.95);
            }
            if (name=="apron-side") v.pos=at(4.,17.9,3.8);
            return v;
        }
        return v;
    }
    if (raceView(name)) {
        if (const auto road=cityStraight(plan,name)) {
            v.pos=local(road->centre+glm::dvec3(road->direction.x*11.,3.,road->direction.y*11.));
            v.target=local(road->centre+glm::dvec3(0,1,0));
        }
        return v;
    }
    const auto& land=plan.island();
    const auto near=[&](glm::ivec2 cell) {
        const auto site=town::beachPlane(plan,cell);
        if (!site) return false;
        const auto at=site->position;
        const glm::dvec2 side(site->heading.y,-site->heading.x);
        const auto p=glm::dvec2(at.x,at.z);
        const auto in=land.shore(p+side*25.)>land.shore(p-side*25.) ? side : -side;
        const auto eye=site->heading*7.7+in*7.2;
        v.pos=local(at+glm::dvec3(eye.x,2.7,eye.y));
        v.target=local(at+glm::dvec3(0,1.3,0));
        return true;
    };
    if (!land.planetary()) {
        for (int z=-5;z<=5;++z) for (int x=-5;x<=5;++x) if (near({x,z})) return v;
    } else {
        for (int i=0;i<210;++i) for (int x=-125;x<=125;++x) {
            const glm::ivec2 c(x*13,(i%2 ? -1 : 1)*(i/2)*13);
            if (std::abs(land.shore(glm::dvec2(c)*town::kBeachPlanePitch))<520. && near(c)) return v;
        }
    }
    return v;
}
}
