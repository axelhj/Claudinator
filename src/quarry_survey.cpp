#include "quarry.hpp"

#include "plan.hpp"
#include "province.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <tuple>

namespace terrain {
namespace {

using Point=glm::dvec2;
using town::Plan;

struct Gate {
    std::uint64_t sector, rank;
    std::size_t road;
    Point point, along;
    double arc;
    bool extra;
};

// Anchor the survey to subdivisions of the world grid. Road numbering
// and the order in which adjacent provinces stream in cannot affect it.
std::vector<Gate> candidates(const Plan& plan) {
    constexpr double pitch=town::province::span/4.;
    const auto& net=plan.roads();
    const auto& f=plan.frame();
    const auto lo=town::province::lower(f),hi=town::province::upper(f);
    std::vector<Gate> gates;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if (r.hood>=0 || r.slip || r.sidewalk>0. || r.highwayRoute() ||
            (r.kind!=town::RoadKind::Arterial && r.kind!=town::RoadKind::Collector) ||
            r.width<6. || !plan.roadHasAccess(i)) continue;
        double arc=0.;
        for (std::size_t k=1;k<r.pts.size();++k) {
            const auto a=r.pts[k-1],b=r.pts[k];
            const double length=glm::length(b-a);
            arc+=length;
            if (length<7.5) continue;
            const auto p=(a+b)*.5;
            if (f.streaming && (glm::any(glm::lessThan(p,lo)) || glm::any(glm::greaterThanEqual(p,hi)))) continue;
            const auto rank=rng::hash(plan.seed(),0x9417,int(std::floor(4.*p.x)),int(std::floor(4.*p.y)));
            // The sparse sample still picks the original sectors. Survey
            // additional gates only to find a suitable shelf in those areas.
            const double sample=double(rank%1024)/length;
            if (sample>20.) continue;
            const auto tile=glm::ivec2(glm::floor(p/pitch));
            const auto within=glm::abs(p-(Point(tile)+.5)*pitch);
            if (std::max(within.x,within.y)>pitch*.5-1950.) continue;
            if (glm::distance(p,r.pts.front())<80. || glm::distance(p,r.pts.back())<80.) continue;
            gates.push_back({grid::pack(tile.x,tile.y),rank,i,p,(b-a)/length,arc-length*.5,sample>(f.streaming ? 1.7 : 6.)});
        }
    }
    std::sort(gates.begin(),gates.end(),[](const auto& a,const auto& b) {
        return std::tie(a.sector,a.extra,a.rank)<std::tie(b.sector,b.extra,b.rank);
    });
    return gates;
}

// The small pond field is generated on demand. A large working takes
// precedence over those proposals, but never over surveyed water. Check
// the whole footprint against channels, including streams whose narrow
// sampling band does not reach the centre of the cut.
bool wet(const Island& land,const Quarry& q,double r) {
    const auto c=q.centre;
    if (!q.largeWedge()) return land.reservesWater(c,r);
    if (land.nearRiver(c,r) || land.ponds().at(c,r)) return true;
    bool channel=false;
    land.watershed().visit(c-r,c+r,[&](std::size_t,const RiverReach& reach) {
        const auto& a=reach.from;
        const auto& b=reach.to;
        if (town::segmentDistance(c,a.position,b.position)<r+std::max(a.halfWidth,b.halfWidth))
            channel=true;
    });
    return channel;
}

bool rural(const Plan& plan,const Quarry& q) {
    const auto c=q.centre;
    const auto& land=plan.island();
    const double r=q.reach()+50.;
    if (land.massif().reserves(c,r) || land.shore(c)<r+50. || plan.onAirfield(c,r+100.) ||
        plan.onHarbour(c,r+80.) || wet(land,q,r) || plan.nearRail(c,r+48.)) return false;
    if (const auto& lake=plan.lake();lake && glm::all(glm::greaterThan(c+r,lake->lo)) &&
        glm::all(glm::lessThan(c-r,lake->hi))) return false;
    const auto lo=town::layoutAt(c-r),hi=town::layoutAt(c+r);
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
        const glm::ivec2 tile(x,z);
        if (plan.metro().tile(tile) || plan.metroPark(tile) || plan.riverSite(tile) ||
            !plan.metro().roadsIn(tile).empty() || plan.metro().reserveAt(tile)!=town::ReserveUse::None ||
            town::settlementDistrict(plan,tile)!=town::District::Rural) return false;
    }
    for (const auto& h:plan.hoods()) if (glm::distance(h.centre,c)<h.reach+r+80.) return false;
    for (const auto& p:plan.precincts()) if (glm::distance(p.centre,c)<r+85.) return false;
    for (const auto& p:plan.stops()) if (glm::distance(p.centre,c)<r+85.) return false;
    for (const auto& p:plan.showrooms()) if (glm::distance(p.plot,c)<r+100.) return false;
    for (const auto& p:plan.outposts()) if (glm::distance(p.centre,c)<r+125.) return false;
    return plan.tracksIn(c-r-80.,c+r+80.).empty();
}

