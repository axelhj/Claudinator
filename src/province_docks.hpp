#pragma once

#include "province_coast.hpp"
#include "iberian.hpp"
#include "province_path.hpp"
#include "rng.hpp"

namespace town::province {

inline std::optional<Point> coastline(const Survey& search,const terrain::Island& land,
                                      Point start,double angle) {
    Point end=start+Point(std::cos(angle),std::sin(angle))*42000.;
    if (!search.inside(end)) {
        const auto d=end-start;
        double hi=1.,lo=0.;
        for (int i=0;i<10;++i) {
            const double t=.5*(lo+hi);
            (search.inside(start+t*d) ? lo : hi)=t;
        }
        end=start+lo*d;
    }
    if (land.shore(end)>0.) return {};
    for (int i=0;i<18;++i) {
        const auto mid=.5*(start+end);
        (land.shore(mid)>0. ? start : end)=mid;
    }
    return start;
}

template<class Sample>
void littoral(const Plan& plan,const Sketch& s,terrain::Island& land,RoadNet& net,
              std::vector<Harbour>& ports,Sample sample) {
    Survey search(land,s,plan.airfields());
    unsigned added=0;
    for (const auto& t:s.settlements) {
        if (t.town<0 || land.shore(t.anchor)>68000.) continue;
        Rng r(rng::hash(t.id,0xC4A0));
        const double initial=r.uniform(0.f,6.283185f);
        const auto type=added==0 ? HarbourKind::Cargo : added==1 ? HarbourKind::Terminal : HarbourKind::Marina;
        for (int i=0;i<36;++i) {
            const auto p=coastline(search,land,t.anchor,initial+i*2.39996323);
            if (!p || glm::any(glm::greaterThan(glm::abs(*p-centre(s.key)),Point(span*.5-8700.)))) continue;
            if (std::any_of(ports.begin(),ports.end(),[&](const auto& h){return glm::distance(h.shore,*p)<14700.;}))
                continue;
            auto place=sample(*p,i<18 ? type : i<28 ? HarbourKind::Terminal : HarbourKind::Marina);
            if (!place) continue;
            auto& h=*place;
            if (iberian::suitable(plan,h)) {
                h.kind=HarbourKind::Iberian;
                h.halfWidth=108.;
                h.yardDepth=239.;
            }
            const auto approach=h.at(0.,-h.yardDepth-140.);
            if (glm::dot(t.anchor-approach,h.sea)>0. || !search.dry(approach,h.gate(),9.,30.)) continue;
            const auto path=search.route(t.anchor,approach,16.);
            if (path.size()<2) continue;
            std::vector<Point> road{path.front()};
            bool clear=true;
            for (std::size_t k=1;k<path.size();++k) {
                const auto a=path[k-1],b=path[k];
                if (!search.dry(a,b,13.,75.)) { clear=false;break; }
                const int n=std::max(1,int(std::ceil(glm::distance(a,b)/135.)));
                for (int j=1;j<=n;++j) road.push_back(j==n ? b : glm::mix(a,b,double(j)/n));
            }
            if (!clear) continue;
            road.push_back(h.gate());
            auto& link=net.roads.emplace_back(RoadKind::Arterial,h.terminal()?10.:7.,0.,-1,false,
                                              std::move(road),0,-1);
            link.continental=true;
            h.roadAccess=true;
            levelHarbour(land,h);
            if (h.iberian()) iberian::streets(h,net);
            ports.push_back(h);
            if (++added==4) return;
            break;
        }
    }
}

}
