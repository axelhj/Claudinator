#include "gen/city_meadow.hpp"
#include "gen/greenway_mesh.hpp"
#include "gen/vegetation.hpp"
#include "plan.hpp"
#include "plan_sites.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace gen::greenway {
namespace {

bool residential(town::District district) {
    using D=town::District;
    switch (district) {
        case D::Downtown: case D::Midtown: case D::Commercial:
        case D::InnerResidential: case D::Suburb: case D::Upscale: return true;
        default: return false;
    }
}

bool urban(const town::Plan& plan,Point p) {
    const auto tile=town::layoutAt(p);
    if (const auto* d=plan.metro().tile(tile)) return residential(d->use);
    if (plan.metro().reserveAt(tile)!=town::ReserveUse::None) return false;
    const auto hood=town::hoodAt(plan.island(),plan.hoods(),p);
    return town::cityAt(plan.hoods(),hood,p) && !plan.hoods()[hood.hood].village;
}

// Occupancy is rasterised once per local survey. Use an integer number of
// squares per world cell so two surveys share every edge exactly. Enlarging
// each exclusion by half a square diagonal keeps even its corners clear.
class Sites {
    static constexpr int step=4,pad=64,n=(int(grid::kCellSize)+pad*2)/step;
    const town::Plan& plan;
    Point low;
    std::array<unsigned char,n*n> blocked{};
    std::size_t marks=0;

    static glm::ivec2 bin(Point p) { return glm::ivec2(glm::floor(p/double(step))); }
    void reserve(Point c,Point along,Point halfSpan) {
        halfSpan+=Point(2.84);
        const Point side{-along.y,along.x};
        const auto reach=glm::abs(along)*halfSpan.x+glm::abs(side)*halfSpan.y;
        const auto lo=glm::max(bin(c-reach-low),glm::ivec2(0));
        const auto hi=glm::min(bin(c+reach-low),glm::ivec2(n-1));
        for (int j=lo.y;j<=hi.y;++j) for (int i=lo.x;i<=hi.x;++i) {
            auto& flag=blocked[j*n+i];
            if (flag) continue;
            const auto d=low+(Point(i,j)+.5)*double(step)-c;
            if (std::abs(glm::dot(d,along))>halfSpan.x || std::abs(glm::dot(d,side))>halfSpan.y) continue;
            flag=1;
            ++marks;
        }
    }

    void mark(Point a,Point b,double width) {
        const auto min=glm::min(a,b)-width-3.,max=glm::max(a,b)+width+3.;
        if (min.x>low.x+n*step || min.y>low.y+n*step || max.x<low.x || max.y<low.y) return;
        const double len=glm::length(a-b);
        if (len>.01) reserve((a+b)*.5,(b-a)/len,{len*.5+width,width});
    }

public:
    Sites(const town::Plan& source,grid::CellCoord cell)
        : plan(source),low(grid::cellOrigin(cell)-double(pad)) {
        const auto roads=plan.roadsNear(cell,pad+36.);
        for (const auto& ref:roads.roads) {
            const auto& road=*ref.road;
            const auto room=road.halfCorridor()+(road.layer || road.highwayRoute() ? 14. : 5.);
            for (std::size_t k=1;k<road.pts.size();++k) mark(road.pts[k-1],road.pts[k],room);
        }
        for (const town::Track& track:plan.tracksIn(low-14.,low+double(n*step+14)))
            for (std::size_t k=1;k<track.pts.size();++k) mark(track.pts[k-1],track.pts[k],9.);
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const auto lots=plan.plotsAt({cell.x+x,cell.z+z});
            for (const auto& ref:lots.plots) {
                const auto& plot=*ref.plot;
                reserve(plot.centre,plot.right(),.5*plot.size+6.);
            }
        }
        for (const auto& p:plan.precincts()) reserve(p.centre,p.front,{62.,62.});
        for (const auto& base:plan.outposts()) reserve(base.centre,{1.,0.},{140.,140.});
    }

    bool full() const { return marks==blocked.size(); }

