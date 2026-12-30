#pragma once

#include "district_junctions.hpp"
#include "mountain_grade.hpp"
#include "road_bends.hpp"
#include "plan.hpp"

#include <algorithm>
#include <cmath>

namespace town::mountain {
using Point = glm::dvec2;

struct Site {
    Point start, end, side;
    double score;
    std::size_t parent;
    Point middle() const { return (start+end)*.5; }
};

inline bool steep(const terrain::Island& land, Point p, Point normal) {
    const double h = land.ground(p);
    for (double d : {-9.,9.})
        if (std::abs(land.ground(p+normal*d)-h) > .53*std::abs(d)) return true;
    return false;
}

// Sample a strip alongside an existing route. At each station choose how
// far to turn into the slope. Penalise climbs and abrupt changes of bearing
// so the route follows the contour instead of driving straight over a spur.
inline std::vector<Point> traverse(const terrain::Island& land, const Site& site,bool winding) {
    const double length = glm::distance(site.start,site.end);
    const int steps=int(std::ceil(length/(winding ? 36. : 54.)));
    const auto turns=bends(length,Rng(rng::hash(land.seed(),0xBC32,
        int(site.start.x),int(site.start.y),int(site.end.x),int(site.end.y))),kMountainBends);
    const double step = length/steps, pitch = step*.43;
    const int width=std::min(winding ? 44 : 30,steps);
    const auto at = [&](int i,int j) {
        return glm::mix(site.start,site.end,double(i)/steps) + site.side*(pitch*j);
    };
    struct Path {
        double cost = 1.e12, height = 0.;
        int previous = 0;
    };
    std::vector<Path> paths((steps+1)*width);
    paths[0] = {0.,land.ground(site.start),0};
    for (int i=1;i<=steps;++i) {
        const double t = double(i)/steps;
        // Steer the cost field. The line can leave that sweep to go
        // around a spur, rather than forcing a kink into a graded road.
        const double fade=glm::smoothstep(0.,126.,std::min(t,1.-t)*length);
        const double curve=winding ? 1.65*bendOffset(turns,t*length)/pitch : 0.;
        const double target=3.2*t*(1.-t)*(width-1)+fade*curve;
        const int room = std::min(i,steps-i);
        bool reached = false;
        for (int j=std::min(room*2,4);j<std::min(room*3+1,width);++j) {
            auto& current = paths[i*width+j];
            current.height = land.ground(at(i,j));
            if (current.height < 6.) continue;
            for (int k=std::max(0,j-3);k<=std::min(j+3,width-1);++k) {
                const auto& from = paths[(i-1)*width+k];
                if (from.cost >= current.cost) continue;
                const double grade = (current.height-from.height)/std::hypot(step,pitch*(j-k));
                if (std::abs(grade) > .122) continue;
                const double turn = i==1 ? 0. : j-2*k+from.previous;
                const double cost=from.cost+(winding ? .106 : .035)*(j-target)*(j-target)+
                                  .4*turn*turn+380.*grade*grade;
                if (cost >= current.cost) continue;
                current.cost = cost;
                current.previous = k;
                reached = true;
            }
        }
        if (!reached) return {};
    }
    std::vector<Point> line(steps+1);
    for (int i=steps,j=0;i>=0;--i) {
        line[i] = at(i,j);
        j = paths[i*width+j].previous;
    }
    // Corner cutting retains the exact junctions and the tangent at each.
    for (int k=0;k<2;++k) {
        std::vector<Point> smooth{line.front()};
        for (std::size_t i=1;i<line.size();++i) {
            smooth.push_back(glm::mix(line[i-1],line[i],.25));
            smooth.push_back(glm::mix(line[i-1],line[i],.75));
        }
        smooth.push_back(line.back());
        line = std::move(smooth);
    }
    return line;
}

inline bool usable(const Plan& plan, const std::vector<Point>& line) {
    if (line.empty()) return false;
    const auto& land = plan.island();
    double previous = land.ground(line.front()), shelf = 0., distance = 0.;
    const double reach = glm::distance(line.front(),line.back());
    const auto mid = (line.front()+line.back())*.5;
    const auto near = [&](Point centre, double room) {
        if (glm::distance(centre,mid)>reach*.7+room) return false;
        for (std::size_t k=1;k<line.size();++k)
            if (segmentDistance(centre,line[k-1],line[k])<room) return true;
        return false;
    };
    for (const auto& h : plan.hoods())
        if (near(h.centre,h.reach*1.30+82.)) return false;
    for (const auto& field : plan.airfields())
        if (near(field.centre,2600.) || field.covers(mid,reach*.7)) return false;
    for (const auto& port : plan.harbours())
        if (port.covers(mid,reach*.7+120.)) return false;
    const auto range=reach*.7+97.;
    for (const Track& farm : plan.tracksIn(mid-range,mid+range)) {
        if (near(farm.pts.front(),96.)) return false;
        // A later hillside cutting must not gouge a steep trench across
        // a surveyed farm lane. Check between the parcel corners too.
        if (glm::distance(mid,glm::clamp(mid,farm.lo,farm.hi))>reach*.7+25.) continue;
        for (std::size_t k=1;k<farm.pts.size();++k) {
            const auto a=farm.pts[k-1], b=farm.pts[k];
            const int n=std::max(1,int(std::ceil(glm::distance(a,b)/15.)));
            for (int j=1;j<=n;++j) if (near(glm::mix(a,b,double(j)/n),25.)) return false;
        }
    }
    for (std::size_t i=1;i<line.size();++i) {
        const auto a=line[i-1], b=line[i];
        const double length=glm::distance(a,b);
        const Point side((a.y-b.y)/length,(b.x-a.x)/length);
        if (i>1 && glm::dot(a-line[i-2],b-a) < .78*length*glm::distance(a,line[i-2])) return false;
        const int count=int(std::ceil(length/10.));
        for (int j=1;j<=count;++j) {
            const auto p=glm::mix(a,b,double(j)/count);
            if (plan.waterReserved(p,68.) || plan.nearRail(p,75.) ||
                plan.metro().tile(layoutAt(p)) || !plan.metro().roadsIn(layoutAt(p)).empty()) return false;
            const double h=land.ground(p);
            if (h<6. || std::abs(h-previous)>length/count*.178) return false;
            const double left=land.ground(p+side*9.), right=land.ground(p-side*9.);
            if (std::max(std::abs(left-h),std::abs(right-h))>4.65) return false;
            if (std::abs(left-right)>2.2) shelf += length/count;
            distance += length/count;
            previous=h;
        }
    }
    if (shelf < std::max(80.,distance*.083)) return false;
    // Keep both mouths at existing vertices. Nothing else may intersect
    // this pass, including the shoulder of an elevated motorway.
    const auto& net=plan.roads();
    for (std::size_t r=0;r<net.roads.size();++r) {
        if (!net.near(r,mid,reach*.7+100.)) continue;
        const auto& road=net.roads[r];
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1], b=road.pts[k];
            if (segmentDistance(mid,a,b)>reach*.7+100.) continue;
            for (std::size_t i=1;i<line.size();++i) {
                if (const auto cross=segmentCross(a,b,line[i-1],line[i]))
                    if (!(i==1 && cross->y<1.e-6) && !(i+1==line.size() && cross->y>1.-1.e-6)) return false;
                if (std::min(glm::distance(line[i],line.front()),glm::distance(line[i],line.back()))>46. &&
                    segmentDistance(line[i],a,b)<road.halfCorridor()+17.) return false;
            }
        }
    }
    return true;
}

