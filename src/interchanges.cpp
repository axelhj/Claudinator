#include "road_components.hpp"
#include "road_finalize.hpp"
#include "plan.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {
using Point = glm::dvec2;
struct Node { std::size_t road, vertex; };
struct Crossing {
    Node lower;
    double arc, half;
    std::size_t vertex;
};

struct Path {
    const Road& r;
    std::vector<double> arc;
    explicit Path(const Road& road) : r(road), arc(r.pts.size()) {
        for (std::size_t i=1;i<arc.size();++i)
            arc[i]=arc[i-1]+glm::distance(r.pts[i-1],r.pts[i]);
    }
    Point at(double s) const {
        if (s<=0) return r.pts.front();
        if (s>=arc.back()) return r.pts.back();
        const auto i=std::size_t(std::upper_bound(arc.begin(),arc.end(),s)-arc.begin());
        return glm::mix(r.pts[i-1],r.pts[i],(s-arc[i-1])/(arc[i]-arc[i-1]));
    }
    Point dir(double s) const { return glm::normalize(at(s+5.)-at(s-5.)); }
};

bool blocked(const RoadNet& net,std::size_t road,double a,double b) {
    for (const auto& v : net.viaducts)
        if (v.road==road && a<v.s1+24. && b>v.s0-24.) return true;
    return false;
}

bool space(const RoadNet& net, Point p, std::size_t upper, std::size_t lower, double margin) {
    for (std::size_t i=0;i<net.roads.size();++i) {
        if (i==upper || i==lower || !net.near(i,p,margin+16.)) continue;
        const auto& r=net.roads[i];
        for (std::size_t j=1;j<r.pts.size();++j)
            if (segmentDistance(p,r.pts[j-1],r.pts[j])<margin+r.halfCorridor()) return false;
    }
    return true;
}

// These routes are clipped into district tiles later. The regional planner
// must see them before committing a ramp or a retaining wall.
bool reserved(const Plan* plan, Point p) {
    if (!plan) return false;
    const auto& metro=plan->metro();
    const auto lo=layoutAt(p-32.), hi=layoutAt(p+32.);
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
        for (auto id : metro.roadsIn({x,z})) {
            const auto& route=metro.roads()[id];
            if (segmentDistance(p,route.a,route.b)<32.) return true;
        }
    return plan->nearRail(p,24.) || plan->onAirfield(p,32.) || plan->onHarbour(p,32.);
}

// Completed diamonds are still waiting for their mouths to be inserted.
// They are absent from net.near(), but the next interchange must leave
// room for them, including where two opposing ramps meet the motorway.
bool clearOfSlips(Point a,Point b,const std::vector<Road>& slips) {
    for (const auto& road:slips) {
        const auto& pts=road.pts;
        for (std::size_t k=1;k<pts.size();++k) {
            const auto c=pts[k-1],d=pts[k];
            if (glm::any(glm::greaterThan(glm::min(a,b),glm::max(c,d)+9.)) ||
                glm::any(glm::greaterThan(glm::min(c,d),glm::max(a,b)+9.))) continue;
            if (segmentCross(a,b,c,d) || segmentDistance(a,c,d)<9. || segmentDistance(b,c,d)<9. ||
                segmentDistance(c,a,b)<9. || segmentDistance(d,a,b)<9.) return false;
        }
    }
    return true;
}