    bool open(Point p) {
        const auto b=bin(p-low);
        if (b.x<0 || b.y<0 || b.x>=n || b.y>=n) return false;
        auto& tag=blocked[b.y*n+b.x];
        if (tag) return tag==2;
        const auto q=low+(Point(b)+.5)*double(step);
        const auto& land=plan.island();
        tag=1;
        const auto mid=low+double(pad)+grid::kCellSize*.5;
        if (glm::any(glm::greaterThan(glm::abs(q-mid),Point(grid::kCellSize*.5)))) {
            const auto c=grid::cellAt(q.x,q.y);
            if (!urban(plan,grid::cellOrigin(c)+grid::kCellSize*.5)) return false;
        }
        if (!urban(plan,q) || plan.parkCoverage(q)>.01f || plan.waterReserved(q,11.) ||
            plan.onAirfield(q,16.) || plan.onHarbour(q,16.) || plan.nearRail(q,23.) ||
            land.quarryReserved(q,25.) || land.ground(q)<2. || town::slopeAt(land,q)>.16) return false;
        tag=2;
        return true;
    }

    bool passage(Point a,Point b) {
        const auto length=glm::distance(a,b);
        const int steps=int(std::ceil(length/3.));
        double last=plan.island().ground(a);
        for (int i=1;i<=steps;++i) {
            const auto p=glm::mix(a,b,double(i)/steps);
            if (!open(p)) return false;
            const double h=plan.island().ground(p);
            if (std::abs(h-last)>.12*length/steps) return false;
            last=h;
        }
        return true;
    }
};

bool covers(const Walk& w,Point p,double margin) {
    const auto radius=joint+margin;
    if (glm::any(glm::greaterThan(p,glm::max(w.from,w.to)+radius)) ||
        glm::any(glm::lessThan(p,glm::min(w.from,w.to)-radius))) return false;
    const auto a=p-w.from,b=p-w.to;
    return glm::dot(a,a)<=radius*radius || glm::dot(b,b)<=radius*radius ||
           town::segmentDistance(p,w.from,w.to)<=half+margin;
}

constexpr int side=5;
constexpr double pitch=grid::kCellSize/side;

Point junction(std::uint64_t seed,int x,int z) {
    Rng rng(rng::hash(seed,0xF361,x,z));
    return (Point(x,z)+.5)*pitch+Point(rng.uniform(-11.f,11.f),rng.uniform(-11.f,11.f));
}

void links(Park& park,Sites& sites,grid::CellCoord cell,std::uint64_t seed) {
    // The overlap on every side includes any segment whose hedge,
    // crown clearance or paving projects over this cell boundary.
    for (int j=-1;j<=side;++j) for (int i=-1;i<=side;++i) {
        if (i==side || j==side || (i<0 && j<0)) continue;
        const int x=cell.x*side+i,z=cell.z*side+j;
        const auto a=junction(seed,x,z);
        if (!sites.open(a)) continue;
        for (int direction:{0,1}) {
            if ((!direction && j<0) || (direction && i<0)) continue;
            const auto id=rng::hash(seed,0xF362,x,z,direction);
            if (id%6==0) continue;
            const auto b=junction(seed,x+(direction==0),z+direction);
            if (!sites.open(b) || !sites.passage(a,b)) continue;
            park.paths.push_back({a,b,id});
        }
    }
}

void crowns(Park& park,Sites& sites,const town::Plan& plan,grid::CellCoord cell,
            std::vector<Plant>& plants) {
    const auto& land=plan.island();
    constexpr int density=16;
    constexpr double stride=grid::kCellSize/density;
    for (int j=0;j<density;++j) for (int i=0;i<density;++i) {
        const int x=cell.x*density+i,z=cell.z*density+j;
        Rng rng(rng::hash(plan.seed(),0xF363,x,z));
        const auto grove=rng::hash(plan.seed(),0xF364,x>>2,z>>2);
        if (!rng.chance(grove%7<2 ? .29f : .805f)) continue;
        const auto local=(Point(i,j)+.5)*stride+Point{rng.uniform(-4.f,4.f),rng.uniform(-4.f,4.f)};
        const auto p=park.origin+local;
        if (!sites.open(p) || park.paved(p,4.2)) continue;
        const auto model=land.desert() ? Model(int(Model::PalmA)+rng.below(3)) :
            land.jungle() ? Model::Ficus :
            rng.chance(.36f) ? Model::GrandHardwood : Model(int(Model::BroadleafA)+int((grove+rng.below(3))%5));
        const auto scale=matureScale(model,model==Model::GrandHardwood ? rng.uniform(23.f,32.f) : rng.uniform(12.f,20.f));
        const auto point=[&](Point q) { return glm::vec3(q.x,land.ground(park.origin+q),q.y); };
        const float tone=rng.uniform(.867f,1.094f);
        plants.push_back({model,point(local),rng.uniform(-3.14f,3.14f),scale,{tone*.964f,tone,tone*.942f}});
        if (!rng.chance(.51f)) continue;
        for (int k=0;k<3;++k) {
            const auto q=local+Point{rng.uniform(-3.45f,3.45f),rng.uniform(-3.45f,3.45f)};
            if (!sites.open(park.origin+q) || park.paved(park.origin+q,2.4)) continue;
            const auto bush=land.desert() ? Model::PalmettoA : rng.chance(.41f) ? Model::AzaleaA : Model::BushC;
            plants.push_back({bush,point(q),rng.uniform(-3.14f,3.14f),rng.uniform(.82f,1.4f),glm::vec3(tone)});
        }
    }
}
} // namespace

