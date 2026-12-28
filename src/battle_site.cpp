#include "battle_site.hpp"

#include "gen/cell.hpp"
#include "plan.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace battle {
namespace {
// Dry-land openings from five different Battle seeds. The coordinates
// align the first direct airstrike with an actual building. No shots are
// scripted here. The corresponding Lua turns must produce those impacts.
constexpr Opening openings[kFronts]={
    {9,485,509,{271.5266,394.1764}},
    {175,484,485,{627.9816,425.4472}},
    {67,552,554,{274.5148,404.0845}},
    {184,694,697,{717.6051,504.2328}},
    {126,574,576,{627.7638,397.9142}},
};

Point across(Point p) { return {-p.y,p.x}; }

struct District {
    grid::CellCoord cell;
    int count=0;
    double score=0.;
    Site site{};
};
}

std::vector<Site> locateAll(const town::Plan& plan) {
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
        site.centre=at;
        site.relief=hi-lo;
        d.score=std::min(24,d.count)*2.+std::min(55.,site.relief)+std::min(18.,local)*2.5-penalty*.0045;
        choices.push_back(d);
    }
    std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b){ return a.score>b.score; });
    std::vector<Site> fronts;
    // Keep the original showcase district. Spread subsequent engagements
    // around the home region, within earshot and on different bearings.
    // Relax spacing only if this seed has too few developed districts.
    for (const double spacing : {6200.,3800.,1800.,600.}) {
      while (fronts.size()<kFronts) {
        District* best=nullptr;
        double high=-1e30;
        for (auto& candidate:choices) {
            if (!candidate.count) continue;
            const auto p=candidate.site.centre;
            if (fronts.empty()) { best=&candidate; break; }
            const double range=glm::distance(p,fronts.front().centre);
            if (range>26500. && spacing>2000.) continue;
            double gap=1e10, bearing=2.;
            for (const auto& other:fronts) {
                gap=std::min(gap,glm::distance(p,other.centre));
                bearing=std::min(bearing,1.-glm::dot(glm::normalize(p),glm::normalize(other.centre)));
            }
            if (gap<spacing+350.) continue;
            const double score=candidate.score+std::min(12000.,gap)*.004+85.*bearing
                              -std::max(0.,glm::length(p)-20000.)*.01;
            if (score>high) { high=score; best=&candidate; }
        }
        if (!best) break;
        auto& d=*best;
        d.count=0;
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
            // Shared runways always belong to the same team. Draw their
            // garrison once even if they service several engagements.
            if (!fronts.empty()) {
                double cost=1e30;
                for (auto a:strips) for (auto b:strips) {
                    if (a==b || std::any_of(fronts.begin(),fronts.end(),[&](const Site& old){
                        return old.fields[0]==b || old.fields[1]==a;
                    })) continue;
                    const auto v=fields[a].centre-site.centre,w=fields[b].centre-site.centre;
                    const auto score=glm::length(v)+glm::length(w)+5500.*glm::dot(glm::normalize(v),glm::normalize(w));
                    if (score<cost) { cost=score; site.fields={a,b}; }
                }
            }
            for (int i=0;i<2;++i) {
                const auto& a=fields[site.fields[i]];
                site.aprons[i]=a.at(0.,a.apronFrom()+24.);
                for (const auto& old:fronts)
                    if (old.fields[i]==site.fields[i]) site.staff[i]=false;
            }
            site.opening=openings[fronts.size()];
            fronts.push_back(site);
            break;
        }
      }
      if (fronts.size()==kFronts) break;
    }
    return fronts;
}

std::optional<Site> locate(const town::Plan& plan) {
    auto fronts=locateAll(plan);
    if (fronts.empty()) return std::nullopt;
    return fronts.front();
}

Point Site::project(Point p,const std::array<Point,2>& bases) const {
    // Use full-sized assets. Compress the strategic map outside town,
    // leaving more space for formations on the streets near the front.
    const auto origin=opening.origin;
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
