#pragma once

#include "ridge_clearance.hpp"
#include "ridge_landings.hpp"

namespace town::mountain::ridge {

inline bool build(const Plan& plan,RoadNet& net,std::vector<bool>& access,const Site& site,double pitch,double gain,
                  const Railway* reserve=nullptr) {
    const auto& land=plan.island();
    const auto a=mouth(plan,site.a),b=mouth(plan,site.b);
    if (std::abs(a.height-b.height)>.096*glm::distance(a.p,b.p)) return false;
    Survey search(a.p,b.p,site.side,pitch,site.rescue ? site.width : 1250.,site.width,glm::distance(a.p,b.p)<7000.?3270.:1850.);
    Clearance clearance(plan,site,search,pitch);
    search.sample([&](Point p){return reserved(plan,p,reserve) ? -1. : land.ground(p);});
    const Point ends(a.height,b.height);
    return search.solve(a,b,gain,site.rescue,[&](const std::vector<Traverse>& path) {
        auto line=alignment(land,path);
        if (line.empty() || !clearance.clear(plan,line,reserve)) return false;
        Grade grade;
        std::vector<Viaduct> decks;
        for (int attempt=0;;++attempt) {
            grade=surveyGrade(land,line,ends,attempt>=3 ? .202 : .178);
            // Keep the rock face inside the terrain cut reach. Larger
            // embankments are only feasible where a deck spans the gap.
            if (grade.cut>73. || grade.fill>163.) return false;
            if (!site.rescue && grade.highest<std::max(a.height,b.height)+gain*.87) return false;
            decks=supports(land,line,grade,net.roads.size());
            const auto gaps=longSpans(decks);
            if (gaps.empty()) break;
            if (attempt>=5) return false;
            line=embed(land,line,grade,gaps);
            if (line.empty() || !clearance.clear(plan,line,reserve)) return false;
        }
        RoadNet::Box bounds;
        for (auto p:line) bounds.lo=glm::min(bounds.lo,p),bounds.hi=glm::max(bounds.hi,p);
        Road road{RoadKind::Collector,7.2,0.,-1,false,std::move(line),1,-1};
        road.continental=true;
        surveyedPass(road,ends,std::move(grade.profile));
        net.lo=glm::min(net.lo,bounds.lo);
        net.hi=glm::max(net.hi,bounds.hi);
        net.roads.push_back(std::move(road));
        net.bounds.push_back(bounds);
        for (auto& deck:decks) net.viaducts.push_back(std::move(deck));
        access.push_back(true);
        return true;
    });
}

inline void add(const Plan& plan,RoadNet& net,std::vector<bool>& access) {
    const auto ramps=anchors(plan);
    reconnect(plan,net,access,ramps,[&](const Site& site) {
        return build(plan,net,access,site,120.,0.);
    });
    const auto zones=summits(plan,ramps);
    for (const auto& candidates:zones) {
        int count=0,tries=0;
        for (const auto& summit:candidates) {
            for (const auto& site:approaches(plan,ramps,summit)) {
                if (++tries>21) break;
                const double pitch=summit.massif ? 119. : 147.;
                if (build(plan,net,access,site,pitch,summit.massif?565.:325.)) {
                    ++count;
                    break;
                }
            }
            if (count>=3 || tries>=21) break;
        }
    }
}

}
