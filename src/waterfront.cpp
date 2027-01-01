#include "waterfront.hpp"
#include "seafront.hpp"
#include "beach_streets.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <numbers>

namespace town {
using Point=glm::dvec2;

bool Waterfront::clearOfGates(Point p,double radius) const {
    for (const auto& gate:entrances)
        if (segmentDistance(p,ring[gate.station].at,gate.end)<radius) return false;
    return true;
}

namespace {
using Basin=terrain::Pond;

bool promenade(const Basin& lake) {
    return lake.urban && lake.half.x>=180.;
}

bool builtShore(const Plan& plan,const Basin& lake) {
    const auto district=plan.layout(layoutAt(lake.centre));
    if (!district) return false;
    int homes=0;
    for (const auto& plot:district->plots)
        if (!plot.park && !plot.square && glm::distance(plot.centre,lake.centre)<lake.reach()+230. && ++homes>=16)
            return true;
    return false;
}

void outline(Waterfront& site,const Basin& lake) {
    // Shared cross sections keep both the outer and inner seams closed
    // when neighbouring cells use different levels of detail.
    const int count=std::max(48,int(std::ceil(lake.half.x*(promenade(lake) ? 1.74 : 2.35))));
    site.ring.reserve(count);
    const auto at=[&](int i) {
        const double a=i*(2.*std::numbers::pi/count);
        return lake.edge({std::cos(a),std::sin(a)});
    };
    for (int i=0;i<count;++i) {
        const Point along=glm::normalize(at(i+1)-at(i-1));
        const Point n(along.y,-along.x);
        site.ring.push_back({at(i)-n*.78,n});
    }
}

struct Approach {
    double cost;
    Point end;
    const Road* road;
};

bool crossesPlot(Point a,Point b,const Plot& plot) {
    const auto local=[&](Point p) {
        return Point(glm::dot(p-plot.centre,plot.right()),glm::dot(p-plot.centre,plot.front));
    };
    const auto p=local(a),q=local(b),half=plot.size*.5+2.1;
    double lo=0.,hi=1.;
    for (int axis:{0,1}) {
        const double d=q[axis]-p[axis];
        if (std::abs(d)<1e-6) {
            if (std::abs(p[axis])>half[axis]) return false;
            continue;
        }
        const double u=(-half[axis]-p[axis])/d,v=(half[axis]-p[axis])/d;
        lo=std::max(lo,std::min(u,v));
        hi=std::min(hi,std::max(u,v));
    }
    return hi>=lo;
}

bool accessible(const Plan& plan,const RoadView& roads,const Approach& gate,Point start) {
    const Point end=gate.end;
    const auto low=glm::min(start,end)-75., high=glm::max(start,end)+75.;
    const auto lo=grid::cellAt(low.x,low.y),hi=grid::cellAt(high.x,high.y);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const auto plots=plan.plotsAt({x,z});
        for (const auto& ref:plots.plots)
            if (crossesPlot(start,end,*ref.plot)) return false;
    }
    // A gate may stop on a sidewalk or at a rural shoulder, never
    // across a second carriageway, railway, stream or sports pitch.
    // Large circuits can have thousands of neighbouring street
    // segments. Only the ones within the ramp's bounds matter.
    struct Kerb { Point a,b; const Road* road; double margin; };
    std::vector<Kerb> close;
    for (const auto& ref:roads.roads) {
        const auto& road=*ref.road;
        const double margin=road.width*.5+1.6;
        const auto lo=glm::min(start,end)-margin,hi=glm::max(start,end)+margin;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],b=road.pts[k];
            if (glm::any(glm::greaterThan(glm::min(a,b),hi)) || glm::any(glm::lessThan(glm::max(a,b),lo))) continue;
            close.push_back({a,b,&road,margin});
        }
    }
    const double length=glm::length(end-start);
    const int steps=int(std::ceil(length/3.));
    const auto& land=plan.island();
    double previous=land.ground(start);
    for (int j=1;j<=steps;++j) {
        const auto p=glm::mix(start,end,double(j)/steps);
        const double y=land.ground(p);
        if (std::abs(y-previous)>.26*length/steps+.06 || plan.nearRail(p,4.) ||
            (j>=2 && plan.waterReserved(p,1.8)) || plan.onAirfield(p,5.) || plan.onHarbour(p,5.)) return false;
        previous=y;
        if (const auto* park=plan.metroPark(layoutAt(p)); park && park->onPitch(p,4.)) return false;
        for (const auto& kerb:close) {
            if (kerb.road==gate.road && j+2>=steps) continue;
            if (segmentDistance(p,kerb.a,kerb.b)<kerb.margin) return false;
        }
    }
    return !gate.road->grade || std::abs(gate.road->gradeAt(arcLength(*gate.road,end))-previous)<.34;
}

