#pragma once

#include "interchange_paths.hpp"
#include "plan.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace town::flyovers {

using interchange::Path;
using interchange::Point;

inline bool business(District use) {
    return use==District::Industrial || use==District::Commercial ||
           use==District::Midtown || use==District::Downtown;
}

inline bool overlaps(const RoadNet& net,std::size_t road,double a,double b) {
    for (const auto& deck:net.viaducts)
        if (deck.road==road && deck.s1>a && deck.s0<b) return true;
    return false;
}

struct Crossing {
    std::size_t road,street;
    Point at;
    double arc;
    double rank;
};

// Resolve the lower road from the permanent alignment. Store no pointers
// into the independently streamed district tiles.
inline std::optional<Crossing> crossing(const Plan& plan,const Viaduct& deck) {
    if (!deck.crossing || deck.under.size()!=1) return {};
    const auto& road=plan.roads().roads[deck.road];
    const double s=deck.under.front();
    const auto at=Path(road).at(s);
    const auto& metro=plan.metro();
    if (!business(metro.district(at))) return {};
    for (auto id:metro.roadsIn(layoutAt(at))) {
        const auto& street=metro.roads()[id];
        if (segmentDistance(at,street.a,street.b)<.008)
            return Crossing{deck.road,id,at,s,0.};
    }
    return {};
}

// Metro arterials are clipped into local tiles only when streamed.
// Work with their permanent alignments. Keep a second tie to the road
// network before separating even one crossing in a city.
struct Survey {
    std::vector<std::vector<Crossing>> ties;
    std::vector<Crossing> candidates;

    Survey(const RoadNet& net,const MetroLayout& metro) : ties(metro.metros().size()) {
        for (std::size_t i=0;i<net.roads.size();++i) {
            const auto& road=net.roads[i];
            if (road.slip || road.dirt || road.hood>=0 ||
                (road.kind!=RoadKind::Highway && road.kind!=RoadKind::Arterial)) continue;
            const auto& pts=road.pts;
            double arc=0.;
            for (std::size_t k=1;k<pts.size();++k) {
                const auto a=pts[k-1],b=pts[k];
                const double length=glm::length(b-a);
                if (length<.001) { arc+=length; continue; }
                // Only visit tiles touched by the current segment, even
                // on a long offshore causeway between mainland regions.
                const int parts=std::max(1,int(std::ceil(length/kLayoutSize)));
                for (int j=0;j<parts;++j) {
                    const auto first=glm::mix(a,b,double(j)/parts),last=glm::mix(a,b,double(j+1)/parts);
                    const auto lo=layoutAt(glm::min(first,last)),hi=layoutAt(glm::max(first,last));
                    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
                        for (auto id:metro.roadsIn({x,z})) {
                            const auto& street=metro.roads()[id];
                            const auto hit=segmentCross(a,b,street.a,street.b);
                            if (!hit || std::min(int(hit->x*parts),parts-1)!=j) continue;
                            const auto at=glm::mix(a,b,hit->x);
                            if (layoutAt(at)!=glm::ivec2{x,z}) continue;
                            const double s=arc+hit->x*length;
                            Crossing c{i,id,at,s,0.};
                            ties[street.metro].push_back(c);
                            if (road.sidewalk>0. || road.width<7. || s<180. ||
                                std::min(hit->x,1.-hit->x)*length<.3 ||
                                std::min(hit->y,1.-hit->y)*glm::length(street.a-street.b)<29.) continue;
                            const auto use=metro.district(at);
                            if (!business(use)) continue;
                            const double cos=std::abs(glm::dot((b-a)/length,glm::normalize(street.b-street.a)));
                            if (cos>.68) continue;
                            c.rank=(use==District::Industrial || use==District::Commercial ? 3. : 1.)
                                   +(road.kind==RoadKind::Highway ? .8 : 0.)-cos;
                            candidates.push_back(c);
                        }
                    }
                }
                arc+=length;
            }
        }
        std::stable_sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.rank>b.rank;});
    }
};

// Check the complete approach, including both shoulders and enough
// room for the retaining walls. Neighbourhood streets to be generated
// later use the same corridor exclusion as a regional interchange.
struct Clearance {
    struct Band { Point a,b; double room; };
    std::vector<Band> roads;

    Clearance(const RoadNet& net,const MetroLayout& metro,const Crossing& c) {
        const double half=net.roads[c.road].width*.5+4.;
        const auto add=[&](Point a,Point b,double width) {
            if (segmentDistance(c.at,a,b)<365.) roads.push_back({a,b,width+half});
        };
        for (std::size_t i=0;i<net.roads.size();++i) {
            if (i==c.road || !net.near(i,c.at,365.)) continue;
            const auto& r=net.roads[i];
            for (std::size_t k=1;k<r.pts.size();++k) add(r.pts[k-1],r.pts[k],r.halfCorridor());
        }
        const auto lo=layoutAt(c.at-365.),hi=layoutAt(c.at+365.);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            for (auto id:metro.roadsIn({x,z})) if (id!=c.street) {
                const auto& other=metro.roads()[id];
                add(other.a,other.b,12.);
            }
    }

