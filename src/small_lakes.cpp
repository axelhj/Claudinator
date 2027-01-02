#include "small_lakes.hpp"
#include "quarry.hpp"

#include "plan.hpp"
#include "rng.hpp"

#include <atomic>
#include <numbers>

namespace terrain {

void Island::setSmallLakes(std::shared_ptr<const SmallLakes> field) {
    const auto all=ponds().all();
    ponds_=std::make_shared<const Ponds>(std::vector<Pond>(all.begin(),all.end()),std::move(field));
}

std::optional<Pond> Island::smallLake(glm::dvec2 p,double margin) const {
    return ponds_ && ponds_->field() ? ponds_->field()->at(*this,p,margin) : std::nullopt;
}

double Island::lakeDepth(glm::dvec2 p) const {
    if (const auto lake=smallLake(p)) return lake->depthAt(lake->bank(p));
    if (ponds_) if (const auto* lake=ponds_->at(p)) return lake->depthAt(lake->bank(p));
    return lake_ ? lake_->depth(p) : 0.0;
}

std::optional<double> Island::inlandWaterLevel(glm::dvec2 p) const {
    if (lake_ && lake_->depth(p) > 0.0) return lake_->surface;
    if (ponds_) if (const auto* lake=ponds_->at(p)) return lake->surface;
    if (const auto pool=smallLake(p)) return pool->surface;
    const auto water = watershed_.sample(p);
    if (water && water->signedBankDistance < 0.0) return water->surface;
    return std::nullopt;
}

bool Island::reservesWater(glm::dvec2 p, double riverBuffer) const {
    return nearRiver(p, riverBuffer) || (lake_ && lake_->depth(p) > 0.0)
        || (ponds_ && ponds_->at(p, riverBuffer)) || smallLake(p,riverBuffer).has_value();
}

namespace {
using Point=glm::dvec2;

// A per-thread cache avoids a lock per terrain sample. IDs separate two
// live plans even if the allocator reuses an address or their seeds match.
std::atomic<std::uint64_t> nextId{1};

struct Site {
    std::uint64_t serial=0;
    glm::ivec2 square{};
    Pond lake{};
    enum { Dry, Proposed, Ready } state=Dry;
};

Pond proposal(std::uint64_t seed,glm::ivec2 tile) {
    Rng r(rng::hash(seed,0xF061,tile.x,tile.y));
    const auto patch=rng::hash(seed,0xD095,tile.x>>4,tile.y>>4);
    if (r.uniform()>.024f+.132f*float(patch%256)/255.f) return {};
    Pond p;
    const double extent=r.uniform();
    const double width=10.4+(patch&256 ? 24.5 : 17.5)*extent*extent;
    p.half={width,std::max(7.5,width*double(r.uniform(.46f,.95f)))};
    p.blend=6.+width*.23;
    const double limit=64.-p.reach()-3.;
    const Point shift{r.uniform(-1.f,1.f),r.uniform(-1.f,1.f)};
    p.centre=(Point(tile)+.5)*128.+shift*limit;
    const double angle=r.uniform(0.f,float(std::numbers::pi));
    p.axis={std::cos(angle),std::sin(angle)};
    p.bend=r.uniform(-.098f,.098f);
    p.scallop=r.uniform(-.054f,.054f);
    p.depth=float(std::min(5.,p.half.y*double(r.uniform(.14f,.29f))));
    // Recesses in one bank and a short spur on the opposite side.
    // Keep the entire blend inside the original reservation.
    if (width>15. && r.chance(.73f))
        p.inlet=(r.chance(.5f) ? -1.f : 1.f)*r.uniform(.19f,.46f);
    return p;
}
}

void SmallLakes::protect(Point a,Point b,double buffer) {
    const auto lo=square(glm::min(a,b)-buffer),hi=square(glm::max(a,b)+buffer);
    if (hi.x-lo.x>3 && hi.y-lo.y>3 && glm::distance(a,b)>256.) {
        const auto half=.5*(a+b);
        protect(a,half,buffer);
        protect(half,b,buffer);
        return;
    }
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
        const glm::ivec2 key(x,z);
        occupied_[district(key)]|=bit(key);
    }
}

SmallLakes::SmallLakes(const town::Plan& plan,std::span<const town::Railway> otherExpress)
    : serial_(nextId.fetch_add(1)),seed_(plan.seed()) {
    const auto path=[&](const auto& points,double width) {
        for (std::size_t k=1;k<points.size();++k) protect(points[k-1],points[k],width);
    };
    for (const auto& road:plan.roads().roads) path(road.pts,road.halfCorridor()+16.);
    for (const auto& road:plan.metro().roads()) protect(road.a,road.b,35.);
    for (const auto& hood:plan.hoods()) protect(hood.centre,hood.centre,hood.reach+85.);
    for (const auto& [key,area]:plan.metro().districts())
        if (area.use!=town::District::Rural) {
            const auto c=town::layoutCentre(area.cell);
            protect(c,c,town::kLayoutSize*.5+40.);
        }
    for (const auto& plot:plan.plots()) protect(plot.centre,plot.centre,glm::length(plot.size)*.5+14.);
    for (const auto& track:plan.tracks()) if (!track.pts.empty()) {
        path(track.pts,16.);
        protect(track.pts.front(),track.pts.front(),90.);
    }
    const auto rail=[&](const town::Railway& route) {
        for (std::size_t i=0;i<route.pts.size();++i)
            protect(route.pts[i],route.pts[route.next(i)],36.);
    };
    rail(plan.railway());
    for (const auto& line:otherExpress) rail(line);
    for (const auto& line:plan.localRail().lines) rail(line.route);
    for (const auto& s:plan.localRail().stations) {
        const Point c(s.platform.machine.x,s.platform.machine.z);
        protect(c,c,120.);
        if (s.walk.road>=0) protect(s.walk.from,s.walk.to,12.);
    }
    for (const auto& stop:plan.stops()) protect(stop.centre,stop.centre,85.);
    for (const auto& shop:plan.showrooms()) protect(shop.plot,shop.plot,100.);
    for (const auto& site:plan.outposts()) protect(site.centre,site.centre,125.);
    for (const auto& port:plan.harbours()) protect(port.shore,port.shore,port.halfWidth+port.yardDepth+85.);
    for (const auto& strip:plan.airfields()) protect(strip.centre,strip.centre,strip.length*.5+strip.apronTo()+140.);
}

