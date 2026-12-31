#pragma once

#include "ridge_clearance.hpp"
#include "ridge_landings.hpp"

namespace town::mountain::ridge {

struct Pass {
    Road road;
    RoadNet::Box bounds;
    std::vector<Viaduct> decks;

    void publish(RoadNet& net,std::vector<bool>& access) {
        net.lo=glm::min(net.lo,bounds.lo);
        net.hi=glm::max(net.hi,bounds.hi);
        for (auto& deck:decks) {
            deck.road=net.roads.size();
            net.viaducts.push_back(std::move(deck));
        }
        net.roads.push_back(std::move(road));
        net.bounds.push_back(bounds);
        access.push_back(true);
    }
};

inline std::optional<Pass> propose(const Plan& plan,const Site& site,double pitch,double gain,
                                   const Railway* reserve=nullptr) {
    const auto& land=plan.island();
    const auto a=mouth(plan,site.a),b=mouth(plan,site.b);
    if (std::abs(a.height-b.height)>.096*glm::distance(a.p,b.p)) return {};
    Survey search(a.p,b.p,site.side,pitch,site.rescue ? site.width : 1250.,site.width,glm::distance(a.p,b.p)<7000.?3270.:1850.);
    Clearance clearance(plan,site,search,pitch);
    search.sample([&](Point p){return reserved(plan,p,reserve) ? -1. : land.ground(p);});
    const Point ends(a.height,b.height);
    std::optional<Pass> result;
    search.solve(a,b,gain,site.rescue,[&](const std::vector<Traverse>& path) {
        auto line=alignment(land,path);
        if (line.empty() || !clearance.clear(plan,line,reserve)) return false;
        Grade grade;
        std::vector<Viaduct> decks;
        for (int attempt=0;;++attempt) {
            grade=surveyGrade(land,line,ends,attempt>=3 ? .202 : .178);
            if (grade.cut>73. || grade.fill>163.) return false;
            if (!site.rescue && grade.highest<std::max(a.height,b.height)+gain*.87) return false;
            decks=supports(land,line,grade);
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
        result=Pass{std::move(road),bounds,std::move(decks)};
        return true;
    });
    return result;
}

inline void add(const Plan& plan,RoadNet& net,std::vector<bool>& access) {
    const auto ramps=anchors(plan);
    reconnect(plan,net,access,ramps,[&](const Site& site) {
        auto pass=propose(plan,site,120.,0.);
        if (pass) pass->publish(net,access);
        return pass.has_value();
    });
    const auto zones=summits(plan,ramps);
    for (const auto& candidates:zones) {
        int count=0,tries=0;
        for (const auto& summit:candidates) {
            for (const auto& site:approaches(plan,ramps,summit)) {
                if (++tries>21) break;
                const double pitch=summit.massif ? 119. : 147.;
                if (auto pass=propose(plan,site,pitch,summit.massif?565.:325.)) {
                    pass->publish(net,access);
                    ++count;
                    break;
                }
            }
            if (count>=3 || tries>=21) break;
        }
    }
}

}
