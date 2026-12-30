#pragma once

#include "mountain_grade.hpp"
#include "mountain_corridor.hpp"
#include "ridge_routes.hpp"
#include "province_passes.hpp"
#include "road_bends.hpp"
#include "plan.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace town::mountain {
using Point = glm::dvec2;

struct Site {
    Point start, end, side;
    double score;
    std::size_t parent;
    bool broad;
    std::size_t first, last;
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
inline std::vector<Point> traverse(const Plan& plan,const Site& site) {
    const auto& land=plan.island();
    const double length = glm::distance(site.start,site.end);
    const int steps=int(std::ceil(length/(site.broad ? 30. : 36.)));
    const double step = length/steps, pitch = step*(site.broad ? .80 : .43);
    const int width=std::min(Corridor::maxWidth,steps);
    Corridor corridor(site.start,site.end,site.side,step,pitch,width,steps);
    if (!corridor.clear(plan)) return {};
    const auto turns=bends(length,Rng(rng::hash(land.seed(),0xBC32,
        int(site.start.x),int(site.start.y),int(site.end.x),int(site.end.y))),kMountainBends);
    const auto at = [&](int i,int j) {
        return glm::mix(site.start,site.end,double(i)/steps) + site.side*(pitch*j);
    };
    const auto& parent=plan.roads().roads[site.parent].pts;
    // Keep at least 28 degrees from each approaching leg. Shallower
    // angles produce a long seam where the two road meshes overlap.
    const auto meets=[&](std::size_t k,Point branch) {
        const auto axis=glm::normalize(branch-parent[k]);
        for (auto v:{parent[k-1],parent[k+1]}) {
            const auto leg=v-parent[k];
            if (std::abs(glm::dot(leg,axis))>.88*glm::length(leg)) return false;
        }
        return true;
    };
    struct Path {
        double cost = 1.e12, height = 0.;
        int previous = 0;
    };
    const std::array<double,4> run{step,std::hypot(step,pitch),std::hypot(step,2.*pitch),std::hypot(step,3.*pitch)};
    std::vector<Path> paths((steps+1)*width);
    Corridor::Mask reached=1;
    paths[0] = {0.,land.ground(site.start),0};
    for (int i=1;i<=steps;++i) {
        const double t = double(i)/steps;
        // Steer the cost field. The line can leave that sweep to go
        // around a spur, rather than forcing a kink into a graded road.
        const double fade=glm::smoothstep(0.,126.,std::min(t,1.-t)*length);
        const double curve=1.65*bendOffset(turns,t*length)/pitch;
        const double target=3.2*t*(1.-t)*(width-1)+fade*curve;
        auto choices=corridor.candidates(i,reached,target);
        reached=0;
        for (;choices;choices&=choices-1) {
            const int j=std::countr_zero(choices);
            if ((i==1 && !meets(site.first,at(i,j))) || (i==steps-1 && !meets(site.last,at(i,j)))) continue;
            auto& current = paths[i*width+j];
            current.height = land.ground(at(i,j));
            if (current.height < 6.) continue;
            for (int k=std::max(0,j-3);k<=std::min(j+3,width-1);++k) {
                const auto& from = paths[(i-1)*width+k];
                if (from.cost >= current.cost) continue;
                const double grade = (current.height-from.height)/run[std::abs(j-k)];
                if (std::abs(grade) > .122) continue;
                const double turn = i==1 ? 0. : j-2*k+from.previous;
                const double cost=from.cost+.106*(j-target)*(j-target)+
                                  .4*turn*turn+380.*grade*grade;
                if (cost >= current.cost) continue;
                current.cost = cost;
                current.previous = k;
                reached|=Corridor::Mask{1}<<j;
            }
        }
        if (!reached) return {};
    }
    std::vector<Point> line(steps+1);
    for (int i=steps,j=0;i>=0;--i) {
        line[i] = at(i,j);
        j = paths[i*width+j].previous;
    }
    // Ease the lateral steps toward a continuous bend before subdividing.
    // Leave the two tangents fixed so junctions retain their angle.
    for (int k=0;k<2;++k) {
        auto soft=line;
        for (std::size_t i=2;i+2<line.size();++i)
            soft[i]=glm::mix(line[i],.5*(line[i-1]+line[i+1]),.53);
        line=std::move(soft);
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

inline bool reserved(const Plan& plan,Point p) {
    return plan.onAirfield(p,160.) || plan.onHarbour(p,140.) ||
           plan.waterReserved(p,68.) || plan.nearRail(p,75.) ||
           plan.metro().tile(layoutAt(p)) || !plan.metro().roadsIn(layoutAt(p)).empty();
}

inline bool usable(const Plan& plan, const std::vector<Point>& line,std::size_t parent) {
    if (line.empty()) return false;
    const auto& land = plan.island();
    double previous = land.ground(line.front()), shelf = 0., distance = 0.;
    const double reach = glm::distance(line.front(),line.back());
    const auto mid = (line.front()+line.back())*.5;
    const auto axis=(line.back()-line.front())/reach;
    double span=0.;
    for (auto p:line) span=std::max(span,glm::distance(p,mid));
    const auto near = [&](Point centre, double room) {
        if (glm::distance(centre,mid)>span+room) return false;
        // All stations advance along the same axis, including after
        // corner cutting. Only test the short interval beside the obstacle.
        const auto first=std::lower_bound(line.begin()+1,line.end(),-room,
            [&](Point p,double d){return glm::dot(p-centre,axis)<d;});
        for (auto it=first;it!=line.end() && glm::dot(*(it-1)-centre,axis)<=room;++it)
            if (segmentDistance(centre,*(it-1),*it)<room) return true;
        return false;
    };
    for (const auto& h : plan.hoods())
        if (near(h.centre,h.reach*1.30+82.)) return false;
    const auto range=span+97.;
    for (const Track& farm : plan.tracksIn(mid-range,mid+range)) {
        if (farm.pts.empty()) continue;
        if (near(farm.pts.front(),96.)) return false;
        // A later hillside cutting must not gouge a steep trench across
        // a surveyed farm lane. Check between the parcel corners too.
        if (glm::distance(mid,glm::clamp(mid,farm.lo,farm.hi))>span+25.) continue;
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
        if (i>1 && glm::dot(a-line[i-2],b-a) < .91*length*glm::distance(a,line[i-2])) return false;
        const int count=int(std::ceil(length/10.));
        for (int j=1;j<=count;++j) {
            const auto p=glm::mix(a,b,double(j)/count);
            if (reserved(plan,p)) return false;
            const double h=land.ground(p);
            if (h<6. || std::abs(h-previous)>length/count*.178) return false;
            const double left=land.ground(p+side*9.), right=land.ground(p-side*9.);
            if (std::max(std::abs(left-h),std::abs(right-h))>4.65) return false;
            if (std::abs(left-right)>1.80) shelf += length/count;
            distance += length/count;
            previous=h;
        }
    }
    if (shelf < std::max(78.,distance*.075)) return false;
    // Keep both mouths at existing vertices. Nothing else may intersect
    // this pass, including the shoulder of an elevated motorway.
    const auto& net=plan.roads();
    for (std::size_t r=0;r<net.roads.size();++r) {
        if (!net.near(r,mid,span+100.)) continue;
        const auto& road=net.roads[r];
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1], b=road.pts[k];
            if (segmentDistance(mid,a,b)>span+100.) continue;
            // The through road may already overlap a parallel arterial or
            // host a motorway exit. Keep the whole apron off that join.
            if (r!=parent) for (const auto p:{line.front(),line.back()}) {
                if (road.kind==RoadKind::Arterial && (p==a || p==b)) continue;
                if (segmentDistance(p,a,b)<road.halfCorridor()+5.) return false;
            }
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

inline void add(const Plan& plan, RoadNet& net, std::vector<bool>& access,
                std::span<const Railway> reservations={}) {
    if (plan.frame().streaming) return ridge::streamed(plan,net,access,reservations);
    ridge::add(plan,net,access);
    const auto& land=plan.island();
    std::array<std::vector<Site>,3> proposals;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if (!plan.roadHasAccess(i) || r.hood>=0 || r.kind!=RoadKind::Arterial || r.dirt || r.slip ||
            r.pts.size()<4 || r.width<7.) continue;
        // Survey each possible junction once. A blocked endpoint can
        // never be rescued by shifting the middle of the pass.
        std::vector<std::int8_t> state(r.pts.size());
        std::vector<double> heights(r.pts.size());
        // The entire junction apron and its grade blend must fit on land.
        for (const auto& span:net.viaducts) {
            if (span.road!=i) continue;
            double arc=0.;
            for (std::size_t k=1;k+1<r.pts.size();++k) {
                arc+=glm::distance(r.pts[k],r.pts[k-1]);
                if (arc>=span.s0-64. && arc<=span.s1+64.) state[k]=-1;
            }
        }
        const auto clear=[&](std::size_t k) {
            if (state[k]) return state[k]>0;
            const auto p=r.pts[k];
            const bool ok=!reserved(plan,p) && plan.trackDistance(p,34.)>=34.;
            if (ok) heights[k]=land.ground(p);
            state[k]=ok ? 1 : -1;
            return ok;
        };
        Point last(1.e12);
        for (std::size_t a=1;a+2<r.pts.size();++a) {
            const auto start=r.pts[a];
            if (glm::distance(start,last)<135. || !clear(a)) continue;
            last=start;
            std::size_t before=a;
            for (double goal : {540.,770.,1020.,1330.,1680.,2070.,2530.,3100.,3810.}) {
                std::size_t b=std::max(before,a+1);
                while (b+2<r.pts.size() && glm::distance(start,r.pts[b])<goal) ++b;
                if (before==b) continue;
                before=b;
                const auto end=r.pts[b], mid=(start+end)*.5;
                const double length=glm::distance(start,end), away=glm::length(mid);
                if (length<450. || length>4010. || away<1500. || !clear(b)) continue;
                const auto axis=(end-start)/length;
                const auto straight=[&](std::size_t k) {
                    const auto d=r.pts[k+1]-r.pts[k-1];
                    return glm::dot(d,axis)>.84*glm::length(d);
                };
                if (!straight(a) || !straight(b)) continue;
                const double h=heights[a], y=heights[b];
                if (std::min(h,y)<20. || std::abs(h-y)>.08*length) continue;
                const int zone=away<75000. ? 0 : away<650000. ? 1 : 2;
                for (double sign : {-1.,1.}) {
                    const auto normal=Point(-axis.y,axis.x)*sign;
                    // A shelf beside the existing road and a deeper route
                    // across the ridge can have very different local slopes.
                    // Survey only the more promising of the two in detail.
                    Site best{start,end,normal,0.,i,false,a,b};
                    for (bool broad:{false,true}) {
                        const double offset=broad ? std::min(length*.62,890.) : std::min(length*.29,485.);
                        const auto point=mid+normal*offset;
                        const double cross=std::abs(land.ground(point+normal*64.)-land.ground(point-normal*64.));
                        if (cross<6. || cross>72.) continue;
                        const double rise=std::abs(land.ground(point+normal*460.)-land.ground(point-normal*460.));
                        const double score=std::min(43.,cross)+.021*std::min(h,y)+.003*length+
                                           .056*std::min(360.,rise)+(broad ? 2. : 0.);
                        if (score>best.score) best={start,end,normal,score,i,broad,a,b};
                    }
                    if (best.score>0. && !steep(land,start,normal) && !steep(land,end,normal))
                        proposals[zone].push_back(best);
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
            if (std::any_of(built.begin(),built.end(),[&](Point p){return glm::distance(p,site.middle())<1540.;})) continue;
            // Reserve a few more candidates for routes displaced by a
            // crowded apron. Each district still has the same route cap.
            if (++tries>850 || count>=55) break;
            auto points=traverse(plan,site);
            if (!usable(plan,points,site.parent)) continue;
            RoadNet::Box bounds;
            for (auto p:points) bounds.lo=glm::min(bounds.lo,p),bounds.hi=glm::max(bounds.hi,p);
            bool crowded=false;
            for (std::size_t n=0;n<built.size() && !crowded;++n) {
                const auto& box=passes.bounds[n];
                if (glm::any(glm::greaterThan(box.lo,bounds.hi+75.)) ||
                    glm::any(glm::greaterThan(bounds.lo,box.hi+75.))) continue;
                const auto& other=passes.roads[n].pts;
                for (auto p:points) {
                    if (std::any_of(other.begin(),other.end(),[&](Point q){return glm::distance(p,q)<75.;})) {
                        crowded=true;
                        break;
                    }
                }
            }
            if (crowded) continue;
            const Point ends(surfaceHeight(land,net,int(site.parent),site.start),
                             surfaceHeight(land,net,int(site.parent),site.end));
            if (std::abs(ends.y-ends.x)>.105*glm::distance(site.start,site.end)) continue;
            Road road{RoadKind::Collector,6.8,0.,-1,false,std::move(points),1,-1};
            road.continental=true;
            passes.bounds.push_back(bounds);
            passes.roads.push_back(std::move(road));
            joins.push_back(ends);
            built.push_back(site.middle());
            ++count;
        }
    }
    gradeMountainRoads(passes,land,joins);
    for (std::size_t i=0;i<passes.roads.size();++i) {
        const auto& bounds=passes.bounds[i];
        net.lo=glm::min(net.lo,bounds.lo);
        net.hi=glm::max(net.hi,bounds.hi);
        net.bounds.push_back(bounds);
        net.roads.push_back(std::move(passes.roads[i]));
        access.push_back(true);
    }
}

}
