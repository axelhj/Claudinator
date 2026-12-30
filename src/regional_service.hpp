#pragma once

#include "regional_distance.hpp"

namespace town::regional::running {

inline void add(const Plan& plan,LocalRail& net,Railway route,const Guide& path) {
    const auto id=int(net.lines.size());
    auto& line=net.lines.emplace_back();
    auto& r=line.route;
    r=std::move(route);
    const auto n=r.pts.size();
    line.firstStation=net.stations.size();
    line.mainOffset.assign(n,0.f);
    // The railway samples describe the route taken by stopping units.
    // Two tapered turnouts connect this loop to the through alignment.
    // The village is on the outside so passengers need not cross a rail.
    for (const auto& stop:r.stations) {
        const auto i=std::size_t(std::lround(stop.s/r.step));
        const auto side=r.normalAt(i)*double(stop.side);
        for (int j=-14;j<=14;++j) {
            const auto k=(i+n+j)%n;
            const double shift=7.6*(1.-glm::smoothstep(78.,305.,std::abs(j)*r.step));
            line.mainOffset[k]=float(-stop.side*shift);
            r.pts[k]+=side*shift;
        }
    }
    const auto cover=[&](Point a,Point b,double reach,const auto& f) {
        const auto lo=glm::min(a,b)-reach,hi=glm::max(a,b)+reach;
        const auto start=grid::cellAt(lo.x,lo.y),end=grid::cellAt(hi.x,hi.y);
        for (int z=start.z;z<=end.z;++z) for (int x=start.x;x<=end.x;++x)
            f(grid::key({x,z}));
    };
    for (std::size_t i=0;i<r.stations.size();++i) {
        const auto& st=r.stations[i];
        auto walk=path.stops[i].second.walk;
        walk.from=r.at(st.s)+r.dir(st.s)*27.+r.normal(st.s)*(5.94*st.side);
        walk.height=surfaceHeight(plan.island(),plan.roads(),walk.road,walk.to)
                    +kLayerLift*plan.roads().roads[walk.road].layer;
        cover(walk.from,walk.to,kRailIndexReach,[&](std::uint64_t key) {
            line.walks.emplace(key,net.stations.size());
            auto& ids=net.index[key];
            if (ids.empty() || ids.back()!=id) ids.push_back(id);
        });
        net.stations.push_back({{},id,st.town,false,-1,st.s,walk});
    }
    r.index.reserve(n/4);
    for (std::size_t i=0;i<n;++i) {
        const auto a=r.pts[i],b=r.pts[r.next(i)];
        line.lo=glm::min(line.lo,a);
        line.hi=glm::max(line.hi,a);
        cover(a,b,kRailIndexReach+8.,[&](std::uint64_t key) {
            r.index[key].push_back(std::uint32_t(i));
        });
    }
    for (const auto& item:r.index) {
        auto& ids=net.index[item.first];
        if (ids.empty() || ids.back()!=id) ids.push_back(id);
    }
}

// A platform can pinch the route near an airfield. In open country
// dropping the nearest village can leave a bad bend hundreds of
// kilometres away unchanged. Reroute the corridor in that case.
inline bool rejectStop(std::vector<Anchor>& stops,const Guide& path,Point blocked) {
    if (path.stops.size()<2) return false;
    const auto near=std::min_element(path.stops.begin(),path.stops.end(),[&](const auto& a,const auto& b) {
        return glm::distance(a.second.p,blocked)<glm::distance(b.second.p,blocked);
    });
    if (glm::distance(near->second.p,blocked)>22000.) return false;
    std::erase_if(stops,[&](const auto& s){return s.town==near->second.town;});
    return true;
}

inline void survey(const Plan& plan,LocalRail& net) {
    const auto& land=plan.island();
    if (!land.planetary()) return;
    const Reservations sites(plan);
    auto stops=platforms(plan,net,sites);
    unsigned variant=0;
    for (int attempt=0;attempt<6 && stops.size()>=2;++attempt) {
        auto path=fit(plan,stops,variant);
        if (path.stops.size()<2) { ++variant; continue; }
        Point blocked{};
        Railway r;
        if (route(land,sites,path,blocked) && resample(path,sites,r,blocked) && distinct(r,blocked)) {
            extendRide(land,sites,path,r);
            add(plan,net,std::move(r),path);
            return;
        }
        if (attempt>=2 || !rejectStop(stops,path,blocked)) ++variant;
    }
}

}