// The two ramps on one side share a surface street junction. The two
// carriageways share a centreline node but can only turn with traffic.
std::vector<Road> diamond(const RoadNet& net, const terrain::Island& land,
                          const Path& h, std::size_t host, Crossing x, const Plan* plan,
                          const std::vector<Road>& slips, double previous, double next) {
    const Path street(net.roads[x.lower.road]);
    const double t=street.arc[x.lower.vertex];
    const auto d=h.dir(x.arc), u=street.dir(t);
    const Point right(-d.y,d.x);
    const double sine=std::abs(glm::dot(right,u));
    if (sine<.56 || street.r.sidewalk>0 || street.r.width<6. || street.r.kind==RoadKind::Highway) return {};
    // Hold the offset perpendicular to the motorway even on skew crossings.
    const double normalRun=std::max(256.,x.half+220.), reach=66./sine;
    // Split the space between neighbouring crossings while leaving a
    // straight section between the merge and the following exit.
    const auto run=[&](double gap) { return std::min(normalRun,.5*gap-16.); };
    const double before=run(previous), after=run(next);
    if (std::min(before,after)<x.half+kRampLength+24. ||
        x.arc<before+24. || x.arc+after+24.>h.arc.back() || t<reach+16. || t+reach+16.>street.arc.back() ||
        blocked(net,host,x.arc-before,x.arc+after) || blocked(net,x.lower.road,t-reach,t+reach)) return {};
    std::vector<Road> result;
    for (double end : {-1.,1.}) for (double side : {-1.,1.}) {
        const double s=x.arc+end*(end<0 ? before : after), b=t+side*reach;
        const Point start=h.at(s), finish=street.at(b);
        const auto along=-end*h.dir(s), across=side*street.dir(b);
        if (glm::dot(along,-end*d)<.96 || glm::dot(across,side*u)<.96) return {};
        const auto outward=glm::dot(across,right)>0 ? right : -right;
        const Point c=start+along*80.+outward*34.;
        const Point normal(-across.y,across.x);
        const Point e=finish+normal*(glm::dot(normal,along)>0 ? -58. : 58.);
        Road ramp{RoadKind::Collector,5.4,0.,-1,false,{}};
        ramp.town=h.r.town;
        ramp.slip=true;
        ramp.continental=h.r.continental || street.r.continental;
        double previous=0.;
        for (int k=0;k<=32;++k) {
            const double a=k/32., z=1.-a;
            const Point p=start*(z*z*z)+c*(3.*z*z*a)+e*(3.*z*a*a)+finish*(a*a*a);
            if (!space(net,p,host,x.lower.road,10.) || land.reservesWater(p,5.) || reserved(plan,p)) return {};
            if (k && !clearOfSlips(ramp.pts.back(),p,slips)) return {};
            const double y=roadHeight(land,p);
            // Grade smoothing can absorb short bumps but keep sustained climbs gentle.
            if (k && std::abs(y-previous)>.16*glm::distance(p,ramp.pts.back())) return {};
            if (k>=6 && std::abs(y-roadHeight(land,ramp.pts[k-6]))>.105*glm::distance(p,ramp.pts[k-6])) return {};
            previous=y;
            ramp.pts.push_back(p);
        }
        if (glm::dot(outward,right)*end>0.) std::reverse(ramp.pts.begin(),ramp.pts.end());
        result.push_back(std::move(ramp));
    }
    return result;
}

void insert(Road& road, Point p) {
    for (auto it=road.pts.begin()+1;it!=road.pts.end();++it) {
        if (segmentDistance(p,it[-1],*it)>1e-5) continue;
        if (glm::distance(it[-1],p)>1e-5 && glm::distance(*it,p)>1e-5) road.pts.insert(it,p);
        return;
    }
}
} // namespace

