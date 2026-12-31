#pragma once

#include "gen/armoury.hpp"
#include "gen/cell.hpp"
#include "plan.hpp"
#include "player.hpp"
#include "province.hpp"

#include <algorithm>
#include <optional>

namespace weapons::shop {

struct Visit {
    gen::armoury::Site site;
    glm::dvec2 origin;
    int leg=0;
    glm::dvec3 approach() const { return site.world({-4.24f,site.lip,-.96f},origin); }

    bool walk(glm::dvec3 feet,phys::PlayerInput& input) {
        const auto p=site.local(feet,origin);
        input={};
        input.walk=true;
        const auto right=site.side(), front=site.front;
        if (leg==0 && p.x>=2.31f) ++leg;
        if (leg==1 && p.z>=1.88f) ++leg;
        if (leg==2 && p.x<=.36f) ++leg;
        if (leg==0) input.move=right;
        if (leg==1) input.move=front;
        if (leg==2) input.move=-right;
        return leg>=3;
    }
};

inline std::optional<Visit> sample(const town::Plan& plan) {
    std::optional<Visit> best;
    double score=-1.e9;
    // A neighbouring city can be first in the survey. Starting there
    // would transfer worlds in the middle of the walk down the stairs.
    std::vector<glm::dvec2> centres;
    for (const auto& city:plan.metro().metros()) centres.push_back(city.centre);
    if (plan.frame().streaming) {
        const auto focus=plan.startCentre();
        // A smaller centre can lack a suitably wide pair of courtyard
        // houses. Check its adjoining streets before leaving the province.
        const auto local=[&](glm::dvec2 p){return town::province::cell(p)==plan.frame().province;};
        for (const auto& [key,tile]:plan.metro().districts()) {
            using D=town::District;
            if (tile.use!=D::Midtown && tile.use!=D::InnerResidential) continue;
            const auto p=town::layoutCentre(tile.cell);
            if (local(p)) centres.push_back(p);
        }
        std::sort(centres.begin(),centres.end(),[&](auto a,auto b) {
            if (local(a)!=local(b)) return local(a);
            const auto da=glm::distance(a,focus),db=glm::distance(b,focus);
            return da!=db ? da<db : a.x!=b.x ? a.x<b.x : a.y<b.y;
        });
    }
    for (const auto& centre:centres) {
        const auto tile=plan.layout(town::layoutAt(centre));
        if (!tile) continue;
        for (const auto& lot:tile->plots) {
            if (lot.outline.shape!=town::Profile::Court || lot.outline.tilt<16) continue;
            const auto cell=grid::cellAt(lot.centre.x,lot.centre.y);
            for (const auto& b:gen::planCell(plan,cell)) {
                if (!gen::armoury::fits(b)) continue;
                const auto s=gen::armoury::survey(b,cell,plan.island());
                const double rank=-(s.rim-s.lip)-.4*std::abs(s.lip-3.3f)+.005*b.footprint.size().x;
                if (rank>score) {
                    score=rank;
                    best=Visit{s,grid::cellOrigin(cell)};
                }
            }
        }
        if (best) return best;
    }
    return {};
}
}