bool clearOfRail(const Plan& plan,const Quarry& q,std::span<const town::Railway> express) {
    const double r=q.reach()+64.;
    const auto lo=grid::cellAt(q.centre.x-r,q.centre.y-r),hi=grid::cellAt(q.centre.x+r,q.centre.y+r);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const grid::CellCoord cell{x,z};
        const auto clear=[&](const town::Railway& line) {
            for (auto k:line.segmentsIn(cell))
                if (town::segmentDistance(q.centre,line.pts[k],line.pts[line.next(k)])<r) return false;
            return true;
        };
        if (!clear(plan.railway()) || !std::all_of(express.begin(),express.end(),clear)) return false;
        for (const auto& line:plan.localRail().lines) if (!clear(line.route)) return false;
        if (!plan.plotsIn(cell).empty()) return false;
    }
    for (const auto& s:plan.localRail().stations) {
        if (glm::distance(Point(s.platform.machine.x,s.platform.machine.z),q.centre)<r+60. ||
            (s.walk.road>=0 && town::segmentDistance(q.centre,s.walk.from,s.walk.to)<r)) return false;
    }
    return true;
}

bool clearance(const Plan& plan,const Quarry& q,const town::Road& access) {
    const double guard=q.reach()+35.;
    const auto& net=plan.roads();
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if (!net.near(i,q.centre,guard+r.halfCorridor())) continue;
        for (std::size_t k=1;k<r.pts.size();++k) {
            const auto a=r.pts[k-1],b=r.pts[k];
            const double gap=town::segmentDistance(q.centre,a,b)-r.halfCorridor();
            if (gap>=guard) continue;
            if (&r!=&access || gap<q.radius+25.) return false;
            auto p=q.local(a),end=q.local(b);
            if (town::cropLine(p,end,{-48.,-q.radius-77.},{118.,-q.radius+1.})) return false;
        }
    }
    return true;
}

// Grow the two horizontal dimensions together. The working face can
// get taller with the size of the hill, but only on a gentler scale.
double crownScale(double radius) {
    return std::sqrt(std::max(1.,radius/Quarry::compactRadius));
}