double surveyRadius(const Plan& plan,const Basin& lake) {
    return lake.reach()+(plan.metroPark(layoutAt(lake.centre)) ? 680. : lake.urban ? 220. : 108.);
}

void connect(const Plan& plan,const Basin& lake,Waterfront& site) {
    const bool broad=promenade(lake);
    const double reach=surveyRadius(plan,lake);
    auto roads=plan.roadsNear(lake.centre-reach,lake.centre+reach);
    std::vector<Approach> choices;
    for (const auto& ref:roads.roads) {
        const auto& r=*ref.road;
        if (r.highwayRoute() || r.slip || r.layer>0 || (broad && r.sidewalk<1.) ||
            (ref.seedId<plan.roads().roads.size() && !plan.roadHasAccess(ref.seedId))) continue;
        for (std::size_t i=1;i<r.pts.size();++i) {
            const Point a=r.pts[i-1],d=r.pts[i]-a;
            const double length=glm::length(d);
            if (length<3. || segmentDistance(lake.centre,a,a+d)>reach) continue;
            const Point axis=d/length;
            const auto across=Point(-axis.y,axis.x);
            const double offset=glm::dot(lake.centre-a,across);
            const auto front=a+across*std::copysign(r.width*.5+std::max(.35,r.sidewalk*.5),offset);
            const double s=glm::dot(lake.centre-a,axis);
            if (broad) {
                if (length<13. || std::abs(offset)<r.halfCorridor()+6.) continue;
                const double centre=std::clamp(s,6.,length-6.);
                for (int j=-7;j<=7;++j) {
                    const double t=centre+14.*j;
                    if (t<6. || t>length-6.) continue;
                    const Point end=front+axis*t;
                    if (glm::length(end-lake.centre)<=reach)
                        choices.push_back({lake.bank(end),end,&r});
                }
                continue;
            }
            for (const double delta:{0.,-lake.half.x*1.6,lake.half.x*1.6}) {
                const double t=std::clamp(s+delta,1.,length-1.);
                if (delta!=0. && std::abs(t-s-delta)>1.) continue;
                const Point end=front+axis*t;
                const double distance=glm::length(end-lake.centre);
                if (distance>reach || std::abs(offset)<r.halfCorridor()+6.) continue;
                choices.push_back({distance+(r.sidewalk>0. ? 0. : 42.),end,&r});
            }
        }
    }
    std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b){return a.cost<b.cost;});
    unsigned trials=0;
    for (const auto& gate:choices) {
        unsigned index=0;
        double best=1.e10;
        for (unsigned j=0;j<site.ring.size();++j) {
            const double distance=glm::length(site.ring[j].at-gate.end);
            if (distance<best) best=distance,index=j;
        }
        const auto q=site.ring[index];
        if (best<9. || glm::dot(q.outward,gate.end-q.at)<.72*best ||
            !site.clearOfGates(q.at,lake.half.y*.91) || !site.clearOfGates(gate.end,14.)) continue;
        if (++trials>(broad ? 112u : 48u)) break;
        if (!accessible(plan,roads,gate,q.at)) continue;
        site.entrances.push_back({index,gate.end,gate.road->sidewalk>0.});
        if (!lake.urban || site.entrances.size()>=(broad ? 4u : 3u)) break;
    }
}

