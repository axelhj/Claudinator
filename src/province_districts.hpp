#pragma once

#include "plan.hpp"
#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace town {

// The province survey already chose a dry centre and placed its market.
// Grow contiguous, streamable districts from there. No global capital
// search or macroscopic route search is needed when a window moves.
struct ProvinceDistricts {
    using Point=province::Point;
    using Key=province::Key;

    const Plan& plan;
    MetroLayout& layout;

    bool road(Point a,Point b,std::size_t city,MetroRoadKind kind) {
        const double length=glm::distance(a,b);
        const auto& land=plan.island();
        const int steps=std::max(1,int(std::ceil(length/58.)));
        const auto rise=length*(kind==MetroRoadKind::Ring ? kMetroHighwayGrade : kMetroArterialGrade)/steps;
        double previous=0.;
        for (int i=0;i<=steps;++i) {
            const auto p=glm::mix(a,b,double(i)/steps);
            const auto* tile=layout.tile(layoutAt(p));
            const double h=land.ground(p);
            if (!tile || tile->metro!=city || land.shore(p)<150. || land.reservesWater(p,24.) ||
                plan.onAirfield(p,42.) || h<2. || (i && std::abs(previous-h)>rise)) return false;
            previous=h;
        }
        const Key lo=layoutAt(glm::min(a,b)),hi=layoutAt(glm::max(a,b));
        const auto id=layout.roads_.size();
        layout.roads_.push_back({a,b,kind,city});
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            layout.roadIndex_[grid::pack(x,z)].push_back(id);
        return true;
    }

    void bypass(const Metro& m,std::size_t index,const province::Bypass& rings) {
        const auto& inner=rings.inner;
        for (std::size_t i=0;i<inner.size();++i)
            road(m.centre+inner[i],m.centre+inner[(i+1)%inner.size()],index,MetroRoadKind::Arterial);
        const auto& outer=rings.outer;
        for (std::size_t i=0;i<outer.size();++i) {
            const Point a=m.centre+outer[i],b=m.centre+outer[(i+1)%outer.size()];
            const auto kind=m.population>=250000 ? MetroRoadKind::Ring : MetroRoadKind::Arterial;
            if (!road(a,b,index,kind) || (i%3)) continue;
            const auto direction=glm::normalize(a-m.centre);
            road(m.centre+direction*1280.,a,index,MetroRoadKind::Arterial);
            road(a,m.centre+direction*(m.radius*.89),index,MetroRoadKind::Arterial);
        }
    }

    static District use(double distance,double sector,std::uint64_t id,double grade) {
        if (distance<.28) return id%4 ? District::Midtown : District::Commercial;
        if (distance<.44) return id%5 ? District::InnerResidential : District::Midtown;
        const bool works=std::cos(sector)>.48 && grade<.078;
        if (works && distance<.9) return distance<.69 ? District::Commercial : District::Industrial;
        if (distance<.61 && id%3) return District::InnerResidential;
        return id%5 && grade<.095 ? District::Suburb : District::Upscale;
    }

    void add(const province::Settlement& s,const std::vector<province::Settlement>& neighbours) {
        const auto& land=plan.island();
        if (s.population<12500 || s.town<0) return;
        const Key root=layoutAt(s.centre);
        if (layout.tile(root)) return;
        const auto index=layout.metros_.size();
        const double reach=s.bypass.radius;
        layout.seed_=plan.seed();
        auto& m=layout.metros_.emplace_back(s.town,s.population,s.centre,reach,
            std::vector<Point>{s.centre},urbanAreas(plan.seed(),s.centre,reach));
        const double phase=s.bypass.industrialBearing;
        const auto central=land.jungle() || s.population>=60000 ? District::Downtown : District::InnerResidential;
        layout.districts_.emplace(grid::pack(root.x,root.y),DistrictTile{root,index,central});
        std::vector<Key> queue{root};
        std::unordered_set<std::uint64_t> seen{grid::pack(root.x,root.y)};
        const auto limit=std::size_t(land.jungle() ? 4 : s.population<60000 ? 5 : 172);
        for (std::size_t next=0;next<queue.size() && queue.size()<limit;++next) {
            for (const Key step:{Key(0,1),Key(-1,0),Key(0,-1),Key(1,0)}) {
                const Key cell=queue[next]+step;
                const auto key=grid::pack(cell.x,cell.y);
                if (!seen.insert(key).second || layout.tile(cell)) continue;
                const Point p=layoutCentre(cell),d=p-s.centre;
                const auto out=glm::length(d);
                if (out>reach+.42*kLayoutSize || !plan.bounds().contains(grid::cellAt(p.x,p.y)) ||
                    land.shore(p)<175. || plan.onAirfield(p,620.) || land.massif().reserves(p,kLayoutSize*.71)) continue;
                const auto other=std::any_of(neighbours.begin(),neighbours.end(),[&](const auto& t) {
                    if (s.id==t.id || t.town<0) return false;
                    return glm::distance(p,t.centre)<std::max(1970.,out*.87);
                });
                if (other) continue;
                const auto grade=slopeAt(land,p);
                const auto salt=rng::hash(s.id,cell.x,cell.y);
                const auto sector=std::atan2(d.y,d.x)-phase;
                if (grade>.175 || land.reservesWater(p,110.) || (out>reach*.68 && salt%14==1)) {
                    const auto reserve=grade>.11 ? ReserveUse::Woodland : land.reservesWater(p,110.)
                        ? ReserveUse::River : ReserveUse::Fields;
                    layout.reserves_.try_emplace(key,reserve);
                    continue;
                }
                auto district=use(out/reach,sector,salt,grade);
                if (land.jungle() || s.population<60000) district=District::Suburb;
                if (m.population>=320000 && out>reach*.36 && out<reach*.69 &&
                    m.centres.size()<(m.population>=760000 ? 4u : 2u) && grade<.08 &&
                    std::none_of(m.centres.begin(),m.centres.end(),[&](Point q){return glm::distance(q,p)<4200.;})) {
                    m.centres.push_back(p);
                    district=District::Downtown;
                }
                layout.districts_.emplace(key,DistrictTile{cell,index,district});
                queue.push_back(cell);
                if (queue.size()>=limit) break;
            }
        }
        bypass(m,index,s.bypass);
    }
};

}