bool rockBed(const Plan& plan,const Quarry& q) {
    const auto& land=plan.island();
    const bool wide=q.largeWedge();
    const double scale=crownScale(q.radius);
    if (wide) {
        // The machinery yard remains at the road, even when the rock
        // face recedes hundreds of metres into the hillside.
        for (double x:{-29.,35.,99.}) for (double z:{-60.,-37.,-14.}) {
            const auto p=q.world({x,z-q.radius});
            if (std::abs(land.groundBeforeRoadCuts(p)-q.top)>7.) return false;
        }
    }
    // The full excavation must remain above water and below its old
    // surface. Limit the amount of fill that could be needed on the yard.
    for (int j=-3;j<=2;++j) for (int i=-2;i<=2;++i) {
        const auto p=q.world(Point(i,j)*(.5*q.radius));
        if (wide ? q.clearOf(p) : q.clearOf(p,.38*q.radius)) continue;
        const double h=land.groundBeforeRoadCuts(p);
        if (!wide && j< -1 && std::abs(h-q.top)>7.) return false;
        if (q.hillside) {
            if (h<q.top-5.*scale || h>q.top+47.*scale) return false;
        } else if (h<q.floor()+7. || (j>=-1 && std::abs(h-q.top)>.115*q.radius)) return false;
        if ((!wide && plan.waterReserved(p,62.)) || plan.land(p).cultivation>.48) return false;
    }
    return true;
}

// Even a straight, level road can have a sharp cut bank immediately
// outside the paved shoulder. Check the actual blended approach before
// accepting the site, including the first wheel tracks on either side.
bool entrance(const Island& land,const Quarry& q) {
    const auto at=[&](double along,double side=0.) {
        const auto p=q.gate()+q.inward*(q.shoulder+along)+q.right()*side;
        return q.surface(p,land.ground(p)).height;
    };
    double y=at(0.);
    for (int i=1;i<=16;++i) {
        const double next=at(i);
        if (std::abs(next-y)>.15) return false;
        if (i%4==0 && std::abs(at(i,-2.)-at(i,2.))>.39) return false;
        y=next;
    }
    return true;
}

// The gate must be at the foot of a natural rise with a broad, nearly
// level shelf behind it. Save the shelf as the crown of the working.
bool shelf(const Island& land,Quarry& q) {
    const auto at=[&](double x,double z) {
        return land.groundBeforeRoadCuts(q.world(Point(x,z)*q.radius))-q.top;
    };
    const auto scale=crownScale(q.radius);
    const auto h=at(0.,0.);
    if (h<8. || h>38.*scale) return false;
    const auto crown=at(0.,.59);
    if (crown<9. || crown>41.*scale) return false;
    for (double x:{-.35,0.,.35}) for (double z:{.35,.76})
        if (std::abs(at(x,z)-crown)>5.5*scale) return false;
    q.depth=std::max(17.*scale,crown);
    return true;
}

std::optional<Quarry> choose(const Plan& plan,const Gate& gate,std::span<const town::Railway> express,
                             bool hillside=false,double targetRadius=0.) {
    const auto& land=plan.island();
    const auto& net=plan.roads();
    const auto& road=net.roads[gate.road];
    const double y=land.groundBeforeRoadCuts(gate.point);
    if (y<39. || y>1040.) return {};
    for (const auto& deck:net.viaducts)
        if (deck.road==gate.road && gate.arc>deck.s0-90. && gate.arc<deck.s1+90.) return {};
    for (double d:{-32.,32.})
        if (std::abs(land.groundBeforeRoadCuts(gate.point+gate.along*d)-y)>1.75) return {};
    Rng roll(gate.rank);
    const auto axis=Point(-gate.along.y,gate.along.x)*(roll.chance(.5f) ? 1. : -1.);
    for (const auto side:{axis,-axis}) {
        const double radius=std::max(targetRadius,double(roll.uniform(122.f,Quarry::compactRadius)));
        const double depth=std::min(y-9.,radius*roll.uniform(.17f,.228f));
        Quarry q{roll.next(),{},side,radius,depth,y,road.halfCorridor(),roll.range(3,5),hillside};
        q.centre=gate.point+q.inward*q.setback()+q.right()*q.turn;
        if (q.largeWedge()) {
            // Keep the entire cell lookup halo inside this sector. The
            // kilometre index never has to resolve two competing cuts.
            constexpr double pitch=town::province::span/4.;
            const auto within=glm::abs(q.centre-(glm::floor(gate.point/pitch)+.5)*pitch);
            if (std::max(within.x,within.y)+q.reach()+grid::kCellSize>=pitch*.5) continue;
        }
        if (hillside ? !shelf(land,q) : std::abs(land.groundBeforeRoadCuts(q.centre)-y)>11.) continue;
        if (std::abs(land.groundBeforeRoadCuts(gate.point+side*22.)-y)>1.5) continue;
        if (!rural(plan,q) || !rockBed(plan,q) || !clearOfRail(plan,q,express)) continue;
        const double grade=road.grade ? road.gradeAt(gate.arc) : town::roadHeight(land,gate.point);
        if (std::abs(grade-y)>.62) continue;
        q.top=grade-.18;
        if (clearance(plan,q,road) && entrance(land,q)) return q;
    }
    return {};
}

