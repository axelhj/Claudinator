#pragma once

#include "province.hpp"
#include "planning_batch.hpp"
#include "ridge_routes.hpp"

#include <map>

namespace town::mountain::ridge {

struct Ascent {
    Site site;
    Point peak;
    double score,gain;
};

inline void streamed(const Plan& plan,RoadNet& net,std::vector<bool>& access,
                     std::span<const Railway> reservations) {
    std::map<std::pair<int,int>,std::vector<Ascent>> candidates;
    const auto& land=plan.island();
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        if (!plan.roadHasAccess(i) || !road.continental || road.town>=0 ||
            road.kind!=RoadKind::Arterial || road.slip || !road.grade || road.dirt) continue;
        const auto& pts=road.pts;
        std::vector<Anchor> anchors;
        for (std::size_t k=1;k+1<pts.size();++k) {
            const auto p=pts[k];
            if (!anchors.empty() && glm::distance(p,anchors.back().p)<1020.) continue;
            const auto a=p-pts[k-1],b=pts[k+1]-p;
            if (std::min(glm::length(a),glm::length(b))<18. ||
                glm::dot(a,b)<.83*glm::length(a)*glm::length(b)) continue;
            anchors.push_back({p,glm::normalize(a+b),i,k});
        }
        for (std::size_t j=0;j+6<anchors.size();++j) {
            const auto a=anchors[j];
            for (std::size_t stride:{7,11}) {
                if (j+stride>=anchors.size()) break;
                const auto b=anchors[j+stride];
                const auto m=(a.p+b.p)*.5;
                const auto cell=province::cell(m);
                const auto delta=glm::abs(m-province::centre(cell));
                if (std::max(delta.x,delta.y)>province::span*.5-19500.) continue;
                const double length=glm::distance(a.p,b.p);
                if (length<5700. || length>14000.) continue;
                const auto dir=(b.p-a.p)/length;
                if (std::min(glm::dot(dir,a.d),glm::dot(dir,b.d))<.8) continue;
                const auto first=land.ground(a.p),last=land.ground(b.p);
                if (std::min(first,last)<6. || std::abs(first-last)>.078*length) continue;
                for (double offset:{-6500.,-3800.,3800.,6500.}) {
                    const auto side=Point(-dir.y,dir.x)*(offset<0. ? -1. : 1.);
                    const auto peak=m+side*std::abs(offset);
                    const double h=land.ground(peak),rise=h-std::max(first,last);
                    if (rise<233. || h<410. || land.shore(peak)<900.) continue;
                    const double gain=std::clamp(rise*.71,186.,545.);
                    const double score=h+std::min(rise,875.)-.18*std::abs(first-last);
                    candidates[{cell.x,cell.y}].push_back({{a,b,side,std::abs(offset)+2100.,false},peak,score,gain});
                }
            }
        }
    }
    // Centres stay 19.5 km from a border. At most 7 km of half-span,
    // 8.6 km of width and 2.45 km of clearance fit entirely on one side.
    std::vector<decltype(candidates)::iterator> areas;
    for (auto it=candidates.begin();it!=candidates.end();++it) areas.push_back(it);
    std::vector<std::optional<Pass>> passes(areas.size()),extra(areas.size());
    planBatch<1,1>(areas.size(),[&](std::size_t i) {
        auto& [key,choices]=*areas[i];
        const Railway* reserve=nullptr;
        for (const auto& r:reservations) if (!r.empty() &&
            province::cell(r.pts.front())==province::Key(key.first,key.second)) reserve=&r;
        std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b) { return a.score>b.score; });
        std::vector<Point> tried;
        for (const auto& candidate:choices) {
            // Curving approaches can put the first few otherwise usable
            // summits on the wrong side of an exit or an existing road.
            if (tried.size()>=9) break;
            if (std::any_of(tried.begin(),tried.end(),[&](Point p){return glm::distance(p,candidate.peak)<3800.;})) continue;
            const auto& site=candidate.site;
            if (!usable(plan,site.a,reserve) || !usable(plan,site.b,reserve)) continue;
            tried.push_back(candidate.peak);
            if (choose(passes[i],propose(plan,site,196.,candidate.gain,reserve))) break;
        }
        // Keep the established climb. Look for an independent second
        // valley, with most of the new route supported by its hillside.
        if (!passes[i]) return;
        const auto first=passes[i]->bounds;
        tried.clear();
        for (const auto& candidate:choices) {
            if (tried.size()>=3) break;
            const auto& site=candidate.site;
            const auto mid=(site.a.p+site.b.p)*.5;
            if (glm::distance(mid,glm::clamp(mid,first.lo,first.hi))<20000.) continue;
            if (std::any_of(tried.begin(),tried.end(),[&](Point p){return glm::distance(p,candidate.peak)<3800.;})) continue;
            if (!usable(plan,site.a,reserve) || !usable(plan,site.b,reserve)) continue;
            tried.push_back(candidate.peak);
            auto pass=propose(plan,site,196.,candidate.gain,reserve);
            if (!pass || pass->burden>1.05) continue;
            extra[i]=std::move(pass);
            break;
        }
    });
    for (auto& pass:passes) if (pass) pass->publish(net,access);
    for (auto& pass:extra) if (pass) pass->publish(net,access);
}

}