    bool clear(const Plan& plan,Point p) const {
        for (const auto& r:roads) if (segmentDistance(p,r.a,r.b)<r.room) return false;
        return plan.island().shore(p)>48. && !plan.onAirfield(p,42.) &&
               !plan.onHarbour(p,36.) && !plan.nearRail(p,32.) && !plan.waterReserved(p,24.);
    }
};

inline std::optional<Viaduct> fit(const Plan& plan,const RoadNet& net,const Crossing& c,const Path& upper) {
    const auto& street=plan.metro().roads()[c.street];
    const auto axis=upper.dir(c.arc);
    const double cos=std::abs(glm::dot(axis,glm::normalize(street.b-street.a)));
    if (cos>.68) return {};
    // Project the whole cap across the oblique lower carriageway. Put a
    // real pier on each side, then one short span out to either abutment.
    const double half=upper.r.width*.5;
    const double lower=street.kind==MetroRoadKind::Arterial ? 10. : kHighwayWidth*.5;
    const double gap=(lower+3.+half*cos)/std::sqrt(1.-cos*cos);
    Viaduct v;
    v.road=c.road;
    v.crossing=true;
    v.under={c.arc};
    v.piers={c.arc-gap,c.arc+gap};
    v.a0=v.piers.front()-27.;
    v.a1=v.piers.back()+27.;
    const auto& land=plan.island();
    const Clearance clear(net,plan.metro(),c);
    for (double s:v.piers) {
        const auto n=interchange::right(upper.dir(s));
        for (double x:{1.-half,0.,half-1.})
            if (segmentDistance(upper.at(s)+x*n,street.a,street.b)<lower+1.5) return {};
    }
    for (double ramp:{164.,202.,135.,236.}) {
        v.ramp=ramp;
        v.s0=v.a0-ramp;
        v.s1=v.a1+ramp;
        if (v.s0<24. || v.s1+24.>upper.arc.back() || overlaps(net,v.road,v.s0-36.,v.s1+36.)) continue;
        bool valid=true;
        for (double s=v.s0-18.;valid && s<=v.s1+18.;s+=10.) {
            if (glm::dot(axis,upper.dir(s))<.952 || !clear.clear(plan,upper.at(s))) valid=false;
        }
        if (!valid) continue;
        v.h0=roadHeight(land,upper.at(v.s0));
        v.h1=roadHeight(land,upper.at(v.s1));
        v.rise=0.;
        const auto base=[&](double s) { return glm::mix(v.h0,v.h1,(s-v.s0)/(v.s1-v.s0)); };
        for (double s=v.a0;s<=v.a1+2.;s+=4.) {
            const auto n=interchange::right(upper.dir(s));
            for (double x:{-half,0.,half}) {
                const double ground=roadHeight(land,upper.at(s)+x*n);
                v.rise=std::max(v.rise,ground+kClearance+kDeckDepth+1.-base(s));
            }
        }
        if (std::abs(v.h1-v.h0)/(v.s1-v.s0)+1.25*v.rise/v.ramp>.115) continue;
        double previous=v.h0;
        const int steps=int(std::ceil((v.s1-v.s0)/5.));
        for (int k=1;k<=steps;++k) {
            const double s=glm::mix(v.s0,v.s1,double(k)/steps);
            const double ground=roadHeight(land,upper.at(s));
            const double y=v.top(s,ground);
            if (y+.03<ground || std::abs(y-previous)*steps>.12*(v.s1-v.s0)) {
                valid=false;
                break;
            }
            previous=y;
        }
        if (valid) return v;
    }
    return {};
}

template<class Insert>
bool install(RoadNet& net,const Plan& plan,Insert insert) {
    const auto& metro=plan.metro();
    if (!plan.island().planetary() || plan.island().jungle() || metro.metros().empty()) return false;
    const Survey survey(net,metro);
    std::vector<Point> built;
    std::vector<int> count(metro.metros().size());
    for (const auto& c:survey.candidates) {
        const auto city=metro.roads()[c.street].metro;
        if (count[city]>=3 || std::any_of(built.begin(),built.end(),[&](Point p){return glm::distance(p,c.at)<930.;})) continue;
        const auto& exits=survey.ties[city];
        if (std::none_of(exits.begin(),exits.end(),[&](const auto& other) {
            const double d=glm::distance(c.at,other.at);
            return d>400. && d<6200. && !overlaps(net,other.road,other.arc-1.,other.arc+1.);
        })) continue;
        auto& road=net.roads[c.road];
        const Path upper(road);
        auto deck=fit(plan,net,c,upper);
        if (!deck) continue;
        // Resolve all four before editing. A long original segment may
        // contain both a ramp end and its abutment.
        for (auto p:{upper.at(deck->s0),upper.at(deck->a0),upper.at(deck->a1),upper.at(deck->s1)})
            insert(road,p);
        net.viaducts.push_back(std::move(*deck));
        built.push_back(c.at);
        ++count[city];
    }
    return !built.empty();
}

} // namespace town::flyovers
