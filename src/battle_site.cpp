#include "battle_site.hpp"

#include "gen/cell.hpp"
#include "plan.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace battle {
namespace {
Point across(Point p) { return {-p.y,p.x}; }

struct District {
    grid::CellCoord cell;
    int count=0;
    double score=0.;
    Site site{};
};
}

std::optional<Site> locate(const town::Plan& plan) {
    if (!plan.frame().home() || plan.showcase()!=town::Showcase::None) return {};
    std::vector<int> strips;
    const auto& fields=plan.airfields();
    for (int i=0;i<int(fields.size());++i)
        if (fields[i].military) strips.push_back(i);
    if (strips.size()<2) return {};
    // Count permanent plots first. Only the best candidates need a
    // detailed building plan. Avoid the starting neighbourhood.
    std::map<std::uint64_t,District> districts;
    for (const auto& plot:plan.plots()) {
        if (plot.park || plot.square || plot.news || glm::length(plot.centre)<3500.) continue;
        const auto c=grid::cellAt(plot.centre.x,plot.centre.y);
        auto& d=districts[grid::key(c)];
        d.cell=c;
        ++d.count;
    }
    std::vector<District> choices;
    for (auto& [key,d]:districts) {
        if (d.count<8) continue;
        const auto at=grid::cellOrigin(d.cell)+grid::kCellSize*.5;
        auto& site=d.site;
        double penalty=1e12;
        for (auto a:strips) for (auto b:strips) {
            if (a>=b) continue;
            const auto v=fields[a].centre-at,w=fields[b].centre-at;
            const double da=glm::length(v),db=glm::length(w);
            // The final pair are the two additional airfields. Prefer
            // those bases unless one is well outside the district.
            const auto firstNew=strips[strips.size()-2];
            const double cost=(int(a<firstNew)+int(b<firstNew))*15000.+
                              std::max(da,db)+.3*std::min(da,db)+
                              5000.*(1.+glm::dot(v,w)/(da*db));
            if (cost<penalty) {
                penalty=cost;
                site.fields=da<db ? std::array{a,b} : std::array{b,a};
            }
        }
        const auto& land=plan.island();
        const double h=land.ground(at);
        double lo=h,hi=h,local=0.;
        for (int j=0;j<12;++j) {
            const Point dir(std::cos(j*.523599),std::sin(j*.523599));
            for (double r:{185.,600.}) {
                const double y=land.ground(at+dir*r);
                if (y<2.) continue;
                lo=std::min(lo,y);
                hi=std::max(hi,y);
                if (r<200.) local=std::max(local,std::abs(y-h));
            }
        }
        site.relief=hi-lo;
        d.score=std::min(24,d.count)*2.+std::min(55.,site.relief)+std::min(18.,local)*2.5-penalty*.0045;
        choices.push_back(d);
    }
    std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b){ return a.score>b.score; });
    for (auto& d:choices) {
        const auto plots=gen::planCell(plan,d.cell);
        auto& site=d.site;
        site.buildings=int(plots.size());
        for (auto& p:plots) {
            if (p.fuel || p.facility!=gen::Facility::None || p.walk.width<=0 ||
                (p.type!=gen::BuildingType::Victorian && p.type!=gen::BuildingType::Villa)) continue;
            const auto origin=grid::cellOrigin(d.cell)+Point(p.centre);
            const Point f(p.forward),r(f.y,-f.x),c(p.footprint.centre());
            site.centre=origin+r*c.x+f*c.y;
            site.approach=origin+Point(p.walk.at(1.))+f*(p.walk.verge+2.);
            for (int i=0;i<2;++i) {
                const auto& a=fields[site.fields[i]];
                site.aprons[i]=a.at(0.,a.apronFrom()+24.);
            }
            return site;
        }
    }
    return {};
}

Point Site::project(Point p,const std::array<Point,2>& bases) const {
    // The scenario origin is the eastern block at the opening contact.
    // Use full-sized assets. Compress the strategic map outside town,
    // leaving more space for formations on the streets near the front.
    constexpr Point origin(271.5266,394.1764);
    const auto axis=glm::normalize(aprons[1]-aprons[0]);
    const auto q=p-origin;
    const int i=q.x<0 ? 0 : 1;
    const auto end=bases[i]-origin;
    const double t=std::abs(q.x/end.x);
    const double side=q.y-t*end.y;
    const double ease=std::exp(-std::abs(q.x)/25.);
    const auto along=glm::mix(t*(aprons[i]-centre),axis*(q.x*46.),ease*(1.-std::min(1.,t)));
    return centre+along+across(axis)*(side*(17.+29.*std::exp(-glm::length(q)/25.)));
}
}
