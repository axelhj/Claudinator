#pragma once

#include "plan.hpp"
#include "city_mix.hpp"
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
    RoadNet& net;

    bool road(Point a,Point b,std::size_t city,MetroRoadKind kind,bool publish=true) {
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
        if (publish) publishRoad(a,b,city,kind);
        return true;
    }

    void publishRoad(Point a,Point b,std::size_t city,MetroRoadKind kind) {
        const Key lo=layoutAt(glm::min(a,b)),hi=layoutAt(glm::max(a,b));
        const auto id=layout.roads_.size();
        layout.roads_.push_back({a,b,kind,city});
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            layout.roadIndex_[grid::pack(x,z)].push_back(id);
    }

    // Keep the radial junctions on their surveyed positions. A common
    // tangent on both sides of each vertex eases long ring-road corners
    // without cutting across a river, a district boundary or an airfield.
    std::vector<Point> ringArc(const std::vector<Point>& line,std::size_t city) {
        const auto n=line.size()-1;
        const bool closed=line.front()==line.back();
        std::vector<Point> points;
        for (std::size_t i=0;i<=n;++i) {
            const auto p=line[i];
            if (!closed && (!i || i==n)) {
                points.push_back(p);
                continue;
            }
            const auto back=p-line[i ? i-1 : n-1],ahead=line[i<n ? i+1 : 1]-p;
            const auto a=glm::length(back),b=glm::length(ahead);
            const auto in=back/a,out=ahead/b,through=.5*(in+out);
            // Change the length of one corner at a time. A cliff by
            // this exit must not square off the rest of the beltway.
            const auto before=points.size();
            for (double reach:{920.,470.,220.,112.,58.}) {
                const double r=std::min({reach,.44*a,.44*b});
                const int steps=std::max(5,int(std::ceil(r/26.)));
                std::vector<Point> bend;
                for (int j=-steps;j<=steps;++j) {
                    const double t=double(std::abs(j))/steps,u=1.-t;
                    const auto axis=j<0 ? in : out;
                    const auto q=p+(axis+(through-axis)*(u*u))*(j<0 ? -r*t : r*t);
                    if (j>-steps && !road(bend.back(),q,city,MetroRoadKind::Ring,false)) break;
                    bend.push_back(q);
                }
                if (int(bend.size())!=steps*2+1) continue;
                points.insert(points.end(),bend.begin()+(i ? 0 : steps),bend.end()-(i<n ? 0 : steps));
                break;
            }
            if (points.size()==before) points.push_back(p);
        }
        return points;
    }

    void corridor(std::vector<Point> line,bool express,std::size_t city) {
        if (express && line.size()>2) line=ringArc(line,city);
        Road route{express ? RoadKind::Highway : RoadKind::Arterial,express ? kHighwayWidth : 15.,
                   0.,-1,false,{line.front()},0,-1};
        route.continental=route.crosstown=true;
        route.intercity=express;
        for (std::size_t j=1;j<line.size();++j) {
            const auto a=line[j-1],b=line[j];
            const int n=int(std::ceil(glm::distance(a,b)/38.));
            for (int k=1;k<n;++k) route.pts.push_back(glm::mix(a,b,double(k)/n));
            route.pts.push_back(b);
        }
        net.roads.push_back(std::move(route));
    }

    // Keep the crossing and the length needed by all four ramps together,
    // even where a tile boundary runs through the middle of the junction.
    void radial(const Metro& m,std::size_t index,Point a,bool express) {
        const auto dir=glm::normalize(a-m.centre);
        const auto inner=m.centre+dir*1280.,outer=m.centre+dir*(m.radius*.89);
        const auto kind=MetroRoadKind::Arterial;
        const bool in=road(inner,a,index,kind,!express);
        const bool out=road(a,outer,index,kind,!express);
        if (!express || (!in && !out)) return;
        std::vector<Point> points;
        if (in) {
            const auto p=a-dir*std::min(530.,glm::distance(inner,a)*.7);
            publishRoad(inner,p,index,kind);
            points.push_back(p);
        }
        points.push_back(a);
        if (out) {
            const auto p=a+dir*std::min(530.,glm::distance(outer,a)*.7);
            publishRoad(p,outer,index,kind);
            points.push_back(p);
        }
        corridor(std::move(points),false,index);
    }

    void bypass(const Metro& m,std::size_t index,const province::Bypass& rings) {
        const auto& inner=rings.inner;
        for (std::size_t i=0;i<inner.size();++i)
            road(m.centre+inner[i],m.centre+inner[(i+1)%inner.size()],index,MetroRoadKind::Arterial);
        const auto n=rings.outer.size();
        if (!n) return;
        const auto at=[&](std::size_t i){return m.centre+rings.outer[i%n];};
        const bool express=m.population>=250000;
        const auto kind=express ? MetroRoadKind::Ring : MetroRoadKind::Arterial;
        std::vector<bool> open(n);
        std::size_t start=1;
        for (std::size_t i=0;i<n;++i) {
            open[i]=road(at(i),at(i+1),index,kind,!express);
            if (!open[i]) start=i+1;
        }
        // One continuous highway per unbroken arc. The street generator
        // now sees the entire corridor, ramps and decks before laying lanes.
        for (std::size_t i=start;express && i<start+n;) {
            if (!open[i%n]) { ++i; continue; }
            std::vector<Point> points{at(i)};
            do { points.push_back(at(++i)); } while (i<start+n && open[i%n]);
            // Where a river, airfield or hillside interrupts the loop,
            // return the last blocks to the district network. Ordinary
            // streets can meet the avenue clear of the motorway setback.
            if (points.front()!=points.back()) {
                const auto end=[&](Point& tip,Point next) {
                    const auto split=glm::mix(tip,next,std::min(.28,480./glm::distance(tip,next)));
                    // This is an exact subset of the already surveyed
                    // expressway. Keep the shared terminal even if a
                    // fresh set of sample positions would differ.
                    publishRoad(tip,split,index,MetroRoadKind::Arterial);
                    tip=split;
                };
                end(points.front(),points[1]);
                end(points.back(),points[points.size()-2]);
            }
            corridor(std::move(points),true,index);
        }
        for (std::size_t i=0;i<n;i+=3)
            if (open[i]) radial(m,index,at(i),express && open[(i+n-1)%n]);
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
        const bool gridCity=!land.jungle() && continuousGrid(s.id,s.population);
        if (gridCity) m.areas.clear();
        const double phase=s.bypass.industrialBearing;
        const CityMix character(s.id,s.population);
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
                if (grade>.175 || land.reservesWater(p,110.) || (!gridCity && out>reach*.68 && salt%14==1)) {
                    const auto reserve=grade>.11 ? ReserveUse::Woodland : land.reservesWater(p,110.)
                        ? ReserveUse::River : ReserveUse::Fields;
                    layout.reserves_.try_emplace(key,reserve);
                    continue;
                }
                auto district=character.use(out/reach,sector,salt,grade);
                if (land.jungle() || s.population<60000) district=District::Suburb;
                if (district!=District::Industrial && out>reach*.36 && out<reach*.69 &&
                    int(m.centres.size())<character.centres && grade<.08 &&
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
