#include "abandoned.hpp"
#include "plan.hpp"
#include "plan_sites.hpp"
#include "province_survey.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace town {
namespace abandoned {

std::span<const Field> sites(const Plan& plan) {
    if (!plan.sites_) return {};
    return plan.sites_->abandonedFields;
}

namespace {
using Point=glm::dvec2;

// A dormant strip gets no access spur or passenger/flight services. Reserve
// enough land that neither end is within walking distance of a street.
bool remote(const Plan& plan,Point c,std::span<const Railway> reserves) {
    const auto& land=plan.island();
    const double r=plan.frame().streaming ? 1600. : 850.;
    if (land.massif().reserves(c,640.) || land.quarryReserved(c,860.) ||
        land.shore(c)<930. || plan.waterReserved(c,520.) ||
        plan.onAirfield(c,3800.) || plan.onHarbour(c,2500.)) return false;
    for (const auto& t:plan.towns()) if (glm::distance(c,t.centre)<3800.) return false;
    for (const auto& h:plan.hoods()) if (glm::distance(c,h.centre)<h.reach+r) return false;
    for (const auto& p:plan.precincts()) if (glm::distance(c,p.centre)<r+120.) return false;
    for (const auto& p:plan.stops()) if (glm::distance(c,p.centre)<r+120.) return false;
    for (const auto& p:plan.showrooms()) if (glm::distance(c,p.plot)<r+120.) return false;
    for (const auto& p:plan.outposts()) if (glm::distance(c,p.centre)<r+250.) return false;
    if (!plan.tracksIn(c-r,c+r).empty()) return false;
    const auto lo=layoutAt(c-r),hi=layoutAt(c+r);
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
        const glm::ivec2 tile(x,z);
        if (plan.frame().streaming && !province::wilderness(land,layoutCentre(tile))) return false;
        if (plan.metro().tile(tile) || plan.metroPark(tile) || plan.riverSite(tile) ||
            !plan.metro().roadsIn(tile).empty() || plan.metro().reserveAt(tile)!=ReserveUse::None ||
            settlementDistrict(plan,tile)!=District::Rural) return false;
    }
    const auto first=grid::cellAt(c.x-r,c.y-r),last=grid::cellAt(c.x+r,c.y+r);
    for (int z=first.z;z<=last.z;++z) for (int x=first.x;x<=last.x;++x) {
        const grid::CellCoord cell{x,z};
        const auto track=[&](const Railway& line) { return !line.segmentsIn(cell).empty(); };
        if (!plan.plotsIn(cell).empty() || track(plan.railway()) ||
            std::any_of(reserves.begin(),reserves.end(),track)) return false;
        for (const auto& line:plan.localRail().lines) if (track(line.route)) return false;
    }
    return true;
}

std::optional<Field> survey(const Plan& plan,Point c,double angle) {
    const auto& land=plan.island();
    const double height=land.ground(c);
    if (height<5. || height>770.) return {};
    // Put the strip across the grade, choosing the gentler climb direction.
    const auto sample=[&](Point delta) { return land.ground(c+delta)-land.ground(c-delta); };
    const Point slope{sample({90.,0.}),sample({0.,90.})};
    if (glm::length(slope)>17.) return {};
    if (glm::length(slope)>1.) angle=std::atan2(slope.x,-slope.y);
    for (double offset:{0.,.39,-.39,1.57}) {
        Point axis{std::cos(angle+offset),std::sin(angle+offset)};
        if (sample(axis*415.)>0.) axis=-axis;
        Field a{c,axis,{-axis.y,axis.x},height};
        // Keep the entire hangar in its owner's collision cell.
        const auto h=a.hangar();
        const auto q=h-grid::cellOrigin(grid::cellAt(h.x,h.y));
        if (std::min(q.x,q.y)<43. || std::max(q.x,q.y)>grid::kCellSize-43.) continue;
        bool ok=true;
        for (double u:{-310.,310.,-200.,200.,-100.,100.,0.}) {
            for (double v:{0.,-50.,50.}) {
                const auto p=a.at(u,v);
                if (std::abs(land.ground(p)-height)>7. || plan.waterReserved(p,104.)) { ok=false; break; }
            }
            if (!ok) break;
        }
        if (!ok) continue;
        for (int u=355;u<=1015;u+=55) {
            for (double v:{0.,-50.,50.})
                if (land.ground(a.at(u,v))>height+(u-295)*.093) ok=false;
            if (!ok) break;
        }
        if (ok) return a;
    }
    return {};
}

std::optional<Field> find(const Plan& plan,std::span<const Railway> reserves,province::Key key,std::uint64_t seed,int trials) {
    Rng rng(seed);
    const auto& land=plan.island();
    const bool streamed=plan.frame().streaming;
    const auto origin=streamed ? province::centre(key) : land.mainCentre();
    const auto reach=streamed ? province::span*.41 : land.mainlandRadius()*.91;
    const auto limits=plan.bounds().half()-6500.;
    const double separation=streamed ? 1600. : 850.;
    // Interior-only searches avoid shifting the site during a province handoff.
    // Use fixed candidate ordinals. Rejections never consume extra random draws.
    for (int n=0;n<trials;++n) {
        const auto cell=layoutAt(origin+Point{rng.uniform(-1,1),rng.uniform(-1,1)}*reach);
        const auto c=layoutCentre(cell)+Point{rng.uniform(-90,90),rng.uniform(-90,90)};
        const auto angle=rng.uniform(-3.14f,3.14f);
        if (glm::any(glm::greaterThan(glm::abs(c),limits))) continue;
        if (streamed && !province::wilderness(land,c)) continue;
        if (land.shore(c)<930.) continue;
        auto site=survey(plan,c,angle);
        if (!site || !remote(plan,c,reserves)) continue;
        if (plan.roadsNear(c-separation,c+separation).roads.empty()) return site;
    }
    return {};
}
} // namespace
} // namespace abandoned

void PlanSites::placeAbandoned(const Plan& plan,terrain::Island& land,glm::ivec2 home) {
    const auto& f=plan.frame();
    const auto first=f.streaming ? province::first(f) : glm::ivec2{};
    const auto last=f.streaming ? province::last(f) : glm::ivec2{};
    for (int z=first.y;z<=last.y;++z) for (int x=first.x;x<=last.x;++x) {
        const glm::ivec2 key{x,z};
        const auto seed=rng::hash(plan.seed(),0xA1BB,x,z);
        // Preserve the original survey as the first choice. Previously only
        // one province in five was searched, plus the guaranteed home survey.
        const int surveys=f.home() && key==home ? 5 : 1;
        for (int i=0;i<surveys;++i) {
            const auto candidate=i ? rng::hash(seed,0xA1BC,i) : seed;
            if (auto site=abandoned::find(plan,expressRoutes,key,candidate,surveys>1 ? 1800 : 360)) {
                land.level({site->centre,site->along,{310.,56.},site->height,95.});
                abandonedFields.push_back(*site);
            }
        }
    }
}

} // namespace town
