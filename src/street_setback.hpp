#pragma once
#include "parking_sites.hpp"
#include "plan.hpp"
#include "roads.hpp"
#include "road_components.hpp"

namespace town {

struct BridgeReservation {
    glm::dvec2 a, b;
    double width;
};
inline void reserveSpan(std::vector<BridgeReservation>& out,const RoadNet& net,const Viaduct& deck) {
    const auto& road=net.roads[deck.road];
    double arc=0.;
    for (std::size_t i=1;i<road.pts.size() && arc<deck.s1;++i) {
        const auto a=road.pts[i-1],b=road.pts[i];
        const double length=glm::distance(a,b),end=arc+length;
        if (end>deck.s0 && length>0.) {
            const auto from=glm::mix(a,b,std::clamp((deck.s0-arc)/length,0.,1.));
            const auto to=glm::mix(a,b,std::clamp((deck.s1-arc)/length,0.,1.));
            out.push_back({from,to,road.halfCorridor()+16.});
        }
        arc=end;
    }
}

inline std::vector<BridgeReservation> bridgeReservations(const Plan& plan,glm::dvec2 lo,glm::dvec2 hi) {
    std::vector<BridgeReservation> out;
    for (const auto& deck:plan.roads().viaducts) {
        if (!deck.localSpan() || !plan.roads().near(deck.road,(lo+hi)*.5,kLayoutSize)) continue;
        reserveSpan(out,plan.roads(),deck);
    }
    return out;
}

// Hillside roads can follow the block of slip roads in a finished plan.
inline auto lastSlip(const RoadNet& net) {
    return std::find_if(net.roads.rbegin(),net.roads.rend(),[](const auto& road){ return road.slip; });
}

// Keep later connector streets away from slip roads and the closed
// approach walls. This also applies to streets entering from another tile.
inline bool crossesInterchange(const RoadNet& net,glm::dvec2 a,glm::dvec2 b) {
    const auto mid=(a+b)*.5;
    const double length=glm::distance(a,b);
    if (length<.001) return false;
    const auto along=(b-a)/length;
    const glm::dvec2 half(10.,length*.5+10.);
    for (auto r=lastSlip(net);r!=net.roads.rend() && r->slip;++r)
        if (glm::distance(r->pts.front(),mid)<length*.5+450. && !footprintClearOfRoad(mid,along,half,*r)) return true;
    for (const auto& deck : net.viaducts) {
        if (!deck.crossing || !net.near(deck.road,mid,length*.5+30.)) continue;
        const auto& r=net.roads[deck.road];
        double arc=0.;
        for (std::size_t k=1;k<r.pts.size() && arc<deck.s1;++k) {
            const auto p=r.pts[k-1],q=r.pts[k];
            arc+=glm::distance(p,q);
            if (arc<=deck.s0+.001) continue;
            if (segmentCross(a,b,p,q) || segmentDistance(p,a,b)<24. || segmentDistance(q,a,b)<24. ||
                segmentDistance(a,p,q)<24. || segmentDistance(b,p,q)<24.) return true;
        }
    }
    return false;
}

// Trimming to a new interchange can leave a frontage without an exit.
// Give isolated blocks a short connection to the surface road beyond the
// ramp mouths. Existing cross-tile links already provide an exit.
inline void connectFrontages(RoadNet& district,const Plan& plan,glm::dvec2 lo,glm::dvec2 hi) {
    const auto& net=plan.roads();
    std::vector<const Road*> ramps;
    for (auto r=lastSlip(net);r!=net.roads.rend() && r->slip;++r)
        if (glm::distance(r->pts.front(),(lo+hi)*.5)<kLayoutSize+450.) ramps.push_back(&*r);
    if (ramps.empty() || district.roads.empty()) return;
    RoadComponents links(district);
    const auto count=district.roads.size();
    std::vector<bool> reached(count), close(count);
    std::vector<const Road*> roads;
    for (std::size_t j=0;j<net.roads.size();++j)
        if (!net.roads[j].slip && net.near(j,(lo+hi)*.5,kLayoutSize*.5+30.)) roads.push_back(&net.roads[j]);
    for (std::size_t i=0;i<count;++i) {
        const auto group=links.root(i);
        for (auto p : district.roads[i].pts) {
            if (glm::any(glm::lessThanEqual(p,lo+.01)) || glm::any(glm::greaterThanEqual(p,hi-.01))) reached[group]=true;
            for (auto r : ramps) if (glm::distance(p,r->pts[r->pts.size()/2])<360.) close[group]=true;
            for (auto r : roads) for (std::size_t k=1;k<r->pts.size();++k)
                if (segmentDistance(p,r->pts[k-1],r->pts[k])<.01) reached[group]=true;
        }
    }
    for (std::size_t i=0;i<count;++i) {
        const auto group=links.root(i);
        auto& street=district.roads[i];
        if (!close[group] || reached[group] || street.hood<0 || street.pts.size()<2) continue;
        double best=235.;
        glm::dvec2 from{},to{};
        for (const auto p : {street.pts.front(),street.pts.back()}) {
            const auto prior=p==street.pts.front()?street.pts[1]:street.pts[street.pts.size()-2];
            for (auto r : roads) {
                if (r->kind==RoadKind::Highway || r->dirt || r->hood>=0) continue;
                for (std::size_t k=1;k<r->pts.size();++k) {
                    const auto a=r->pts[k-1],b=r->pts[k],q=closestOnSegment(p,a,b);
                    const double gap=glm::distance(q,p);
                    if (gap<9. || gap>=best || glm::dot(q-p,p-prior)<0.) continue;
                    if (glm::any(glm::lessThan(q,lo)) || glm::any(glm::greaterThan(q,hi))) continue;
                    if (std::abs(glm::dot(glm::normalize(b-a),(q-p)/gap))>.7 || crossesInterchange(net,p,q)) continue;
                    bool clear=true;
                    for (int j=0;j<=10 && clear;++j) {
                        auto v=glm::mix(p,q,j*.1);
                        if (plan.waterReserved(v,12.) || plan.nearRail(v,18.) || plan.onAirfield(v,20.) ||
                            plan.onHarbour(v,20.) || slopeAt(plan.island(),v)>.105) clear=false;
                    }
                    if (clear) best=gap,from=p,to=q;
                }
            }
        }
        if (best>=235.) continue;
        if (from==street.pts.back()) street.deadEnd=false;
        district.roads.push_back({RoadKind::Collector,7.,1.5,-1,false,{from,to},0,street.town});
        reached[group]=true;
    }
    if (district.roads.size()!=count) nodeCrossings(district,false);
}

// Broad urban lakes are seeded within 138 m of the district centre. The
// metres beyond their banks include the full terrain grading apron.
inline const terrain::Pond* districtBasin(const Plan& plan,glm::ivec2 cell) {
    const auto& ponds=plan.island().ponds();
    for (auto id:ponds.near(layoutCentre(cell))) {
        const auto& lake=ponds.all()[id];
        if (lake.urban && lake.half.x>=180. && layoutAt(lake.centre)==cell) return &lake;
    }
    return nullptr;
}

struct StreetSetback {
    struct Route { const Road* road; RoadNet::Box bounds; };
    std::vector<Route> highways;
    std::vector<BridgeReservation> arterialDecks;
    const terrain::Pond* lake;
    StreetSetback(const RoadNet& net, glm::dvec2 centre, double reach,const terrain::Pond* basin=nullptr) : lake(basin) {
        for (const auto& deck:net.viaducts) {
            if (!deck.crossing || net.roads[deck.road].kind!=RoadKind::Arterial || !net.near(deck.road,centre,reach)) continue;
            reserveSpan(arterialDecks,net,deck);
        }
        for (std::size_t i=0; i<net.roads.size(); ++i)
            if ((net.roads[i].kind==RoadKind::Highway || net.roads[i].slip) && net.near(i,centre,reach)) {
                const auto& road=net.roads[i];
                RoadNet::Box box;
                for (const auto p:road.pts) {
                    box.lo=glm::min(box.lo,p);
                    box.hi=glm::max(box.hi,p);
                }
                // Conservative world bounds for either orientation of the
                // road footprint, including a possible dead-end turnaround.
                const double margin=2.*road.halfCorridor()+4.;
                highways.push_back({&road,{box.lo-margin,box.hi+margin}});
            }
    }
    bool clear(glm::dvec2 a,glm::dvec2 b,double corridor,const MetroPark* park) const {
        if (park && segmentDistance(park->centre,a,b)<=std::min(park->radius.y*.64,112.)) return false;
        if (lake && segmentDistance(lake->centre,a,b)<=lake->reach()+corridor+6.) return false;
        // Surface streets can meet a local arterial except where it
        // climbs to the deck. Keep the lower metro route unobstructed.
        for (const auto& span:arterialDecks) {
            const double margin=corridor+span.width;
            if (segmentDistance(a,span.a,span.b)<margin || segmentDistance(b,span.a,span.b)<margin ||
                segmentDistance(span.a,a,b)<margin || segmentDistance(span.b,a,b)<margin ||
                segmentCross(a,b,span.a,span.b)) return false;
        }
        if (highways.empty()) return true;
        const double length=glm::distance(a,b), setback=corridor+9.;
        if (length<.001) return false;
        const auto mid=(a+b)*.5;
        const glm::dvec2 half(setback,length*.5+setback);
        const double reach=half.x+half.y;
        for (const auto& [highway,bounds]:highways) {
            if (glm::any(glm::lessThan(mid+reach,bounds.lo)) ||
                glm::any(glm::greaterThan(mid-reach,bounds.hi))) continue;
            if (!footprintClearOfRoad(mid,(b-a)/length,half,*highway)) return false;
        }
        return true;
    }
    void trim(Road& street, const MetroPark* park = nullptr) const {
        if (highways.empty() && arterialDecks.empty() && !park && !lake) return;
        auto& pts=street.pts;
        std::size_t start=0, first=0, end=0;
        double run=0, longest=0;
        for (std::size_t i=1; i<pts.size(); ++i) {
            if (!clear(pts[i-1],pts[i],street.halfCorridor(),park)) { start=i; run=0; continue; }
            run+=glm::distance(pts[i-1],pts[i]);
            if (run>longest) { first=start; end=i; longest=run; }
        }
        if (end+1==pts.size() && first==0) return;
        pts.resize(end+1);
        pts.erase(pts.begin(),pts.begin()+std::ptrdiff_t(first));
        street.deadEnd=false;
    }
};
}
