#pragma once

#include "local_grade.hpp"
#include "regional_service.hpp"

#include <numbers>

namespace town::regional {

// A feeder circuit passes the outer platform of the trunk line before
// curving towards the next village. One direction on single track lets a
// short multiple unit serve each stop every few minutes without conflicts.
using P=glm::dvec2;
struct Seed {
    P a, b, tangent;
    int start, end, express=-1;
    double width=.19;
};

inline Railway circuit(const Seed& seed) {
    const auto d=seed.b-seed.a;
    const double length=glm::length(d);
    const auto lateral=seed.tangent*(seed.width*length);
    const int steps=std::max(80,int(length/12.));
    std::vector<P> curve;
    std::vector<double> arc;
    for (int i=0;i<=steps;++i) {
        const double a=(2.*std::numbers::pi/steps)*i;
        const double v=std::sin(a);
        // Unequal shoulders and a long sweep displace the two arms from
        // mirror symmetry. Both station approaches retain their tangent.
        const auto p=seed.a+d*(.5-.5*std::cos(a))+lateral*(v+v*v*(.16+.13*std::sin(3.*a)));
        arc.push_back(i ? arc.back()+glm::distance(curve.back(),p) : 0.);
        curve.push_back(p);
    }
    Railway r;
    const auto n=std::size_t(std::round(arc.back()/15.));
    r.step=arc.back()/n;
    std::size_t k=0;
    for (std::size_t i=0;i<n;++i) {
        const auto s=r.step*i;
        while (k+2<arc.size() && arc[k+1]<s) ++k;
        r.pts.push_back(glm::mix(curve[k],curve[k+1],(s-arc[k])/(arc[k+1]-arc[k])));
    }
    return r;
}

inline bool add(const Plan& plan,LocalRail& net,const Seed& seed) {
    auto r=circuit(seed);
    const auto& land=plan.island();
    const auto n=r.pts.size();
    std::size_t end=0;
    // Estimate both uphill and downhill envelopes ahead of the expensive
    // alignment work. Decline wild ridgelines that would leave a viaduct
    // hundreds of metres above the valley on the far side.
    double lo=-1.e6,hi=1.e6;
    for (std::size_t i=0;i<n;i+=10) {
        const double h=land.ground(r.pts[i]);
        lo=std::max(h-2.,lo-r.step*.46);
        hi=std::min(h+32.,hi+r.step*.46);
        if (hi<lo) return false;
    }
    // Keep major infrastructure, fixed neighbourhoods and the closely
    // spaced village streets clear. Lazy plots observe Plan::nearRail.
    for (std::size_t i=0;i<n;i+=4) {
        const auto p=r.pts[i];
        if (!plan.bounds().contains(grid::cellAt(p.x,p.y)) || land.shore(p)<-140. ||
            plan.onAirfield(p,75.) || plan.onHarbour(p,60.) || plan.metro().tile(layoutAt(p))) return false;
        for (const auto& h:plan.hoods()) {
            const auto v=h.centre-p;
            const double clear=h.reach+46.;
            if (std::abs(v.x)<clear && glm::dot(v,v)<clear*clear) return false;
        }
    }
    for (std::size_t i=0;i<n;++i) {
        const auto p=r.pts[i];
        if (glm::distance(p,seed.b)<glm::distance(r.pts[end],seed.b)) end=i;
        if (i%2==0) {
            for (const auto& site:plan.stops()) if (site.contains(p,34.)) return false;
            for (const auto& site:plan.outposts()) if (glm::distance(p,site.centre)<74.) return false;
        }
    }
    // A branch comes in straight for the last 2 cars on both sides.
    for (const auto i:{std::size_t(0),end}) {
        const auto p=r.pts[i], t=r.dir(i*r.step);
        for (int k=-9;k<=9;++k) {
            const auto j=(i+n+k)%n;
            const double f=glm::smoothstep(4.,9.,double(std::abs(k)));
            r.pts[j]=glm::mix(p+t*(k*r.step),r.pts[j],f);
        }
        if (land.ground(p)<1. || plan.waterReserved(p,50.) || net.near(p,60.)) return false;
    }
    for (std::size_t i=0;i<n;++i) {
        const auto p=r.pts[i], q=r.pts[r.next(i)];
        // The entire pond reservation includes graded banks, walking
        // decks and vendor aprons. Also check between the rail samples.
        for (const auto id:land.ponds().near((p+q)*.5)) {
            const auto& lake=land.ponds().all()[id];
            if (segmentDistance(lake.centre,p,q)<lake.reach()+6.) return false;
        }
        const auto diff=p-r.pts[(i+n-1)%n];
        if (glm::dot(glm::normalize(q-p),glm::normalize(diff))<.984) return false;
        const auto lo=glm::min(p,q)-kRailIndexReach,hi=glm::max(p,q)+kRailIndexReach;
        const auto a=grid::cellAt(lo.x,lo.y), b=grid::cellAt(hi.x,hi.y);
        for (int z=a.z;z<=b.z;++z) for (int x=a.x;x<=b.x;++x)
            r.index[grid::key({x,z})].push_back(std::uint32_t(i));
    }
    const auto stop=[&](std::size_t i,int town,P facing) {
        const int side=glm::dot(facing,r.normalAt(i))>0. ? 1 : -1;
        // A trunk stop can itself be out of town. In that case the
        // platform serves the interchange without claiming a village.
        if (town>=0 && glm::distance(r.pts[i],plan.towns()[town].centre)>=1200.) town=-1;
        r.stations.push_back({i*r.step,town,side});
    };
    stop(0,seed.start,seed.express>=0 ? plan.railway().at(plan.railway().stations[seed.express].s)-seed.a :
         plan.towns()[seed.start].centre-seed.a);
    stop(end,seed.end,seed.end<0 ? seed.b-seed.a : plan.towns()[seed.end].centre-seed.b);
    // Pick up intervening villages and add small rural halts in long gaps.
    for (std::size_t i=0;i<plan.towns().size();++i) {
        const auto& town=plan.towns()[i];
        if (!town.village || int(i)==seed.start || int(i)==seed.end) continue;
        double best=970.;
        std::size_t at=0;
        for (std::size_t k=0;k<n;k+=4) {
            const double distance=glm::distance(r.pts[k],town.centre);
            if (distance<best) best=distance,at=k;
        }
        if (best>=970. || plan.waterReserved(r.pts[at],45.)) continue;
        if (std::any_of(r.stations.begin(),r.stations.end(),[&](const RailStation& a){
            return glm::distance(r.at(a.s),r.pts[at])<1700.;
        })) continue;
        stop(at,int(i),town.centre-r.pts[at]);
    }
    for (std::size_t i=310;i<n;i+=320) {
        if (plan.waterReserved(r.pts[i],48.) || land.ground(r.pts[i])<2.) continue;
        if (std::none_of(r.stations.begin(),r.stations.end(),[&](const RailStation& a){
            return glm::distance(r.at(a.s),r.pts[i])<2900.;
        })) stop(i,-1,r.normalAt(i));
    }
    std::sort(r.stations.begin(),r.stations.end(),[](auto a,auto b){return a.s<b.s;});
    for (auto st:r.stations) if (plan.railway().distance(r.at(st.s),20.)<20. || net.near(r.at(st.s),22.)) return false;
    const int line=int(net.lines.size());
    for (const auto& item:r.index) net.index[item.first].push_back(line);
    LocalLine next;
    next.firstStation=net.stations.size();
    for (const auto& st:r.stations) {
        const bool interchange=seed.express>=0 && st.s==0.;
        net.stations.push_back({{},line,st.town,interchange,interchange ? seed.express : -1,st.s});
    }
    for (const auto p:r.pts) next.lo=glm::min(next.lo,p),next.hi=glm::max(next.hi,p);
    next.route=std::move(r);
    net.lines.push_back(std::move(next));
    return true;
}

inline void survey(const Plan& plan,LocalRail& net,terrain::Island& land) {
    const auto previous=net.lines.size();
    const auto& towns=plan.towns();
    const auto& trunk=plan.railway();
    std::vector<int> villages;
    for (int i=0;i<int(towns.size());++i) if (towns[i].village) villages.push_back(i);
    std::vector<bool> used(towns.size());
    // Start several circuits directly beside a high-speed station.
    for (int k=0;k<int(trunk.stations.size()) && net.lines.size()<previous+7;++k) {
        const auto st=trunk.stations[k];
        const P centre=trunk.at(st.s), tangent=trunk.dir(st.s);
        std::vector<std::pair<double,int>> dest;
        for (int i:villages) {
            const auto d=towns[i].centre-centre;
            const double length=glm::length(d);
            if (i!=st.town && !used[i] && length>3550. && length<17200. &&
                std::abs(glm::dot(d,tangent))<.72*length) dest.emplace_back(length,i);
        }
        std::sort(dest.begin(),dest.end());
        int attempts=0;
        for (const auto& [distance,i]:dest) {
            const auto normal=trunk.normal(st.s);
            const int side=glm::dot(towns[i].centre-centre,normal)>0 ? 1 : -1;
            const auto a=centre+normal*(side*34.);
            const auto b=towns[i].centre-std::floor(std::min(600.,distance*.13))*glm::normalize(towns[i].centre-a);
            if (add(plan,net,{a,b,tangent,st.town,i,k,.20}) ||
                add(plan,net,{a,b,-tangent,st.town,i,k,.155})) { used[i]=true; break; }
            if (++attempts>=6) break;
        }
    }
    // Serve remote settlements before returning to the denser centre.
    std::stable_sort(villages.begin(),villages.end(),[&](int a,int b){
        return glm::length(towns[a].centre)>glm::length(towns[b].centre);
    });
    // Interleave distance bands so a cluster on the most distant island
    // cannot consume all available branches.
    std::array<std::vector<int>,4> bands;
    for (int a:villages) {
        const double d=glm::length(towns[a].centre);
        bands[d<30000. ? 3 : d<150000. ? 0 : d<500000. ? 1 : 2].push_back(a);
    }
    std::vector<int> order;
    for (std::size_t k=0;k<villages.size();++k) for (int b=0;b<3;++b)
        if (k<bands[b].size()) order.push_back(bands[b][k]);
    order.insert(order.end(),bands[3].begin(),bands[3].end());
    int tries=0;
    for (int a:order) {
        if (net.lines.size()>=previous+26 || ++tries>135) break;
        if (used[a]) continue;
        const auto start=towns[a].centre;
        std::vector<std::pair<double,int>> dest;
        for (int b:villages) {
            const double distance=glm::distance(towns[b].centre,start);
            if (b!=a && !used[b] && distance>4300. && distance<23500.) dest.emplace_back(distance,b);
        }
        std::sort(dest.begin(),dest.end());
        bool placed=false;
        for (std::size_t i=0;i<std::min<std::size_t>(3,dest.size()) && !placed;++i) {
            const int b=dest[i].second;
            const auto d=glm::normalize(towns[b].centre-start);
            for (double width:{.22,.165}) {
                if (!add(plan,net,{start+d*495.,towns[b].centre-d*495.,{-d.y,d.x},a,b,-1,width})) continue;
                used[a]=used[b]=placed=true;
                break;
            }
        }
        // Isolated outposts get a short service to the rural interior.
        for (int k=0;k<4 && !placed;++k) {
            const double angle=k*1.570796327+a*.743;
            const P d{std::cos(angle),std::sin(angle)};
            if (add(plan,net,{start+d*495.,start+d*(5250.+(a%9)*525.),{-d.y,d.x},a,-1,-1,.215}))
                used[a]=placed=true;
        }
    }
    if (!net.lines.empty()) grade(plan,net,land);
}
}
