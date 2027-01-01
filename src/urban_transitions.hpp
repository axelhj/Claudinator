#pragma once

#include "junction.hpp"
#include "urban_flyovers.hpp"

namespace town::flyovers {

inline void moveStationing(Viaduct& deck,double advance) {
    deck.s0+=advance;
    deck.s1+=advance;
    deck.a0+=advance;
    deck.a1+=advance;
    for (auto* arcs:{&deck.pylons,&deck.piers,&deck.junctions,&deck.under})
        for (auto& s:*arcs) s+=advance;
}

// In a tight group of junctions a flyover can run straight into the
// next ramp. Step down to an ordinary two-lane avenue for those blocks.
// Give both routes the same endpoint, keeping lane and grade continuity.
inline void avenue(RoadNet& net,std::size_t id,const std::vector<double>& crossings) {
    const auto& road=net.roads[id];
    const Path path(road);
    const auto& arc=path.arc;
    std::vector<bool> local(arc.size()-1);
    for (const double at:crossings) {
        const auto first=std::upper_bound(arc.begin(),arc.end(),at-138.);
        for (auto i=std::max<std::size_t>(1,first-arc.begin());i<arc.size() && arc[i-1]<at+138.;++i)
            local[i-1]=!overlaps(net,id,arc[i-1]+.01,arc[i]-.01);
    }
    std::vector<Road> parts;
    for (std::size_t i=0,end;i<local.size();i=end) {
        end=i+1;
        while (end<local.size() && local[end]==local[i]) ++end;
        const auto index=i ? net.roads.size()+parts.size()-1 : id;
        for (auto& deck:net.viaducts)
            if (deck.road==id && deck.s0>=arc[i]-.01 && deck.s1<=arc[end]+.01) {
                deck.road=index;
                moveStationing(deck,-arc[i]);
            }
        auto& part=parts.emplace_back(local[i] ? RoadKind::Arterial : RoadKind::Highway,
            local[i] ? 15. : road.width,0.,-1,false,
            std::vector<Point>(road.pts.begin()+i,road.pts.begin()+end+1),road.layer,road.town);
        part.continental=road.continental;
        part.intercity=!local[i];
        part.crosstown=local[i] || road.crosstown;
        part.grade=road.grade; // Rebuilt on the final sections by gradeRoads.
    }
    for (std::size_t i=0;i<parts.size();++i) {
        RoadNet::Box bounds;
        for (auto p:parts[i].pts) {
            bounds.lo=glm::min(bounds.lo,p);
            bounds.hi=glm::max(bounds.hi,p);
        }
        if (!i) {
            net.bounds[id]=bounds;
            net.roads[id]=std::move(parts[i]);
        } else {
            net.bounds.push_back(bounds);
            net.roads.push_back(std::move(parts[i]));
        }
    }
}

inline bool transitions(RoadNet& net,const Plan& plan,
                        std::span<const std::pair<std::size_t,Point>> terminals={}) {
    const auto& metro=plan.metro();
    if (!plan.frame().streaming || (metro.metros().empty() && terminals.empty())) return false;
    const auto count=net.roads.size();
    std::vector<std::vector<double>> local(count);
    // A motorway that ends at a diamond needs a two-way cross street
    // under the bridge. A divided median would block the far ramp pair.
    for (const auto& [road,p]:terminals)
        local[road].push_back(arcLength(net.roads[road],p));
    // Slip lanes are intentional on/off ramps. A through road that ends
    // at a city street has already left the controlled-access corridor.
    JunctionMap<std::size_t> at;
    for (std::size_t i=0;i<count;++i) {
        const auto& road=net.roads[i];
        if (road.slip) continue;
        for (auto p:road.pts) if (metro.tile(layoutAt(p))) {
            const auto [it,added]=at.try_emplace(JunctionKey(p),i);
            if (!added && it->second!=i) it->second=count;
        }
    }
    for (std::size_t i=0;i<count;++i) {
        const auto& road=net.roads[i];
        if (road.kind!=RoadKind::Highway) continue;
        double s=0.;
        for (std::size_t j=1;j+1<road.pts.size();++j) {
            s+=glm::distance(road.pts[j-1],road.pts[j]);
            const auto it=at.find(JunctionKey(road.pts[j]));
            if (it!=at.end() && it->second==count) local[i].push_back(s);
        }
    }
    const Survey survey(net,metro);
    for (const auto& ties:survey.ties) for (const auto& c:ties) {
        const auto& r=net.roads[c.road];
        if (r.kind!=RoadKind::Highway || overlaps(net,c.road,c.arc-.1,c.arc+.1)) continue;
        if (glm::distance(c.at,r.pts.front())>1. && glm::distance(c.at,r.pts.back())>1.)
            local[c.road].push_back(c.arc);
    }
    bool changed=false;
    for (std::size_t i=0;i<count;++i)
        if (!local[i].empty()) {
            avenue(net,i,local[i]);
            changed=true;
        }
    return changed;
}

} // namespace town::flyovers
