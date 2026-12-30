#pragma once

#include "mountain_grade.hpp"
#include "plan.hpp"
#include "ridge_search.hpp"
#include "road_components.hpp"

#include <array>
#include <unordered_set>

namespace town::mountain::ridge {

struct Anchor {
    Point p,d;
    std::size_t road,k;
    bool terminal=false;
};

struct Site {
    Anchor a,b;
    Point side;
    double width;
    bool rescue;
};

inline bool reserved(const Plan& plan,Point p,const Railway* reserve=nullptr) {
    const auto cell=layoutAt(p);
    return plan.onAirfield(p,158.) || plan.onHarbour(p,136.) || plan.waterReserved(p,62.) ||
           plan.nearRail(p,77.) || (reserve && reserve->distance(p,kRailHalf+77.)<kRailHalf+77.) ||
           plan.metro().tile(cell) || !plan.metro().roadsIn(cell).empty();
}

inline bool usable(const Plan& plan,const Anchor& a,const Railway* reserve=nullptr) {
    const auto& net=plan.roads();
    const auto& r=net.roads[a.road];
    const auto p=a.p;
    if (reserved(plan,p,reserve) || plan.trackDistance(p,50.)<50.) return false;
    const auto h=plan.island().ground(p);
    if (h<4. || std::abs(surfaceHeight(plan.island(),net,int(a.road),p)-h)>3.2) return false;
    const auto arc=arcLength(r,p);
    for (const auto& deck:net.viaducts)
        if (deck.road==a.road && arc>=deck.s0-72. && arc<=deck.s1+72.) return false;
    return true;
}

inline Mouth mouth(const Plan& plan,const Anchor& a) {
    const auto& pts=plan.roads().roads[a.road].pts;
    if (a.terminal)
        return {a.p,{a.d,a.d},surfaceHeight(plan.island(),plan.roads(),int(a.road),a.p),true};
    const auto d=glm::normalize(pts[a.k-1]-a.p),e=glm::normalize(pts[a.k+1]-a.p);
    return {a.p,{d,e},surfaceHeight(plan.island(),plan.roads(),int(a.road),a.p)};
}

// Use existing two-sided arterial vertices. An elevated road overhead
// is not an entrance, even if its centreline runs through the pass map.
inline std::vector<Anchor> anchors(const Plan& plan) {
    const auto& net=plan.roads();
    std::vector<Anchor> result;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        // In a stranded village the outward end of the existing main
        // street can be the only safe way through its building reserve.
        if (!plan.roadHasAccess(i) && std::size_t(r.hood)<plan.hoods().size() && r.kind==RoadKind::Collector &&
            r.pts.size()>2 && !r.deadEnd && plan.hoods()[r.hood].village) {
            for (const auto k:{std::size_t(0),r.pts.size()-1}) {
                const auto p=r.pts[k],toward=p-plan.hoods()[r.hood].centre;
                const auto leg=p-r.pts[k?k-1:1];
                if (glm::length(leg)>5. && glm::dot(toward,glm::normalize(leg))>.63*glm::length(toward))
                    result.push_back({p,glm::normalize(leg),i,k,true});
            }
        }
        if (r.hood>=0 || r.kind!=RoadKind::Arterial || r.dirt || r.slip || r.width<7.) continue;
        const double spacing=plan.roadHasAccess(i) ? 390. : 95.;
        Point last(1.e12);
        for (std::size_t k=1;k+1<r.pts.size();++k) {
            const auto p=r.pts[k];
            if (glm::distance(p,last)<spacing) continue;
            const auto x=p-r.pts[k-1],z=r.pts[k+1]-p;
            if (std::min(glm::length(x),glm::length(z))<12. ||
                glm::dot(x,z)<.71*glm::length(x)*glm::length(z)) continue;
            result.push_back({p,glm::normalize(x+z),i,k});
            last=p;
        }
    }
    return result;
}