inline void add(const Plan& plan, RoadNet& net, std::vector<bool>& access) {
    const auto& land=plan.island();
    std::array<std::vector<Site>,3> proposals;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if (!plan.roadHasAccess(i) || r.hood>=0 || r.kind!=RoadKind::Arterial || r.dirt || r.slip ||
            r.pts.size()<4 || r.width<7.) continue;
        const bool bridges=std::any_of(net.viaducts.begin(),net.viaducts.end(),[&](const auto& v){return v.road==i;});
        Point last(1.e12);
        for (std::size_t a=1;a+2<r.pts.size();++a) {
            const auto start=r.pts[a];
            if (glm::distance(start,last)<245.) continue;
            last=start;
            std::size_t before=a;
            for (double goal : {860.,1660.,2250.}) {
                std::size_t b=a+1;
                while (b+2<r.pts.size() && glm::distance(start,r.pts[b])<goal) ++b;
                if (before==b) continue;
                before=b;
                const auto end=r.pts[b], mid=(start+end)*.5;
                const double length=glm::distance(start,end), away=glm::length(mid);
                if (length<490. || length>2450. || away<5800.) continue;
                const auto axis=(end-start)/length;
                const auto straight=[&](std::size_t k) {
                    const auto d=r.pts[k+1]-r.pts[k-1];
                    return glm::dot(d,axis)>.85*glm::length(d);
                };
                if (!straight(a) || !straight(b)) continue;
                // A river crossing elsewhere along the same arterial is
                // harmless. Keep both junctions off decks and their ramps.
                if (bridges && (!atGrade(net,i,start) || !atGrade(net,i,end))) continue;
                const double h=land.ground(start), y=land.ground(end);
                if (std::min(h,y)<33. || std::abs(h-y)>.08*length) continue;
                const int zone=away<75000. ? 0 : away<650000. ? 1 : 2;
                for (double sign : {-1.,1.}) {
                    const auto normal=Point(-axis.y,axis.x)*sign;
                    const double offset=std::min(length*.29,385.);
                    const auto point=mid+normal*offset;
                    const double cross=land.ground(point+normal*64.)-land.ground(point-normal*64.);
                    if (std::abs(cross)<8. || std::abs(cross)>72.) continue;
                    if (steep(land,start,normal) || steep(land,end,normal)) continue;
                    // Favour real local relief over flat, elevated plateaux.
                    const double rise=std::abs(land.ground(point+normal*460.)-land.ground(point-normal*460.));
                    const double score=std::min(43.,std::abs(cross))+.021*std::min(h,y)+.003*length+
                                       .056*std::min(360.,rise);
                    proposals[zone].push_back({start,end,normal,score,i});
                }
            }
        }
    }
    RoadNet passes;
    std::vector<Point> built, joins;
    for (auto& list : proposals) {
        std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){ return a.score>b.score; });
        int tries=0, count=0;
        for (const auto& site : list) {
            if (std::any_of(built.begin(),built.end(),[&](Point p){return glm::distance(p,site.middle())<3180.;})) continue;
            if (++tries>275 || count>=26) break;
            auto points=traverse(land,site,true);
            if (!usable(plan,points)) {
                points=traverse(land,site,false);
                if (!usable(plan,points)) continue;
            }
            const Point ends(surfaceHeight(land,net,int(site.parent),site.start),
                             surfaceHeight(land,net,int(site.parent),site.end));
            if (std::abs(ends.y-ends.x)>.105*glm::distance(site.start,site.end)) continue;
            Road road{RoadKind::Collector,6.8,0.,-1,false,std::move(points),1,-1};
            road.continental=true;
            passes.roads.push_back(std::move(road));
            joins.push_back(ends);
            built.push_back(site.middle());
            ++count;
        }
    }
    gradeMountainRoads(passes,land,joins);
    for (auto& road : passes.roads) {
        RoadNet::Box bounds;
        for (auto p : road.pts) bounds.lo=glm::min(bounds.lo,p),bounds.hi=glm::max(bounds.hi,p);
        net.lo=glm::min(net.lo,bounds.lo);
        net.hi=glm::max(net.hi,bounds.hi);
        net.bounds.push_back(bounds);
        net.roads.push_back(std::move(road));
        access.push_back(true);
    }
}

}
