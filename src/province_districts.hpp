#pragma once

#include "plan.hpp"
#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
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

    static double radius(int population,bool tropical) {
        if (tropical) return std::clamp(std::sqrt(double(population))*5.2,820.,2020.);
        return std::clamp(std::sqrt(double(population))*(population>=600000 ? 14. : 11.6),1200.,16300.);
    }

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

    // Leave the market, campuses and station approaches to the street
    // planner. Outside that core, short chords follow the contour and
    // meet the district collectors at their actual crossings.
    void bypass(const Metro& m,std::size_t index,double phase) {
        if (m.radius<3800.) return;
        // An inner boulevard joins radial streets before the suburban
        // motorway takes over. Its second crossing gives a through route
        // the option of passing above the business quarter safely.
        if (m.radius>=5100.) {
            const double distance=std::clamp(m.radius*.215,1590.,3600.);
            const int count=std::clamp(int(4.*distance/840.),12,18);
            const auto corner=[&](int i) {
                const double angle=phase+2.*std::numbers::pi*(i%count+.4)/count;
                const double r=distance*(1.+.082*std::sin(3.*angle+phase)+.045*std::cos(5.*angle));
                return m.centre+Point(std::cos(angle),std::sin(angle))*r;
            };
            for (int i=0;i<count;++i) road(corner(i),corner(i+1),index,MetroRoadKind::Arterial);
        }
        const double reach=m.radius*.63;
        const int sectors=std::clamp(int(4.*reach/1000.),12,36);
        const auto ringPoint=[&](int i) {
            const double angle=phase+2.*std::numbers::pi*(i%sectors)/sectors;
            const auto ray=Point(std::cos(angle),std::sin(angle));
            return m.centre+ray*(reach*(1.+.094*std::sin(3.*angle)+.056*std::sin(5.*angle+phase)));
        };
        for (int i=0;i<sectors;++i) {
            const Point a=ringPoint(i),b=ringPoint(i+1);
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
        const double reach=radius(s.population,land.jungle());
        layout.seed_=plan.seed();
        auto& m=layout.metros_.emplace_back(s.town,s.population,s.centre,reach,
            std::vector<Point>{s.centre},urbanAreas(plan.seed(),s.centre,reach));
        const double phase=Rng(rng::hash(s.id,0xC19)).uniform(0.f,6.283185f);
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
        bypass(m,index,phase);
    }
};

} // namespace town
