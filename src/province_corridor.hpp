#pragma once

#include "province_path.hpp"
#include "province_routes.hpp"

namespace town::province {

// Estimate the earthwork that a capped grade would need on a given
// alignment. Carry each pending rise and fall across the next chord,
// so a long sustained climb is detected even if no single step looks
// severe. Working in metres makes the score independent of road width.
struct Exposure {
    double ceiling=0.,floor=0.,peak=0.,cost=0.;
    explicit Exposure(double h):ceiling(h),floor(h) {}
    double step(double length,double h,double limit) {
        ceiling=std::max(h,ceiling-limit*length);
        floor=std::min(h,floor+limit*length);
        const auto excess=std::max(ceiling-h,h-floor);
        peak=std::max(peak,excess);
        cost+=length*(1.+std::min(16.,excess*excess/1700.));
        return excess;
    }
    double score() const { return cost+peak*94.; }
};

inline void followValleys(const Survey& survey,std::vector<Point>& path,bool highway) {
    if (path.size()<15) return;
    const auto limit=gradeLimit(highway);
    std::vector<double> arc(path.size()),ground(path.size());
    ground[0]=survey.height(path[0]);
    Exposure total(ground[0]);
    std::vector<std::pair<double,double>> rises;
    for (std::size_t k=1;k<path.size();++k) {
        const double length=glm::distance(path[k],path[k-1]);
        arc[k]=arc[k-1]+length;
        ground[k]=survey.height(path[k]);
        if (total.step(length,ground[k],limit)<32.) continue;
        if (rises.empty() || rises.back().second+14800.<arc[k]) rises.emplace_back(arc[k],arc[k]);
        else rises.back().second=arc[k];
    }
    for (auto [start,end]:rises) {
        const auto lo=std::lower_bound(arc.begin(),arc.end(),std::max(0.,start-7200.));
        const auto hi=std::lower_bound(arc.begin(),arc.end()-1,end+7200.);
        const auto first=std::size_t(lo-arc.begin()),last=std::size_t(hi-arc.begin());
        const auto length=arc[last]-arc[first];
        if (length<6400. || glm::distance(path[first],path[last])<length*.92) continue;
        const auto normal=side(glm::normalize(path[last]-path[first]));
        const auto amplitude=std::min(8400.,length*.185);
        // A single arc can avoid one spur but hit a spur extending from
        // the other side. If the best arc still needs major earthworks,
        // try reverse curves with matching tangents at each end.
        struct Bend { double strength; bool reverse=false; };
        const auto position=[&](std::size_t k,Bend bend) {
            if (k==first || k==last) return path[k];
            const auto angle=(arc[k]-arc[first])/length*3.141592653589793;
            const auto v=std::sin(angle);
            const auto shift=bend.strength*amplitude*v*v;
            return path[k]+normal*(bend.reverse ? shift*.64*std::sin(2.*angle) : shift);
        };
        double best=1.e30,peak=1.e30;
        Bend choice{};
        constexpr Bend bends[]={{0.},{-.46},{.46},{-1.},{1.},{-.46,true},{.46,true},{-1.,true},{1.,true}};
        for (auto bend:bends) {
            if (bend.reverse && !choice.reverse && peak<60.) break;
            Exposure risk(ground[first]);
            bool clear=true;
            auto p=path[first];
            for (auto k=first+1;k<=last;++k) {
                const auto q=position(k,bend);
                if (bend.strength && !survey.inside(q)) { clear=false; break; }
                risk.step(glm::distance(p,q),bend.strength ? survey.height(q) : ground[k],limit);
                if (risk.score()+glm::distance(q,path[last])>best) { clear=false; break; }
                p=q;
            }
            if (!clear || risk.score()>=best) continue;
            if (bend.strength) for (auto k=first+1;k<=last;++k)
                if (!survey.dry(position(k-1,bend),position(k,bend),highway ? 14. : 9.,145.)) {
                    clear=false;
                    break;
                }
            if (clear) { choice=bend; best=risk.score(); peak=risk.peak; }
            if (clear && risk.peak<8.) break;
        }
        if (choice.strength) for (auto k=first+1;k<last;++k) path[k]=position(k,choice);
    }
}

}
