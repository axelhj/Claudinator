#pragma once

#include "gen/upland.hpp"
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

struct Climbs {
    std::vector<Ascent> alpine,local,forest;
};

// The high ranges can be tens of kilometres across. Keep the whole
// rotated search rectangle, including its lateral clearance and rounded
// corners, on one sheet so a neighbouring load cannot move the road.
inline bool insideSheet(const Site& site,Point centre) {
    const auto along=glm::normalize(site.b.p-site.a.p);
    for (auto p:{site.a.p-along*3000.,site.b.p+along*3000.}) {
        for (double t:{-2700.,site.width+1100.}) {
            const auto d=glm::abs(p+site.side*t-centre);
            if (std::max(d.x,d.y)>province::span*.5-600.) return false;
        }
    }
    return true;
}

inline bool forestSlope(const terrain::Island& land,Point p,double h) {
    if (h<430. || h>970.) return false;
    const auto habitat=gen::upland::habitat(land,p,h);
    return habitat.tundra<.2 && (habitat.pine>.28 || habitat.woods>.82);
}

using Districts=std::map<std::pair<int,int>,Climbs>;
inline void approaches(const terrain::Island& land,const Road& road,std::size_t i,
                       bool high,Districts& districts) {
    const auto& pts=road.pts;
    std::vector<Anchor> anchors;
    const std::size_t margin=high ? 5 : 1;
    for (std::size_t k=margin;k+margin<pts.size();++k) {
        const auto p=pts[k];
        if (!anchors.empty() && glm::distance(p,anchors.back().p)<1020.) continue;
        const auto a=p-pts[k-1],b=pts[k+1]-p;
        if (std::min(glm::length(a),glm::length(b))<18. ||
            glm::dot(a,b)<.83*glm::length(a)*glm::length(b)) continue;
        anchors.push_back({p,glm::normalize(a+b),i,k});
    }
    constexpr std::size_t shortRuns[]{7,11},longRuns[]{13,20,27,34};
    constexpr double near[]{-6500.,-3800.,3800.,6500.};
    constexpr double far[]{-32000.,-24000.,-16000.,16000.,24000.,32000.};
    for (std::size_t j=0;j<anchors.size();++j) {
        const auto a=anchors[j];
        for (auto stride:high ? std::span<const std::size_t>(longRuns) : std::span<const std::size_t>(shortRuns)) {
            if (j+stride>=anchors.size()) break;
            const auto b=anchors[j+stride];
            const auto m=(a.p+b.p)*.5;
            const auto cell=province::cell(m);
            const auto centre=province::centre(cell);
            const auto delta=glm::abs(m-centre);
            if (!high && std::max(delta.x,delta.y)>province::span*.5-19500.) continue;
            const double length=glm::distance(a.p,b.p);
            if (high ? length<8500. || length>42500. : length<5700. || length>14000.) continue;
            const auto dir=(b.p-a.p)/length;
            if (std::min(glm::dot(dir,a.d),glm::dot(dir,b.d))<(high ? .45 : .8)) continue;
            const auto first=land.ground(a.p),last=land.ground(b.p);
            if (std::min(first,last)<6. || std::abs(first-last)>.078*length) continue;
            for (double offset:high ? std::span<const double>(far) : std::span<const double>(near)) {
                const auto side=Point(-dir.y,dir.x)*(offset<0. ? -1. : 1.);
                const auto peak=m+side*std::abs(offset);
                const Site site{a,b,side,std::abs(offset)+(high ? 2400. : 2100.),false};
                if (high && !insideSheet(site,centre)) continue;
                const double h=land.ground(peak),rise=h-std::max(first,last);
                if (rise<(high ? 1150. : 233.) || h<(high ? 2200. : 410.) || land.shore(peak)<900.) continue;
                const double score=h+std::min(rise,875.)-.18*std::abs(first-last);
                auto& choices=districts[{cell.x,cell.y}];
                if (high) {
                    const double gain=std::clamp(rise*.69,1150.,.079*std::abs(offset));
                    choices.alpine.push_back({site,peak,score,gain});
                } else {
                    const double gain=std::clamp(rise*.71,186.,545.);
                    choices.local.push_back({site,peak,score,gain});
                    if (forestSlope(land,peak,h)) choices.forest.push_back(choices.local.back());
                }
            }
        }
    }
}