// Select the same sectors as the compact survey. A larger cut may need
// a different entrance on the same road network, but its area is always
// measured against the original cut. No spiral pit gets resized.
std::optional<Quarry> hillsideSite(const Plan& plan,std::span<const Gate> gates,
                                   std::span<const town::Railway> express) {
    for (std::size_t i=0;i<gates.size();++i) {
        const auto small=choose(plan,gates[i],express,true);
        if (!small) continue;
        Rng size(rng::hash(plan.seed(),0x941A,gates[i].sector));
        if (size.chance(.10f)) return small;
        // Try the same entrance first, then other shelves. If necessary
        // try the bottom of the range before keeping a compact working.
        for (double area:{double(size.uniform(10.f,30.f)),10.}) {
            const double radius=small->radius*std::sqrt(area);
            for (std::size_t n=0;n<gates.size();++n) {
                const auto& gate=gates[(i+n)%gates.size()];
                if (auto q=choose(plan,gate,express,true,radius)) return q;
            }
        }
        return small;
    }
    return {};
}

}

std::shared_ptr<const Quarries> surveyQuarries(const town::Plan& plan,std::span<const town::Railway> express) {
    const auto proposals=candidates(plan);
    struct Sector {
        std::size_t first,end;
        std::optional<Quarry> site;
    };
    std::map<std::uint64_t,std::vector<Sector>> districts;
    for (std::size_t first=0;first<proposals.size();) {
        auto end=first+1;
        while (end<proposals.size() && proposals[end].sector==proposals[first].sector) ++end;
        const auto key=town::province::cell(proposals[first].point);
        auto& sector=districts[grid::pack(key.x,key.y)].emplace_back(Sector{first,end,{}});
        for (auto i=first;i<std::min(end,first+(plan.frame().streaming ? 32 : 128));++i) {
            if (proposals[i].extra) break;
            sector.site=choose(plan,proposals[i],express);
            if (sector.site) break;
        }
        first=end;
    }

    // Work province by province so a neighbouring window cannot change
    // a site's shape. Keep the original sectors where the grades allow it.
    std::vector<Quarry> sites;
    for (auto& [key,areas]:districts) {
        const auto count=std::count_if(areas.begin(),areas.end(),[](auto& a){return bool(a.site);});
        // Stable stochastic rounding keeps the overall share at one in
        // five even in provinces containing just one or two workings.
        const auto fraction=rng::hash(plan.seed(),0x9419,key)%5;
        auto wanted=(count+int(fraction))/5;
        const auto start=rng::hash(plan.seed(),0x9418,key)%areas.size();
        for (bool existing:{true,false}) for (std::size_t i=0;wanted && i<areas.size();++i) {
            auto& area=areas[(i+start)%areas.size()];
            if (bool(area.site)!=existing) continue;
            const auto gates=std::span(proposals).subspan(area.first,std::min<std::size_t>(1024,area.end-area.first));
            if (auto q=hillsideSite(plan,gates,express)) {
                area.site=q;
                --wanted;
            }
        }
        for (const auto& area:areas) if (area.site) sites.push_back(*area.site);
    }
    return sites.empty() ? nullptr : std::make_shared<const Quarries>(std::move(sites));
}

}