struct Summit {
    Point p;
    double height,score;
    bool massif=false;
};

// Only a small fraction of lanes near the feet of mountain ranges can
// support severe passes. Choose high districts first, then try their
// local approaches in detail. Keep a separate allowance for each belt.
using Belts=std::array<std::vector<Summit>,3>;
inline Belts summits(const Plan& plan,const std::vector<Anchor>& ramps) {
    const auto& land=plan.island();
    const auto& m=land.massif();
    Belts zones;
    if (m.placed) zones[0].push_back({m.summit,land.ground(m.summit),1.e6,true});
    Point last(1.e12);
    for (const auto& a:ramps) {
        if (!plan.roadHasAccess(a.road) || glm::distance(last,a.p)<1650.) continue;
        last=a.p;
        const double base=land.ground(a.p);
        const Point normal(-a.d.y,a.d.x);
        for (double offset:{-5900.,-2950.,2950.,5900.}) {
            const auto p=a.p+normal*offset;
            const double h=land.ground(p),away=glm::length(p);
            if (h<515. || h-base<350. || land.shore(p)<920.) continue;
            const double score=.7*h+.3*(h-base);
            zones[away<75000.?0:away<640000.?1:2].push_back({p,h,score});
        }
    }
    for (auto& list:zones) {
        std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){return a.score>b.score;});
        std::vector<Summit> chosen;
        for (auto peak:list) {
            if (std::any_of(chosen.begin(),chosen.end(),[&](auto q){return glm::distance(peak.p,q.p)<19500.;})) continue;
            chosen.push_back(peak);
            if (chosen.size()>=20) break;
        }
        list=std::move(chosen);
    }
    return zones;
}

inline std::vector<Site> approaches(const Plan& plan,const std::vector<Anchor>& ramps,const Summit& summit) {
    std::vector<Anchor> local;
    for (const auto& a:ramps) {
        const double d=glm::distance(a.p,summit.p);
        if (!a.terminal && d>=2250. && d<12000. && plan.roadHasAccess(a.road) && usable(plan,a)) local.push_back(a);
    }
    if (local.size()<2) return {};
    // A village street can be very close to the ridge yet emerge inside
    // a ring of other roads. Prefer approaches with open terrain ahead.
    const auto& net=plan.roads();
    struct Barrier { Point a,b; std::size_t road; };
    std::vector<Barrier> walls;
    for (std::size_t i=0;i<net.roads.size();++i) if (net.near(i,summit.p,13100.)) {
        const auto& line=net.roads[i].pts;
        for (std::size_t k=1;k<line.size();++k) {
            if (segmentDistance(summit.p,line[k-1],line[k])>13100.) continue;
            walls.push_back({line[k-1],line[k],i});
        }
    }
    const auto openness=[&](const Anchor& a) {
        const auto towards=glm::normalize(summit.p-a.p);
        const auto normal=Point(-towards.y,towards.x);
        double best=1.e6;
        for (double side:{-.9,0.,.9}) {
            const auto dir=glm::normalize(towards+normal*side);
            if (std::abs(glm::dot(dir,a.d))>.87) continue;
            const auto end=a.p+dir*2350.;
            double score=0.;
            for (const auto& w:walls) {
                if (w.road==a.road) continue;
                if (const auto hit=segmentCross(a.p,end,w.a,w.b))
                    score=std::max(score,6000.*(1.-hit->x));
            }
            for (double t:{230.,540.,970.}) if (reserved(plan,a.p+dir*t)) score+=4600.;
            best=std::min(best,score);
        }
        return best;
    };
    std::vector<double> penalties;
    for (const auto& a:local) penalties.push_back(openness(a));
    std::vector<std::pair<double,Site>> options;
    for (std::size_t i=0;i<local.size();++i) for (std::size_t j=0;j<i;++j) {
        const auto& a=local[i];
        const auto& b=local[j];
        const double length=glm::distance(a.p,b.p);
        if (length<1470. || length>17700.) continue;
        const auto mid=(a.p+b.p)*.5;
        const auto axis=(b.p-a.p)/length;
        auto side=Point(-axis.y,axis.x);
        const auto delta=summit.p-mid;
        if (glm::dot(delta,side)<0.) side=-side;
        const double cross=glm::dot(delta,side);
        const double skew=std::abs(glm::dot(delta,axis));
        if (cross>9250. || skew>2950.) continue;
        // Approach from either side of the massif. An already high
        // valley road benefits from a gentler first curve into the pass.
        const auto align=[&](const Anchor& r) {
            return std::abs(glm::dot(glm::normalize(summit.p-r.p),r.d));
        };
        const auto cost=skew+.24*cross+.18*std::abs(length-10600.)+1300.*(align(a)+align(b))+
                        penalties[i]+penalties[j];
        options.push_back({cost,{a,b,side,std::max(4600.,cross+2450.),false}});
    }
    std::stable_sort(options.begin(),options.end(),[](auto& a,auto& b){return a.first<b.first;});
    std::vector<Site> result;
    for (const auto& pair:options) {
        const auto& s=pair.second;
        if (std::any_of(result.begin(),result.end(),[&](auto& old){
            return std::min(glm::distance(old.a.p,s.a.p),glm::distance(old.a.p,s.b.p))<950. &&
                   std::min(glm::distance(old.b.p,s.a.p),glm::distance(old.b.p,s.b.p))<950.;
        })) continue;
        result.push_back(s);
        if (result.size()>=(summit.massif?8:4)) break;
    }
    return result;
}