inline void streamed(const Plan& plan,RoadNet& net,std::vector<bool>& access,
                     std::span<const Railway> reservations) {
    Districts candidates;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        if (!plan.roadHasAccess(i) || !road.continental || road.town>=0 ||
            road.kind!=RoadKind::Arterial || road.slip || !road.grade || road.dirt) continue;
        for (bool high:{false,true}) approaches(plan.island(),road,i,high,candidates);
    }
    std::vector<Districts::iterator> areas;
    for (auto it=candidates.begin();it!=candidates.end();++it) areas.push_back(it);
    std::vector<std::vector<Pass>> passes(areas.size());
    planBatch<1,1>(areas.size(),[&](std::size_t i) {
        auto& [key,choices]=*areas[i];
        const Railway* reserve=nullptr;
        for (const auto& r:reservations) if (!r.empty() &&
            province::cell(r.pts.front())==province::Key(key.first,key.second)) reserve=&r;
        for (auto* routes:{&choices.alpine,&choices.local,&choices.forest})
            std::stable_sort(routes->begin(),routes->end(),[](auto& a,auto& b) { return a.score>b.score; });
        std::vector<Point> highPeaks,lowPeaks;
        const auto climb=[&](const std::vector<Ascent>& routes,std::size_t attempts,bool high) {
            auto& tried=high ? highPeaks : lowPeaks;
            const auto stop=tried.size()+attempts;
            std::optional<Pass> best;
            for (const auto& candidate:routes) {
                if (tried.size()>=stop) break;
                const auto& site=candidate.site;
                const auto mid=(site.a.p+site.b.p)*.5;
                if (std::any_of(passes[i].begin(),passes[i].end(),[&](const Pass& pass) {
                    return glm::distance(mid,glm::clamp(mid,pass.bounds.lo,pass.bounds.hi))<20000.;
                })) continue;
                if (std::any_of(tried.begin(),tried.end(),[&](Point p) {
                    return glm::distance(p,candidate.peak)<(high ? 2400. : 3800.);
                })) continue;
                if (!usable(plan,site.a,reserve) || !usable(plan,site.b,reserve)) continue;
                tried.push_back(candidate.peak);
                auto pass=propose(plan,site,high ? 224. : 196.,candidate.gain,reserve);
                if (!pass || ((high || !passes[i].empty()) && pass->burden>1.05)) continue;
                // The long alpine excursions can range well beyond the
                // midpoint exclusion. Keep every accepted cutting clear.
                if (std::any_of(passes[i].begin(),passes[i].end(),[&](const Pass& other) {
                    const auto gap=glm::max(pass->bounds.lo-other.bounds.hi,other.bounds.lo-pass->bounds.hi);
                    return std::max(gap.x,gap.y)<2.*terrain::Cut::kReach;
                })) continue;
                if (choose(best,std::move(pass))) break;
            }
            if (best) passes[i].push_back(std::move(*best));
        };
        // Search the alpine shoulder first, then retain independent
        // excursions through lower ridges and the belt of pine forest.
        climb(choices.alpine,6,true);
        const bool alpine=!passes[i].empty();
        climb(choices.local,9,false);
        climb(choices.forest,4,false);
        // Keep the first set of ascents. Explore other ridges and
        // woodland saddles in the same province, skipping failed
        // peaks and the full bounding box of each accepted route.
        climb(choices.alpine,3,true);
        climb(choices.forest,4,false);
        const std::size_t limit=alpine ? 6 : 5;
        for (int k=0;k<5 && passes[i].size()<limit;++k) climb(choices.local,5,false);
    });
    for (auto& district:passes)
        for (auto& pass:district) pass.publish(net,access);
}

}
