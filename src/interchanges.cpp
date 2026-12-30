#include "road_components.hpp"
#include "interchange_paths.hpp"
#include "urban_flyovers.hpp"
#include "province_towns.hpp"
#include "road_finalize.hpp"
#include "plan.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {
using namespace interchange;
struct Node { std::size_t road, vertex; };
struct Crossing {
    Node lower;
    double arc, half;
    std::size_t vertex;
    bool tee;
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

// On a shallow crossing the tangent at a single point can be misleading.
// Find the actual end of the shared corridor on both sides. Reject a long
// parallel alignment, or an approach that curves back under a retaining wall.
double shallowSpan(const Path& h, double s, const Road& lower) {
    const double gap=h.r.halfCorridor()+lower.halfCorridor()+9.;
    double half=0.;
    for (double side : {-1.,1.}) {
        double clear=0.;
        for (double d=8.;d<=320.;d+=8.) {
            const double arc=s+side*d;
            if (arc<0. || arc>h.arc.back()) return 0.;
            const auto p=h.at(arc);
            bool open=true;
            for (std::size_t k=1;k<lower.pts.size();++k)
                if (segmentDistance(p,lower.pts[k-1],lower.pts[k])<gap) { open=false; break; }
            if (!open) clear=0.;
            else if (!clear) clear=d;
            else if (d-clear>=112.) break;
        }
        if (!clear || clear>208.) return 0.;
        half=std::max(half,clear);
    }
    return half;
}

bool fitDeck(Viaduct& v, const RoadNet& net, const Path& h, const terrain::Island& land,
             const Plan* plan, const std::vector<double>& fixed) {
    // Stretch a grade on rolling terrain or shorten a level approach just
    // enough to clear the next junction. Retain the same clearance and slope.
    for (double ramp : {kRampLength,175.,215.,126.,105.}) {
        v.ramp=ramp;
        v.s0=v.a0-ramp;
        v.s1=v.a1+ramp;
        if (v.s0<=24. || v.s1>=h.arc.back()-24. || blocked(net,v.road,v.s0,v.s1)) continue;
        if (std::any_of(fixed.begin(),fixed.end(),[&](double s){return s>v.s0-24. && s<v.s1+24.;})) continue;
        bool ok=true;
        for (double s=v.s0;ok && s<v.s1;s+=12.) if (reserved(plan,h.at(s))) ok=false;
        if (!ok) continue;
        v.h0=roadHeight(land,h.at(v.s0));
        v.h1=roadHeight(land,h.at(v.s1));
        v.rise=0.;
        const double grade=std::abs(v.h1-v.h0)/(v.s1-v.s0);
        for (double s=v.a0;ok && s<v.a1+4.;s+=4.) {
            const auto p=h.at(s);
            const double base=glm::mix(v.h0,v.h1,(s-v.s0)/(v.s1-v.s0));
            v.rise=std::max(v.rise,roadHeight(land,p)+kClearance+kDeckDepth+1.-base);
            if (land.reservesWater(p,6.) || grade+1.25*v.rise/v.ramp>.125) ok=false;
        }
        if (ok) return true;
    }
    return false;
}

// Accepted ramps and underpass extensions have not been inserted into the
// road index yet. Check them as well as the existing network.
struct Extension { Node node; Road road; };
struct Site {
    const terrain::Island& land;
    const Plan* plan;
    std::vector<const Road*> near;
    Site(const RoadNet& net, const terrain::Island& l, const Plan* p, Point centre,
         std::size_t i, std::size_t j, const std::vector<Road>& slips, const std::vector<Extension>& extensions)
        : land(l),plan(p) {
        for (std::size_t k=0;k<net.roads.size();++k)
            if (k!=i && k!=j && net.near(k,centre,510.)) near.push_back(&net.roads[k]);
        for (const auto& road:slips)
            if (glm::distance(centre,road.pts.front())<980.) near.push_back(&road);
        for (const auto& e:extensions)
            if (glm::distance(centre,e.road.pts.front())<810.) near.push_back(&e.road);
    }
    bool clear(const Road& ramp) const {
        const auto& pts=ramp.pts;
        double previous=0.;
        for (std::size_t k=0;k<pts.size();++k) {
            const auto p=pts[k];
            if (land.reservesWater(p,5.) || reserved(plan,p)) return false;
            for (const auto* road:near) {
                const auto& r=road->pts;
                const double margin=road->halfCorridor()+(road->slip ? 6.5 : 10.);
                for (std::size_t j=1;j<r.size();++j)
                    if (segmentDistance(p,r[j-1],r[j])<margin) return false;
            }
            const double y=roadHeight(land,p);
            if (k && std::abs(y-previous)>.16*glm::distance(p,pts[k-1])) return false;
            if (k>=6 && std::abs(y-roadHeight(land,pts[k-6]))>.105*glm::distance(p,pts[k-6])) return false;
            previous=y;
        }
        return true;
    }
};

bool crosses(const Road& ramp, const Road& other) {
    for (std::size_t i=1;i<ramp.pts.size();++i)
        for (std::size_t j=1;j<other.pts.size();++j) {
            const auto hit=segmentCross(ramp.pts[i-1],ramp.pts[i],other.pts[j-1],other.pts[j]);
            if (hit && !(i==1 && hit->x<1e-6) && !(i+1==ramp.pts.size() && hit->x>1.-1e-6)) return true;
        }
    return false;
}

Ramps exits(const RoadNet& net, const terrain::Island& land, const Path& h, std::size_t host,
            Crossing x, const Plan* plan, const std::vector<Road>& slips, std::vector<Extension>& extensions,
            double previous, double next, double rampLength) {
    const Path street(net.roads[x.lower.road]);
    const double s=x.arc, t=street.arc[x.lower.vertex];
    const double before=std::min(s-24.,.5*previous-16.);
    const double after=std::min(h.arc.back()-s-24.,.5*next-16.);
    const double minimum=x.half+rampLength+24.;
    if (std::min(before,after)<minimum) return {};
    const Site site(net,land,plan,h.at(s),host,x.lower.road,slips,extensions);
    const auto valid=[&](const Ramps& ramps) {
        if (ramps.roads.empty()) return false;
        for (const Road& r:ramps.roads) {
            if (!site.clear(r) || crosses(r,h.r) || crosses(r,street.r)) return false;
            for (const Road& other:ramps.roads) {
                if (&other==&r) break;
                if (crosses(r,other)) return false;
            }
        }
        return true;
    };
    if (street.r.kind==RoadKind::Highway && !street.r.crosstown) {
        if (minimum>248. || std::min(before,after)<415. || blocked(net,host,s-415.,s+415.) ||
            blocked(net,x.lower.road,t-320.,t+320.)) return {};
        auto ramps=cloverleaf(h,street,s,t,std::max(211.,minimum));
        if (valid(ramps)) return ramps;
        return {};
    }
    // Try a shallower diamond when the usual 66 m setback conflicts with
    // an adjacent road. On a skew crossing allow a longer taper as well.
    const bool urban=street.r.crosstown || h.r.crosstown;
    for (double offset:{92.,66.,46.}) {
        if (!urban && offset>66.) continue;
        const double run=std::max(offset>66. ? 325. : offset==66. ? 256. : 223.,minimum+(offset>=66.?51.:24.));
        const auto a=std::min(before,run), b=std::min(after,run);
        if (blocked(net,host,s-a,s+b)) continue;
        auto ramps=diamond(h,street,s,t,a,b,offset);
        if (!valid(ramps)) continue;
        const double reach=offset/std::abs(glm::dot(right(h.dir(s)),street.dir(t)));
        if (blocked(net,x.lower.road,t-reach,t+reach)) continue;
        if (x.tee) {
            if (std::any_of(net.viaducts.begin(),net.viaducts.end(),[&](const auto& v){return v.road==x.lower.road;}))
                continue;
            const auto mouth=ramps.lower[t==0.?0:1];
            Road extension;
            extension.width=street.r.width;
            for (int j=0;j<=32;++j) extension.pts.push_back(glm::mix(street.at(t),mouth,j/32.));
            if (!site.clear(extension) || crosses(extension,street.r)) continue;
            extensions.push_back({x.lower,std::move(extension)});
        }
        return ramps;
    }
    return {};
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
            const auto& road=net.roads[n.road];
            return (n.vertex && n.vertex+1<road.pts.size()) ||
                   (road.kind==RoadKind::Arterial && !road.dirt && road.sidewalk==0. && road.pts.size()>1);
        })) candidates.insert(key);
    if (candidates.empty()) {
        if (plan && flyovers::install(net,*plan,insert)) gradeRoads(net,land,true);
        return;
    }
    // Keep at least one route between every pair of connected roads.
    RoadComponents links(net,&candidates);
    JunctionSet bridged;
    std::vector<std::vector<Point>> cuts(net.roads.size());
    std::vector<Road> slips;
    std::vector<Extension> extensions;
    std::vector<std::vector<Point>> separated(net.roads.size());
    for (std::size_t i=0;i<net.roads.size();++i) {
        auto& road=net.roads[i];
        if (road.kind!=RoadKind::Highway || road.pts.size()<3) continue;
        const Path h(road);
        std::vector<Crossing> xs;
        // A second motorway can carry the bridge if the first alignment
        // is blocked. The junction stays undecided until both have tried.
        const auto retain=[&](std::size_t lower) {
            if (lower<i || net.roads[lower].kind!=RoadKind::Highway) links.connect(i,lower);
        };
        std::vector<double> fixed{0.,h.arc.back()};
        for (auto p:cuts[i]) fixed.push_back(arcLength(road,p));
        for (std::size_t j=1;j+1<road.pts.size();++j) {
            const auto key=JunctionKey(road.pts[j]);
            const auto& at=joins.at(key);
            if (at.size()<2) continue;
            const auto n=at[at[0].road==i ? 1 : 0];
            const auto& lower=net.roads[n.road];
            if (!candidates.contains(key) || n.road==i || bridged.contains(key)) {
                fixed.push_back(h.arc[j]);
                continue;
            }
            const bool tee=!n.vertex || n.vertex+1==lower.pts.size();
            const auto u=glm::normalize(lower.pts[std::min(n.vertex+1,lower.pts.size()-1)]-
                                        lower.pts[n.vertex?n.vertex-1:0]);
            const double cos=std::abs(glm::dot(u,h.dir(h.arc[j])));
            const double lowerArc=arcLength(lower,road.pts[j]);
            const double half=cos<.975 ? (lower.halfCorridor()+road.halfCorridor()*cos+6.)/std::sqrt(1.-cos*cos)
                                        : tee ? 0. : shallowSpan(h,h.arc[j],lower);
            if (!half || blocked(net,n.road,lowerArc-30.,lowerArc+30.) ||
                glm::distance(road.pts[j],road.pts[j+1])<.6) {
                fixed.push_back(h.arc[j]);
                retain(n.road);
                continue;
            }
            xs.push_back({n,h.arc[j],half,j,tee});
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
            bool ok=fitDeck(v,net,h,land,plan,fixed);
            Ramps ramps;
            if (ok && last==first+1) {
                const double arc=xs[first].arc;
                ramps=exits(net,land,h,i,xs[first],plan,slips,extensions,
                            first ? arc-xs[first-1].arc : 2.*h.arc.back(),
                            last<xs.size() ? xs[last].arc-arc : 2.*h.arc.back(),v.ramp);
            }
            if (ramps.roads.empty())
                for (auto k=first;k<last;++k) if (xs[k].tee || links.root(i)!=links.root(xs[k].lower.road)) ok=false;
            if (!ok) {
                for (auto k=first;k<last;++k) retain(xs[k].lower.road);
                continue;
            }
            if (!ramps.roads.empty()) {
                auto& lower=cuts[xs[first].lower.road];
                cuts[i].insert(cuts[i].end(),ramps.upper.begin(),ramps.upper.end());
                lower.insert(lower.end(),ramps.lower.begin(),ramps.lower.end());
                for (auto& ramp:ramps.roads) slips.push_back(std::move(ramp));
                links.connect(i,xs[first].lower.road);
            }
            for (double s : {v.s0,v.a0,v.a1,v.s1}) cuts[i].push_back(h.at(s));
            for (auto k=first;k<last;++k) {
                bridged.insert(JunctionKey(road.pts[xs[k].vertex]));
                separated[i].push_back(road.pts[xs[k].vertex]);
            }
            for (double s=v.a0+24.;s<v.a1-12.;s+=kPierSpacing)
                if (space(net,h.at(s),i,i,14.)) v.piers.push_back(s);
            net.viaducts.push_back(std::move(v));
        }
    }
    for (const auto& ext:extensions) {
        auto& pts=net.roads[ext.node.road].pts;
        const auto mouth=ext.road.pts.back();
        pts.insert(ext.node.vertex==0?pts.begin():pts.end(),mouth);
        if (ext.node.road<net.bounds.size()) {
            auto& box=net.bounds[ext.node.road];
            box.lo=glm::min(box.lo,mouth);
            box.hi=glm::max(box.hi,mouth);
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
    const bool urban=plan && flyovers::install(net,*plan,insert);
    if (urban || !slips.empty() || std::any_of(cuts.begin(),cuts.end(),[](const auto& points){return !points.empty();}))
        gradeRoads(net,land,true);
}

void province::installFlyovers(const Plan& plan,RoadNet& net) {
    // The local ramps have to be part of the final grade seen by rail
    // crossings. Leave the regional road routing and its gates intact.
    if (flyovers::install(net,plan,insert)) gradeRoads(net,plan.island(),true);
}

void addInterchanges(RoadNet& net, const terrain::Island& land) { buildInterchanges(net,land,nullptr); }
void addInterchanges(RoadNet& net, const Plan& plan) { buildInterchanges(net,plan.island(),&plan); }
} // namespace town