void furnish(Waterfront& site,const Basin& lake,Rng& rng) {
    using Use=Waterfront::Use;
    const unsigned start=site.entrances.front().station;
    const unsigned count=unsigned(site.ring.size());
    const auto add=[&](Use use) {
        for (unsigned j=0;j<count;++j) {
            const unsigned sector=promenade(lake) ? 1+2*unsigned(site.bays.size()) : 1;
            const unsigned i=(start+count*sector/12+j)%count;
            const auto& q=site.ring[i];
            if (!site.clearOfGates(q.at,8.)) continue;
            if (std::any_of(site.bays.begin(),site.bays.end(),[&](auto b) {
                return glm::length(q.at-site.ring[b.station].at)<14.;
            })) continue;
            // Keep the rectangular apron tangent to a gently turning bank.
            if (glm::dot(site.ring[(i+2)%count].outward,site.ring[(i+count-2)%count].outward)<.78) continue;
            site.bays.push_back({i,use});
            break;
        }
    };
    if (lake.urban) {
        add(Use::Counter);
        add(Use::Pavilion);
        if (lake.half.x>29.) add(Use::Terrace);
    } else if (rng.chance(.42f)) add(Use::Counter);
    add(Use::Lookout);
    if (lake.urban && lake.half.x>34.) add(Use::Counter);
    if (promenade(lake)) add(Use::Lookout);
}
}

struct Waterfronts::Record {
    explicit Record(unsigned id) : pond(id) {}
    unsigned pond;
    std::once_flag ready;
    std::optional<Waterfront> walk;
};

const Waterfront* Waterfronts::ocean(unsigned id) const {
    const auto& r=*sites_[id];
    return r.pond==~0u ? &*r.walk : nullptr;
}

const Waterfront* Waterfronts::find(const Plan& plan,unsigned id) const {
    if (ocean(id)) return nullptr;
    Record& entry=*sites_[id];
    std::call_once(entry.ready,[&]{
        const auto& lake=plan.island().ponds().all()[entry.pond];
        if (promenade(lake) && !builtShore(plan,lake)) return;
        const double width=promenade(lake) ? 2.67 : lake.urban ? 2.15 : 1.65;
        Waterfront site{entry.pond,lake.surface+.86f,width,{},{},{}};
        outline(site,lake);
        connect(plan,lake,site);
        if (site.entrances.empty()) return;
        Rng rng(rng::hash(plan.seed(),0xBA17,int(lake.centre.x),int(lake.centre.y)));
        furnish(site,lake,rng);
        entry.walk=std::move(site);
    });
    return entry.walk ? &*entry.walk : nullptr;
}

void Waterfronts::survey(const Plan& plan) {
    const auto ponds=plan.island().ponds().all();
    for (unsigned id=0;id<ponds.size();++id) {
        const auto& lake=ponds[id];
        const Point c=lake.centre;
        if (lake.half.y<12. || lake.islet>0.) continue;
        Rng rng(rng::hash(plan.seed(),0xC17C,int(c.x),int(c.y)));
        if (lake.half.x>79. && (!promenade(lake) || !rng.chance(.62f))) continue;
        if (!lake.urban && lake.rim!=Basin::Rim::Dam && !rng.chance(.055f)) continue;
        const auto index=unsigned(sites_.size());
        const double reach=surveyRadius(plan,lake)+5.;
        const auto low=c-reach,high=c+reach;
        const auto lo=grid::cellAt(low.x,low.y),hi=grid::cellAt(high.x,high.y);
        for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x)
            index_[grid::key({x,z})].push_back(index);
        sites_.push_back(std::make_shared<Record>(id));
    }
}

// Reserve the street and its frontage before the road graph is noded,
// graded and indexed. Pond circuits are surveyed later, after drainage.
void Waterfronts::buildCoast(const Plan& plan,terrain::Island& land,RoadNet& net,std::vector<Plot>& plots) {
    const auto publish=[&](std::optional<Waterfront> deck) {
        if (!deck) return;
        const auto id=unsigned(sites_.size());
        for (const auto& station:deck->ring) {
            const Point low=station.at-16.,high=station.at+16.;
            const auto lo=grid::cellAt(low.x,low.y),hi=grid::cellAt(high.x,high.y);
            for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
                auto& ids=index_[grid::key({x,z})];
                if (ids.empty() || ids.back()!=id) ids.push_back(id);
            }
        }
        auto record=std::make_shared<Record>(~0u);
        record->walk=std::move(deck);
        sites_.push_back(std::move(record));
    };
    for (const auto& city:plan.metro().metros()) {
        beach::Survey survey{plan,land,net,plots,city.town};
        publish(beachWalk(plan,city,[&](Waterfront& walk){return survey.stop(walk);}));
    }
    for (int i=0;i<int(plan.towns().size());++i) {
        const auto& town=plan.towns()[i];
        if (town.population<3000 || town.population>=100000 || land.shore(town.centre)>1800.) continue;
        publish(beach::Survey{plan,land,net,plots,i}.centre(town));
    }
}
}
