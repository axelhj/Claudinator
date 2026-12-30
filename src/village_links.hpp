#pragma once

#include "plan.hpp"
#include "district_junctions.hpp"
#include "road_components.hpp"
#include "route.hpp"
#include "site_clearance.hpp"
#include "strait_link.hpp"

#include <algorithm>
#include <vector>

namespace town {

// A regional town may be placed even when its initial terrain route
// fails. Its own street grid, or a neighbour on the same isolated grid,
// is insufficient evidence of an exit. Only seed from physical gates.
inline void joinStrandedVillages(const Plan& plan,RoadNet& net,const JunctionSet& landings) {
    using Point=glm::dvec2;
    const auto count=net.roads.size();
    RoadComponents graph(net);
    std::vector<bool> reached(count),checked(count);
    const auto gate=[&](Point p) {
        if (const auto root=graph.rootAt(p)) reached[*root]=true;
    };
    for (const auto& f:plan.airfields()) gate(f.gate());
    for (const auto& h:plan.harbours()) gate(h.gate());
    const SiteClearance mask(plan.airfields(),plan.harbours(),65.);
    const auto& land=plan.island();
    const auto blocked=[&](Point p) {
        return mask.blocked(p,43.,35.) || plan.nearRail(p,32.) ||
               plan.waterReserved(p,21.) || land.shore(p)<15.;
    };
    const auto clear=[&](const std::vector<Point>& path) {
        if (path.size()<2) return false;
        double prior=land.ground(path.front());
        for (std::size_t k=1;k<path.size();++k) {
            const auto a=path[k-1],b=path[k];
            const double length=glm::distance(a,b);
            const int n=std::max(1,int(std::ceil(length/20.)));
            for (int j=1;j<=n;++j) {
                const auto p=glm::mix(a,b,double(j)/n);
                const double h=land.ground(p);
                if (blocked(p) || h<1. || std::abs(h-prior)>.14*length/n) return false;
                prior=h;
            }
        }
        return true;
    };
    for (std::size_t index=0;index<count;++index) {
        const auto root=graph.root(index);
        const auto town=net.roads[index].town;
        if (reached[root] || checked[root] || std::size_t(town)>=plan.towns().size() || !plan.towns()[town].village) continue;
        checked[root]=true;
        const Point centre=plan.towns()[town].centre;
        std::vector<Point> exits;
        bool servesTown=false,onRail=false;
        struct Target { double distance; Point at; std::size_t road; };
        std::vector<Target> targets;
        for (std::size_t i=0;i<count;++i) {
            const auto& r=net.roads[i];
            const auto other=graph.root(i);
            if (other==root && std::size_t(r.town)<plan.towns().size()) {
                servesTown|=!plan.towns()[r.town].village;
                for (const auto& st:plan.railway().stations) onRail|=st.town==r.town;
            }
            if ((other!=root && !reached[other]) || r.slip || r.dirt || r.kind==RoadKind::Highway) continue;
            for (auto p:r.pts) {
                const double gap=glm::distance(p,centre);
                if (gap>24000. || landings.contains(JunctionKey(p))) continue;
                if (other==root) {
                    if (!blocked(p) && atGrade(net,i,p)) exits.push_back(p);
                } else targets.push_back({gap,p,i});
            }
        }
        if (exits.empty()) continue;
        std::stable_sort(targets.begin(),targets.end(),[](auto& a,auto& b){return a.distance<b.distance;});
        std::vector<Point> tried;
        std::vector<std::pair<Point,Point>> shores;
        for (const auto& target:targets) {
            if (tried.size()>=10) break;
            const auto b=target.at;
            if (std::any_of(tried.begin(),tried.end(),[&](Point q){return glm::distance(q,b)<420.;}) ||
                blocked(b) || !atGrade(net,target.road,b)) continue;
            tried.push_back(b);
            const auto a=*std::min_element(exits.begin(),exits.end(),[&](Point p,Point q){
                return glm::distance(p,b)<glm::distance(q,b);
            });
            if (glm::distance(a,b)<4.) continue;
            // Keep the new road on exact nodes. A successful route is
            // graded, noded and indexed along with all the other links.
            auto path=routeOverLand(land,a,b,[&](Point p){return blocked(p) ? 10000. : 0.;},.109,kCountryWind);
            if (!clear(path)) {
                if (path.empty()) shores.emplace_back(a,b);
                continue;
            }
            Road lane{RoadKind::Arterial,kCountryWidth,0.,-1,false,std::move(path),0,-1};
            lane.continental=true;
            net.roads.push_back(std::move(lane));
            reached[root]=true;
            break;
        }
        // A whole island town can share its village's otherwise isolated
        // grid. Leave tiny islets and settlements with other services alone.
        if (!reached[root] && servesTown && !onRail && plan.island().planetary())
            for (auto [a,b]:shores) if (strait::connect(plan,net,a,b)) {
                reached[root]=true;
                break;
            }
    }
}

}