static void buildInterchanges(RoadNet& net, const terrain::Island& land, const Plan* plan) {
    JunctionMap<std::vector<Node>> joins;
    for (const auto& r : net.roads)
        if (r.kind==RoadKind::Highway)
            for (auto p : r.pts) joins.try_emplace(JunctionKey(p));
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        for (std::size_t j=0;j<r.pts.size();++j)
            if (auto it=joins.find(JunctionKey(r.pts[j])); it!=joins.end()) it->second.push_back({i,j});
    }
    JunctionSet candidates;
    for (const auto& [key,at] : joins)
        if (at.size()==2 && std::all_of(at.begin(),at.end(),[&](Node n) {
            return n.vertex && n.vertex+1<net.roads[n.road].pts.size();
        })) candidates.insert(key);
    if (candidates.empty()) return;
    // Keep at least one route between every pair of connected roads.
    RoadComponents links(net,&candidates);
    std::vector<std::vector<Point>> cuts(net.roads.size());
    std::vector<Road> slips;
    std::vector<std::vector<Point>> separated(net.roads.size());
    for (std::size_t i=0;i<net.roads.size();++i) {
        auto& road=net.roads[i];
        if (road.kind!=RoadKind::Highway || road.pts.size()<3) continue;
        const Path h(road);
        std::vector<Crossing> xs;
        std::vector<double> fixed{0.,h.arc.back()};
        for (std::size_t j=1;j+1<road.pts.size();++j) {
            const auto key=JunctionKey(road.pts[j]);
            const auto& at=joins.at(key);
            if (at.size()<2) continue;
            const auto n=at[at[0].road==i ? 1 : 0];
            const auto& lower=net.roads[n.road];
            if (!candidates.contains(key) || n.road==i || (lower.kind==RoadKind::Highway && n.road<i)) {
                fixed.push_back(h.arc[j]);
                continue;
            }
            const auto u=glm::normalize(lower.pts[n.vertex+1]-lower.pts[n.vertex-1]);
            const double cos=std::abs(glm::dot(u,h.dir(h.arc[j])));
            const double lowerArc=arcLength(lower,road.pts[j]);
            if (!(cos<.975) || blocked(net,n.road,lowerArc-30.,lowerArc+30.) ||
                glm::distance(road.pts[j],road.pts[j+1])<.6) {
                fixed.push_back(h.arc[j]);
                links.connect(i,n.road);
                continue;
            }
            const double half=(lower.halfCorridor()+road.halfCorridor()*cos+6.)/std::sqrt(1.-cos*cos);
            xs.push_back({n,h.arc[j],half,j});
        }
        for (std::size_t first=0,last;first<xs.size();first=last) {
            Viaduct v;
            v.crossing=true;
            v.road=i;
            v.a0=xs[first].arc-xs[first].half;
            v.a1=xs[first].arc+xs[first].half;
            last=first;
            while (last<xs.size() && xs[last].arc-xs[last].half<v.a1+2.*v.ramp+32.) {
                v.a0=std::min(v.a0,xs[last].arc-xs[last].half);
                v.a1=std::max(v.a1,xs[last].arc+xs[last].half);
                v.under.push_back(xs[last++].arc);
            }
            v.s0=v.a0-v.ramp;
            v.s1=v.a1+v.ramp;
            bool ok=v.s0>24. && v.s1<h.arc.back()-24. && !blocked(net,i,v.s0,v.s1);
            for (double s : fixed) if (s>v.s0-24. && s<v.s1+24.) ok=false;
            for (double s=v.s0;ok && s<v.s1;s+=12.) if (reserved(plan,h.at(s))) ok=false;
            v.h0=roadHeight(land,h.at(v.s0));
            v.h1=roadHeight(land,h.at(v.s1));
            const double grade=std::abs(v.h1-v.h0)/(v.s1-v.s0);
            for (double s=v.a0; ok && s<v.a1+4.;s+=4.) {
                const auto p=h.at(s);
                const double base=glm::mix(v.h0,v.h1,(s-v.s0)/(v.s1-v.s0));
                v.rise=std::max(v.rise,roadHeight(land,p)+kClearance+kDeckDepth+1.-base);
                if (land.reservesWater(p,6.) || grade+1.25*v.rise/v.ramp>.125) ok=false;
            }
            std::vector<Road> ramps;
            if (ok && last==first+1) {
                const double arc=xs[first].arc;
                ramps=diamond(net,land,h,i,xs[first],plan,slips,
                              first ? arc-xs[first-1].arc : 2.*h.arc.back(),
                              last<xs.size() ? xs[last].arc-arc : 2.*h.arc.back());
            }
            if (ramps.empty())
                for (auto k=first;k<last;++k) if (links.root(i)!=links.root(xs[k].lower.road)) ok=false;
            if (!ok) {
                for (auto k=first;k<last;++k) links.connect(i,xs[k].lower.road);
                continue;
            }
            for (auto& ramp : ramps) {
                const auto a=ramp.pts.front(), b=ramp.pts.back();
                const bool starts=glm::distance(a,h.at(xs[first].arc))>150.;
                cuts[i].push_back(starts?a:b);
                cuts[xs[first].lower.road].push_back(starts?b:a);
                slips.push_back(std::move(ramp));
                links.connect(i,xs[first].lower.road);
            }
            for (double s : {v.s0,v.a0,v.a1,v.s1}) cuts[i].push_back(h.at(s));
            for (auto k=first;k<last;++k) {
                separated[i].push_back(road.pts[xs[k].vertex]);
            }
            for (double s=v.a0+24.;s<v.a1-12.;s+=kPierSpacing)
                if (space(net,h.at(s),i,i,14.)) v.piers.push_back(s);
            net.viaducts.push_back(std::move(v));
        }
    }
    for (std::size_t i=0;i<cuts.size();++i)
        for (auto p : cuts[i]) insert(net.roads[i],p);
    // Install every ramp mouth before shifting junction keys. On long
    // country segments even a tiny shift at a bend moves the insertion
    // line and can strand the end of a slip road.
    for (std::size_t i=0;i<separated.size();++i) {
        auto& pts=net.roads[i].pts;
        for (auto p : separated[i]) {
            auto it=std::find(pts.begin(),pts.end(),p);
            if (it==pts.end() || it+1==pts.end()) continue;
            const auto v=it[1]-p;
            *it+=v*std::min(.5,.25/glm::length(v));
        }
    }
    for (auto& slip : slips) {
        RoadNet::Box bounds;
        for (auto p : slip.pts) bounds.lo=glm::min(bounds.lo,p), bounds.hi=glm::max(bounds.hi,p);
        net.bounds.push_back(bounds);
        net.roads.push_back(std::move(slip));
    }
    if (!slips.empty() || std::any_of(cuts.begin(),cuts.end(),[](const auto& points){return !points.empty();}))
        gradeRoads(net,land,true);
}

void addInterchanges(RoadNet& net, const terrain::Island& land) { buildInterchanges(net,land,nullptr); }
void addInterchanges(RoadNet& net, const Plan& plan) { buildInterchanges(net,plan.island(),&plan); }
} // namespace town
