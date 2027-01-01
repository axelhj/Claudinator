#pragma once

#include "ridge_clearance.hpp"
#include "ridge_landings.hpp"

namespace town::mountain::ridge {

struct Pass {
    Road road;
    RoadNet::Box bounds;
    std::vector<Viaduct> decks;
    double burden;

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
    search.sample([&](Point p) {
        if (reserved(plan,p,reserve)) return -1.;
        // Wide surveys can step over a narrow rail or stream reserve
        // between two grid nodes. Keep the final pointwise check too.
        if (gain>=1000. && (plan.nearRail(p,155.) || plan.waterReserved(p,148.))) return -1.;
        return land.ground(p);
    });
    const Point ends(a.height,b.height);
    std::optional<Pass> result;
    int alternatives=0,candidates=0;
    search.solve(a,b,gain,site.rescue,[&](const std::vector<Traverse>& path) {
        // The next col usually shares both approaches with the last.
        // On a streamed landing, change the pair of foothills before
        // repeating a long climb through the same impassable rock.
        if (!result && plan.frame().streaming && ++candidates>4) return true;
        if (result && ++alternatives>3) return true;
        auto line=alignment(land,path);
        if (line.empty()) return false;
        Grade grade;
        std::vector<Viaduct> decks;
        for (int attempt=0;;++attempt) {
            grade=surveyGrade(land,line,ends,attempt>=3 ? .202 : .178,gain>=1000.);
            if (grade.cut>73. || grade.fill>163.) return false;
            if (!site.rescue && grade.highest<std::max(a.height,b.height)+gain*.87) return false;
            if (!clearance.clear(plan,line,grade,reserve)) return false;
            decks=supports(land,line,grade);
            const auto gaps=longSpans(decks);
            if (gaps.empty()) break;
            if (attempt>=5) return false;
            line=embed(land,line,grade,gaps);
            if (line.empty()) return false;
        }
        // Where a first summit requires long elevated sections, compare
        // a few nearby saddles. Keep the feasible route to an isolated
        // town if its valley offers no second way through.
        double length=0.;
        for (const auto& deck:decks) length+=deck.s1-deck.s0;
        // Weight each feature by its share of total travel. This lets
        // short crossings over deep ravines keep their piers.
        const double burden=std::max({length/.14,grade.tallMetres/.038,grade.deepMetres/.075})/grade.arc.back();
        const double cost=burden+.002*grade.fill;
        if (result && result->burden<=cost) return false;
        RoadNet::Box bounds;
        for (auto p:line) bounds.lo=glm::min(bounds.lo,p),bounds.hi=glm::max(bounds.hi,p);
        Road road{RoadKind::Collector,kPassWidth,0.,-1,false,std::move(line),1,-1};
        road.continental=true;
        surveyedPass(road,ends,std::move(grade.profile));
        result=Pass{std::move(road),bounds,std::move(decks),cost};
        return burden<=1.;
    });
    return result;
}

// If the first approach needs too much elevated road, try another
// approach to the same massif. Keep the best line when a summit
// has just one feasible ascent.
inline bool choose(std::optional<Pass>& best,std::optional<Pass> pass) {
    if (pass && (!best || pass->burden<best->burden)) best=std::move(pass);
    return best && best->burden<1.6;
}

inline void add(const Plan& plan,RoadNet& net,std::vector<bool>& access) {
    const auto ramps=anchors(plan);
    reconnect(plan,net,access,ramps,[&](const Site& site) {
        auto pass=propose(plan,site,120.,0.);
        // At an isolated village, a coarse survey can land every exit
        // inside the same obstacle. Shift the sample spacing before
        // giving up this pair of road ends. Both routes go through the
        // full grade, landing and clearance checks.
        if (!pass) pass=propose(plan,site,105.,0.);
        if (pass) pass->publish(net,access);
        return pass.has_value();
    });
    const auto zones=summits(plan,ramps);
    for (const auto& candidates:zones) {
        int count=0,tries=0;
        for (const auto& summit:candidates) {
            std::optional<Pass> best;
            for (const auto& site:approaches(plan,ramps,summit)) {
                if (++tries>21) break;
                // Resolve the narrower folds around the massif.
                const double pitch=summit.massif ? 85. : 147.;
                const double gain=summit.massif ? 565. : 325.;
                if (choose(best,propose(plan,site,pitch,gain))) break;
            }
            if (best) {
                best->publish(net,access);
                ++count;
            }
            if (count>=3 || tries>=21) break;
        }
    }
}

}
