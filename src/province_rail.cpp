#include "province_routes.hpp"

#include "local_grade.hpp"
#include "province_service.hpp"
#include "station_clearance.hpp"

namespace town::province {
namespace rail {
namespace {

Zone locate(const RoadNet& net,const Sketch& area) {
    Zone zone{area,{}};
    for (const auto& t:area.settlements) {
        if (t.town<0) continue;
        Halt h{t.anchor,-1,t.town,t.population};
        for (int i=0;i<int(net.roads.size());++i) {
            const auto& road=net.roads[i];
            if (road.town!=h.town || road.pts.size()<2) continue;
            if (road.continental && road.hood<0 && road.sidewalk==0. && road.pts.front()==t.anchor) {
                h.at=road.pts.back();
                h.road=i;
                break;
            }
            if (std::find(road.pts.begin(),road.pts.end(),t.anchor)!=road.pts.end()) h.road=i;
        }
        if (h.road>=0) zone.stops.push_back(h);
    }
    return zone;
}

// Express terminals belong on an actual approach road outside the built
// layout. A changing express service must not reclaim houses and streets
// from an overlapping city's core as the active window advances.
Zone outskirts(const Plan& plan,const Zone& zone) {
    const auto& net=plan.roads();
    Zone result{zone.area,{}};
    constexpr double target=kLayoutSize*2.;
    for (auto stop:zone.stops) {
        const auto centre=plan.towns()[stop.town].centre;
        double best=1.e12;
        auto arrival=stop;
        for (int id=0;id<int(net.roads.size());++id) {
            const auto& road=net.roads[id];
            if (!road.continental || road.town>=0 || road.kind!=RoadKind::Arterial ||
                road.pts.size()<3 || !net.near(id,stop.at,1.)) continue;
            const auto& line=road.pts;
            const bool forward=line.front()==stop.at;
            if (!forward && line.back()!=stop.at) continue;
            for (std::size_t k=1;k+1<line.size();++k) {
                const auto p=line[forward ? k : line.size()-1-k];
                const auto d=glm::distance(p,centre);
                if (d>target+1600.) break;
                if (d<target-610. || std::abs(d-target)>=best || plan.metro().tile(layoutAt(p))) continue;
                if (plan.onHarbour(p,800.) || plan.island().shore(p)<720.) continue;
                best=std::abs(d-target);
                arrival.at=p;
                arrival.road=id;
            }
        }
        if (arrival.at!=stop.at) result.stops.push_back(arrival);
    }
    return result;
}

// Prefer larger population centres on express services. A stopping
// service instead takes the closest village on each side of the border.
std::optional<Path> connection(const Plan& plan,const Zone& from,const Zone& to,
                               const Outlet* edge,bool express) {
    struct Choice { Halt a,b; double rank; };
    std::vector<Choice> order;
    for (const auto& a:from.stops) for (const auto& b:to.stops) {
        if (!edge && a.town>=b.town) continue;
        const double length=edge ? glm::distance(a.at,edge->at)+glm::distance(b.at,edge->at)
                                 : glm::distance(a.at,b.at);
        if (length<6400.) continue;
        const double rank=length-(express ? 1.6 : 0.)*(a.population+b.population);
        order.push_back({a,b,rank});
    }
    std::stable_sort(order.begin(),order.end(),[](const auto& a,const auto& b){return a.rank<b.rank;});
    const Survey front(plan.island(),from.area,plan.airfields(),kLayoutSize+420.);
    const Survey back(plan.island(),to.area,plan.airfields(),kLayoutSize+420.);
    if (order.size()>16) order.resize(16);
    for (const auto& choice:order) for (int sign:{1,-1}) {
        auto path=makePath(front,back,choice.a,choice.b,edge,sign,58.);
        if (path) return path;
    }
    return {};
}

void expressLine(const Plan& plan,Railway& express,Path path) {
    express=std::move(path.line);
    for (std::size_t i=0;i<express.pts.size();++i) {
        const auto a=express.pts[i],b=express.pts[express.next(i)];
        const auto lo=glm::min(a,b)-kRailIndexReach,hi=glm::max(a,b)+kRailIndexReach;
        const auto start=grid::cellAt(lo.x,lo.y),end=grid::cellAt(hi.x,hi.y);
        for (int z=start.z;z<=end.z;++z) for (int x=start.x;x<=end.x;++x)
            express.index[grid::key({x,z})].push_back(std::uint32_t(i));
    }
    gradeRailway(express,plan.island(),plan.roads(),&plan);
}

}
}

void buildRail(const Plan& plan,std::span<const Sketch> sketches,terrain::Island& land,
               Railway& express,LocalRail& local,std::vector<Railway>& reserves) {
    std::vector<rail::Zone> zones;
    for (const auto& s:sketches) zones.push_back(rail::locate(plan.roads(),s));
    rail::throughServices(plan,zones,local);
    std::vector<rail::Zone> expressZones;
    for (const auto& z:zones) expressZones.push_back(rail::outskirts(plan,z));
    // A window can be ocean, border wilderness or an outlying islet.
    // Install train services only if two real platforms can be built.
    for (bool central:{true,false}) for (const auto& z:expressZones) {
        if ((z.area.key==plan.frame().province)!=central) continue;
        // A newly central province must not lift a local platform or
        // take back the rock underneath a previously surveyed pass.
        if (auto path=rail::connection(plan,z,z,nullptr,true)) {
            auto& line=express.empty() ? express : reserves.emplace_back();
            rail::expressLine(plan,line,std::move(*path));
        }
    }
    if (express.empty()) for (const auto& z:expressZones) for (const auto& edge:z.area.outlets) {
        if (!express.empty()) break;
        if (!edge.rail || edge.outward.x+edge.outward.y<0.) continue;
        const auto other=z.area.key+Key(edge.outward);
        const auto peer=std::find_if(expressZones.begin(),expressZones.end(),[&](const auto& s){return s.area.key==other;});
        if (peer==expressZones.end()) continue;
        auto path=rail::connection(plan,z,*peer,&edge,false);
        if (!path) continue;
        rail::expressLine(plan,express,std::move(*path));
    }
    regional::grade(plan,local,land,reserves);
}

}
