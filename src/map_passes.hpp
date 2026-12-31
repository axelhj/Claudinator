#pragma once

#include "plan.hpp"
#include "mountain_grade.hpp"

#include <algorithm>
#include <numeric>
#include <optional>

namespace town {

struct MapPass {
    std::size_t road;
    glm::dvec2 at;
    double metres,high,radius;
};

class MapPasses {
public:
    MapPasses()=default;
    // Keep the abbreviated plan private. No consumer can mistake an
    // atlas pass survey for a complete travel destination.
    static std::vector<MapPass> survey(const RegionFrame& frame,Survey* work) {
        return MapPasses(Plan(frame,{},work,Plan::Scope::Passes)).all;
    }
    explicit MapPasses(const Plan& plan) {
        const auto& roads=plan.roads().roads;
        for (std::size_t i=0;i<roads.size();++i) {
            const auto& road=roads[i];
            if (!mountainRoad(road) || road.pts.size()<3 || !plan.roadHasAccess(i)) continue;
            const auto& p=road.pts;
            const auto mid=p[p.size()/2];
            double length=0.,high=0.,radius=0.;
            for (std::size_t j=0;j<p.size();++j) {
                if (j) length+=glm::distance(p[j-1],p[j]);
                radius=std::max(radius,glm::distance(p[j],mid));
                if (j%6==0 || j+1==p.size()) high=std::max(high,plan.island().ground(p[j]));
            }
            all.push_back({i,mid,length,high,radius});
        }
        highest.resize(all.size());
        std::iota(highest.begin(),highest.end(),0);
        std::stable_sort(highest.begin(),highest.end(),[&](auto a,auto b){return all[a].high>all[b].high;});
    }

    const MapPass* cycle(glm::dvec2 player,bool high) {
        if (all.empty()) return nullptr;
        if (!high && (nearest.empty() || glm::distance(anchor,player)>20000.)) {
            anchor=player;
            nearest=highest;
            std::stable_sort(nearest.begin(),nearest.end(),[&](auto a,auto b){
                return glm::distance(all[a].at,player)<glm::distance(all[b].at,player);
            });
            next=0;
        }
        selected=high ? highest[peak++%highest.size()] : nearest[next++%nearest.size()];
        return &all[*selected];
    }

    const MapPass* under(glm::dvec2 p,double mpp) const {
        if (mpp>520.) return nullptr;
        double best=mpp*10.;
        const MapPass* found=nullptr;
        for (const auto& pass:all) {
            const double d=glm::distance(p,pass.at);
            if (d>=best) continue;
            best=d;
            found=&pass;
        }
        return found;
    }

    std::vector<MapPass> all;
    std::optional<std::size_t> selected;
private:
    std::vector<std::size_t> nearest,highest;
    glm::dvec2 anchor{};
    std::size_t next=0,peak=0;
};

}
