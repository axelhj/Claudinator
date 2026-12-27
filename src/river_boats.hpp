#pragma once
#include "shipping.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sea {

struct Mooring {
    gen::BoatKind kind;
    std::uint64_t seed;
    glm::dvec2 at, heading;
};

struct RiverFleet {
    std::vector<Mooring> berths;
    std::vector<BoatRoute> runs;
};

inline BoatDraw inlandPose(gen::BoatKind kind, std::uint64_t seed, glm::dvec2 p, glm::dvec2 dir,
                           double water, bool crew) {
    const glm::vec4 f(dir.x,0,dir.y,0), right(dir.y,0,-dir.x,0);
    return {kind,seed,{p.x,water,p.y},{right,{0,1,0,0},f,{0,0,0,1}},0,false,crew};
}

inline RiverFleet riverFleet(const town::Plan& plan) {
    RiverFleet result;
    const auto& land = plan.island();
    const auto& net = plan.roads();
    std::vector<glm::dvec2> used;
    constexpr gen::BoatKind kinds[]{gen::BoatKind::Fishing, gen::BoatKind::Rowboat, gen::BoatKind::Transport};
    for (const auto& r : land.watershed().reaches()) {
        const double width = std::min(r.from.halfWidth,r.to.halfWidth);
        if (r.kind != terrain::Watercourse::River || width < 12. || r.id % 3 || r.from.surface < .5) continue;
        const auto centre = (r.from.position+r.to.position)*.5;
        if (std::any_of(used.begin(),used.end(),[&](auto p){return glm::distance(p,centre)<470.;})) continue;
        const auto dir = glm::normalize(r.to.position-r.from.position);
        const glm::dvec2 across(dir.y,-dir.x);
        const auto seed = rng::hash(plan.seed(),0xB0475,r.id);
        const auto k = kinds[seed%3];
        const auto size = gen::boatSize(k);
        const auto deep = [&](glm::dvec2 at, double margin) {
            const auto s = land.watershed().sample(at);
            return s && s->signedBankDistance < -margin && s->depth > size.draft + .035 &&
                   std::abs(s->surface-r.from.surface)<1. && !plan.nearRail(at,9.);
        };
        bool bridge = false;
        for (const auto& v : net.viaducts)
            if (v.river && net.near(v.road,centre,155.)) { bridge = true; break; }
        if (bridge) continue;
        if (seed % 7 < 3) {
            for (double offset = 2.4; offset < std::min(7.,width*.5); offset += .4) {
                const auto at = centre + across * ((seed & 8 ? -1. : 1.) * (width-offset));
                const auto end = dir * (size.length*.5);
                if (!deep(at,size.beam*.6) || !deep(at-end,size.beam*.6) || !deep(at+end,size.beam*.6)) continue;
                result.berths.push_back({k,seed%12,at,dir});
                used.push_back(centre);
                break;
            }
            continue;
        }
        // Two channel lanes joined by semicircles. Reject a bend or a shoal
        // if the hull would sweep outside navigable water anywhere on the loop.
        const double radius = std::clamp(width*.38,5.,14.);
        const double speed = k == gen::BoatKind::Rowboat ? 1.5 : k == gen::BoatKind::Transport ? 3.2 : 4.;
        for (double stretch : {115.,65.,32.}) {
            if (radius < size.length*.6) break;
            BoatRoute route{k,seed%12,speed,0.,{},{}};
            for (double sign : {1.,-1.}) {
                for (int j=0;j<=16;++j) {
                    const double a = j * std::numbers::pi / 16.;
                    route.path.push_back(centre + sign*(dir*(stretch+radius*std::sin(a))+across*(radius*std::cos(a))));
                }
                const int steps = int(std::ceil(stretch*.5));
                for (int j=1;j<steps;++j)
                    route.path.push_back(centre+sign*(dir*(stretch*(1.-2.*j/steps))-across*radius));
            }
            route.path.push_back(route.path.front());
            double length = 0.;
            for (std::size_t j=0;j<route.path.size();++j) {
                if (!deep(route.path[j],size.length*.55)) break;
                if (j) length += glm::distance(route.path[j],route.path[j-1]);
                route.arc.push_back(length);
            }
            if (route.arc.size()!=route.path.size()) continue;
            route.phase = length * double(seed%1000)/1000.;
            result.runs.push_back(std::move(route));
            used.push_back(centre);
            break;
        }
    }
    return result;
}
}