template<class Try>
void reconnect(const Plan& plan,RoadNet& net,std::vector<bool>& access,const std::vector<Anchor>& ramps,Try attempt) {
    const auto village=[&](std::size_t i) {
        const auto k=net.roads[i].town;
        return !access[i] && k>=0 && std::size_t(k)<plan.towns().size() && plan.towns()[k].village;
    };
    const auto count=net.roads.size();
    std::size_t first=0;
    while (first<count && !village(first)) ++first;
    if (first==count) return;
    RoadComponents network(net);
    std::unordered_set<std::size_t> seen;
    for (std::size_t i=first;i<count;++i) {
        if (!village(i)) continue;
        const auto root=network.root(i);
        if (!seen.insert(root).second) continue;
        std::vector<std::pair<double,Site>> pairs;
        for (const auto& a:ramps) if (network.root(a.road)==root && usable(plan,a)) {
            for (const auto& b:ramps) {
                if (!access[b.road]) continue;
                const double len=glm::distance(a.p,b.p);
                if (len>24000. || len<1600.) continue;
                const auto axis=(b.p-a.p)/len;
                const Point side(-axis.y,axis.x);
                if (a.terminal && glm::dot(a.d,axis)<.75) continue;
                const auto penalty=(a.terminal?1.-glm::dot(a.d,axis):std::abs(glm::dot(a.d,axis)))+
                                   std::abs(glm::dot(b.d,axis));
                pairs.push_back({len+800.*penalty,{a,b,side,6100.,true}});
            }
        }
        std::stable_sort(pairs.begin(),pairs.end(),[](auto& a,auto& b){return a.first<b.first;});
        std::vector<Site> tried;
        for (const auto& [cost,s]:pairs) {
            if (tried.size()>=6) break;
            if (!usable(plan,s.b)) continue;
            if (std::any_of(tried.begin(),tried.end(),[&](auto& old){
                return glm::distance(old.a.p,s.a.p)<320. && glm::distance(old.b.p,s.b.p)<470.;
            })) continue;
            tried.push_back(s);
            if (!attempt(s)) continue;
            for (std::size_t j=0;j<count;++j) if (network.root(j)==root) access[j]=true;
            break;
        }
    }
}

}