bool SmallLakes::fit(const Island& land,Pond& lake) {
    const auto p=lake.centre;
    const double reach=lake.reach();
    if (land.ponds().at(p,reach+48.) || land.nearRiver(p,reach+12.) ||
        land.shore(p)<reach+9. || (land.inlandLake() && land.inlandLake()->depth(p)>0.)) return false;
    // A final landing-strip survey can level a formerly steep hillside
    // after this lake index was built. A fresh worker must not suddenly
    // accept a lake there just because the new surface passes its slope test.
    for (const auto& pad:land.padsAt(p)) {
        const auto d=p-pad.centre;
        const Point local(glm::dot(d,pad.axis),d.x*pad.axis.y-d.y*pad.axis.x);
        if (glm::length(glm::max(glm::abs(local)-pad.half,0.))<reach+pad.blend) return false;
    }
    const double h=land.sampleGround(p,true);
    if (h<2.8) return false;
    // Keep an ordinary grade outside the basin. Cliff faces and narrow
    // mountain ridges fail even when their centres happen to be flat.
    double lo=h,hi=h;
    for (auto offset:{Point(reach,0.),Point(-reach,0.),Point(0.,reach),Point(0.,-reach)}) {
        const double y=land.sampleGround(p+offset,true);
        lo=std::min(lo,y);
        hi=std::max(hi,y);
        if (lo<1.6 || hi-lo>.085*reach+1.1) return false;
    }
    lake.surface=float(glm::mix(h,lo,.57)-.32);
    return true;
}

const Pond* SmallLakes::query(const Island& land,glm::ivec2 tile,Point p,double margin) const {
    static thread_local std::array<Site,256> sites;
    auto& site=sites[(unsigned(tile.x)*37u+unsigned(tile.y)*91u)&255u];
    if (site.serial!=serial_ || site.square!=tile) {
        site.serial=serial_;
        site.square=tile;
        site.lake=proposal(seed_,tile);
        site.state=site.lake.half.x>0. ? Site::Proposed : Site::Dry;
    }
    if (site.state==Site::Dry) return nullptr;
    auto& lake=site.lake;
    if (margin>=0.) {
        const auto d=p-lake.centre;
        if (glm::dot(d,d)>(lake.reach()+margin)*(lake.reach()+margin)) return nullptr;
    }
    if (site.state==Site::Proposed) {
        const auto found=occupied_.find(district(tile));
        if ((found!=occupied_.end() && (found->second&bit(tile))) || !fit(land,lake)) {
            site.state=Site::Dry;
            return nullptr;
        }
        site.state=Site::Ready;
    }
    // A site may already be cached when the quarry survey finishes.
    // Apply this exclusion to warm and cold queries alike, including
    // drawing, physics and the water reservation used by road planners.
    if (const auto* sites=land.quarries()) {
        const auto* q=sites->near(lake.centre);
        if (q && q->largeWedge() &&
            glm::distance(lake.centre,q->centre)<q->reach()+50.+lake.reach()) return nullptr;
    }
    return &lake;
}

double Island::ground(Point at) const {
    double height=sampleGround(at,true);
    if (ponds_ && ponds_->field() && height>=.1) height=ponds_->field()->shape(*this,at,height);
    return quarries_ ? quarries_->ground(at,height) : height;
}

const Quarry* Island::quarryNear(grid::CellCoord cell) const {
    return quarries_ ? quarries_->nearCell(cell) : nullptr;
}

bool Island::quarryReserved(Point p,double margin) const {
    const auto* site=quarries_ ? quarries_->near(p) : nullptr;
    return site && !site->clearOf(p,margin);
}

double SmallLakes::shape(const Island& land,Point at,double ground) const {
    const auto* lake=query(land,square(at),at,0.);
    if (!lake) return ground;
    const double d=lake->bank(at);
    if (d>=lake->blend) return ground;
    if (d<0.) return lake->surface-lake->depthAt(d);
    const double edge=lake->surface+std::min(.53,d*.16);
    return glm::mix(edge,ground,glm::smoothstep(1.,lake->blend,d));
}

std::optional<Pond> SmallLakes::at(const Island& land,Point p,double margin) const {
    const auto lo=square(p-margin),hi=square(p+margin);
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
        const auto* lake=query(land,{x,z},p,margin);
        if (lake && (margin>=6. || lake->bank(p)<margin)) return *lake;
    }
    return {};
}

}
