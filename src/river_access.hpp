#pragma once

#include "country_survey.hpp"
#include "district_junctions.hpp"
#include "plan.hpp"
#include "river_lots.hpp"
#include "road_runs.hpp"
#include "road_seams.hpp"

#include <span>

namespace town::river_access {
using Point=glm::dvec2;

struct Gate {
    std::size_t road;
    Point at;
};

inline std::optional<Gate> nearest(const Plan& plan,const RoadRuns& index,Point p,double reach) {
    std::optional<Gate> gate;
    const auto& net=plan.roads();
    index.visit(p-reach,p+reach,[&](const RoadRuns::Run& run) {
        const auto& r=net.roads[run.road];
        if (r.highwayRoute() || r.hood>=0 || r.slip || !plan.roadHasAccess(run.road)) return;
        for (auto k=run.first-1;k<run.end;++k) {
            const auto v=r.pts[k];
            const double d=glm::distance(p,v);
            if (d>=reach || !atGrade(net,run.road,v)) continue;
            reach=d;
            gate=Gate{run.road,v};
        }
    });
    return gate;
}

inline bool clear(const Plan& plan,const RoadRuns& index,const Gate& gate,
                  const std::vector<Point>& path,std::span<const Railway> express) {
    const auto& net=plan.roads();
    const auto& land=plan.island();
    const auto at=gate.at;
    if (std::abs(surfaceHeight(land,net,int(gate.road),at)-roadHeight(land,at))>.32) return false;
    const auto approaches=permanentApproaches(net,at);
    if (approaches.size()>2) return false;
    for (const auto d:approaches) if (glm::dot(d,glm::normalize(path[1]-at))>.78) return false;
    double y=land.ground(at);
    for (std::size_t i=0;i<path.size();++i) {
        const auto p=path[i];
        if (plan.waterReserved(p,12.) || plan.nearRail(p,24.) || plan.onAirfield(p,28.) ||
            plan.onHarbour(p,36.) || plan.trackDistance(p,14.)<14. ||
            plan.metro().district(p)!=District::Rural || plan.region(p).hood>=0) return false;
        for (const auto& line:express) if (line.distance(p,32.)<32.) return false;
        for (const auto& stop:plan.stops()) if (stop.contains(p,14.)) return false;
        for (const auto& shop:plan.showrooms()) if (glm::distance(p,shop.plot)<70.) return false;
        for (const auto& base:plan.outposts()) if (glm::distance(p,base.centre)<85.) return false;
        const double h=land.ground(p);
        if (h<1. || (i && std::abs(h-y)>.14*glm::distance(p,path[i-1]))) return false;
        y=h;
        bool blocked=false;
        index.visit(p-24.,p+24.,[&](const RoadRuns::Run& run) {
            if (run.road==gate.road && glm::distance(p,at)<20.) return;
            const auto& r=net.roads[run.road];
            for (auto k=run.first;k<run.end;++k)
                if (segmentDistance(p,r.pts[k-1],r.pts[k])<r.halfCorridor()+6.) blocked=true;
        });
        if (blocked) return false;
    }
    return true;
}

// A stream's bank is sampled out to 56 m. Only the front row can
// depend on that water, so bring the lane up behind those cottages.
inline std::vector<Point> drive(const RiverSite& site,Point gate,bool stream) {
    const auto rear=site.bank-site.front*(stream ? 79. : 123.);
    const auto delta=gate-rear;
    if (glm::dot(delta,site.front)>-38.) return {};
    Point side(site.front.y,-site.front.x);
    if (glm::dot(side,delta)<0.) side=-side;
    const auto corner=rear+side*113.;
    const double dist=glm::distance(corner,gate);
    const auto approach=(corner-gate)/dist;
    if (glm::dot(side,approach)>.55) return {};
    const auto a=corner-approach*24., b=corner-side*24.;
    std::vector<Point> path;
    const int steps=int(std::ceil((dist-24.)/8.));
    for (int i=0;i<steps;++i) {
        const double t=double(i)/steps;
        path.push_back(glm::mix(gate,a,t)+side*(std::min(35.,dist*.052)*16.*t*t*(1.-t)*(1.-t)));
    }
    for (int i=0;i<8;++i) {
        const double t=i/8.;
        path.push_back(glm::mix(glm::mix(a,corner,t),glm::mix(corner,b,t),t));
    }
    for (int i=0;i<=26;++i) path.push_back(glm::mix(b,rear-side*113.,i/26.));
    seams::connect(path);
    return path;
}

template<class Accept>
void survey(const Plan& plan,const RoadRuns& index,std::span<const Railway> express,Accept accept) {
    const auto& land=plan.island();
    // Try the existing wide-river sites first, then other bends on
    // wide channels, then smaller tributaries near the public network.
    for (int pass:{0,1,2}) for (const auto& r:land.watershed().reaches()) {
        const bool wide=r.from.halfWidth>=14.;
        if ((wide ? (r.id%53 ? 1 : 0) : 2)!=pass || r.from.halfWidth<5.1) continue;
        const auto d=r.to.position-r.from.position;
        if (glm::length(d)<(wide ? 60. : 42.)) continue;
        const auto centre=(r.from.position+r.to.position)*.5;
        auto gate=nearest(plan,index,centre,wide ? 4200. : 1500.);
        if (!gate) continue;
        auto front=glm::normalize(Point(d.y,-d.x));
        if (glm::dot(gate->at-centre,front)>0.) front=-front;
        const auto hit=land.watershed().sample(centre);
        if (!hit || hit->depth<=0.) continue;
        const RiverSite site{centre-front*hit->halfWidth,front};
        const auto p=site.meadow();
        const auto cell=layoutAt(p);
        const auto shift=glm::abs(p-layoutCentre(cell));
        if (std::max(shift.x,shift.y)>kLayoutSize*.5-172. || plan.villageAt(cell)>=0 ||
            plan.metro().district(p)!=District::Rural || land.ground(p)<hit->surface+.8 ||
            slopeAt(land,p)>.14 || plan.onAirfield(p,210.) || plan.nearRail(p,170.)) continue;
        if (std::any_of(express.begin(),express.end(),[&](const auto& line) {
            return line.distance(p,170.)<170.;
        })) continue;
        if (std::any_of(plan.riverSites().begin(),plan.riverSites().end(),[&](const auto& other) {
            return glm::distance(p,other.meadow())<18000.;
        })) continue;
        const bool stream=hit->kind==terrain::Watercourse::Stream;
        auto path=drive(site,gate->at,stream);
        if (path.empty() || !clear(plan,index,*gate,path,express)) continue;
        int plots=0;
        for (int i=-5;i<=5;++i) {
            const auto lot=riverLot(site,plan.seed(),0,i);
            if (!lot || !cottageWater(land,lot->at) || plan.waterReserved(lot->at,24.)) continue;
            if (slopeAt(land,lot->at)<.12 && plan.region(lot->at).hood<0) ++plots;
        }
        if (plots>=5) accept(site,std::move(path));
    }
}

}