struct Bed {
    Park park;
    std::vector<Plant> plants;

    Bed(const town::Plan& plan,grid::CellCoord cell) : park{grid::cellOrigin(cell),{}} {
        Sites sites(plan,cell);
        if (sites.full()) return;
        links(park,sites,cell,plan.seed());
        crowns(park,sites,plan,cell,plants);
    }

    static std::shared_ptr<const Bed> fetch(const town::Plan& plan,grid::CellCoord cell) {
        // Only publish complete immutable surveys. The lock never spans
        // district layout access, which may itself need a worker or lock.
        if (!plan.sites_) return std::make_shared<Bed>(plan,cell);
        auto& store=*plan.sites_;
        auto& slot=store.greenways[(cell.x&15)+16*(cell.z&15)];
        {
            std::lock_guard lock(store.greenwayLock);
            if (slot && slot->park.origin==grid::cellOrigin(cell)) return slot;
        }
        auto bed=std::make_shared<Bed>(plan,cell);
        std::lock_guard lock(store.greenwayLock);
        slot=bed;
        return bed;
    }
};

Park survey(const town::Plan& plan,grid::CellCoord cell,std::vector<Plant>* plants,int lod) {
    const auto origin=grid::cellOrigin(cell);
    if (plan.showcase()!=town::Showcase::None || !urban(plan,origin+grid::kCellSize*.5)) return {origin,{}};
    auto data=Bed::fetch(plan,cell);
    if (plants) for (const auto& t:data->plants)
        if (lod<2 || hasImpostor(t.model)) plants->push_back(t);
    return data->park;
}

bool Park::paved(Point point,double margin) const {
    for (const auto& w:paths) if (covers(w,point,margin)) return true;
    return false;
}

void Park::clear(std::vector<Plant>& plants) const {
    if (paths.empty()) return;
    // Avoid testing every grass blade against an entire network.
    // The local graph has at most 5 x 6 links in either direction.
    static_assert(side*(side+1)*2<=64);
    constexpr int bins=16;
    std::array<std::uint64_t,bins*bins> masks{};
    const auto bin=[&](Point p) {
        return glm::clamp(glm::ivec2(p*(bins/grid::kCellSize)),glm::ivec2{0},glm::ivec2{bins-1});
    };
    for (std::size_t k=0;k<paths.size();++k) {
        const auto& w=paths[k];
        const auto lo=bin(glm::min(w.from,w.to)-origin-5.5),hi=bin(glm::max(w.from,w.to)-origin+5.5);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            masks[z*bins+x]|=std::uint64_t(1)<<k;
    }
    std::erase_if(plants,[&](const auto& t) {
        const bool tree=hasImpostor(t.model);
        if (!tree && !shrub(t.model) && !isGrass(t.model)) return false;
        const Point p(t.pos.x,t.pos.z);
        const auto b=bin(p);
        const auto margin=tree ? 2.45 : shrub(t.model) ? 1.27 : .28;
        for (auto mask=masks[b.y*bins+b.x];mask;mask&=mask-1) {
            const auto& w=paths[std::countr_zero(mask)];
            if (covers(w,origin+p,margin)) return true;
        }
        return false;
    });
}

} // namespace gen::greenway
