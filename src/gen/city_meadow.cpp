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
#include <optional>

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
    // 0 is unsurveyed, 1 reserved, 2 walkable. A higher number is
    // reserved exclusively for a single street's sidewalk approach.
    using Mark=std::uint16_t;
    struct Street { Point a,b; double edge; Mark id; };
    std::vector<Street> streets;
    std::array<Mark,n*n> blocked{};
    std::array<bool,n*n> footOnly{};
    std::size_t marks=0;

    static glm::ivec2 bin(Point p) { return glm::ivec2(glm::floor(p/double(step))); }
    void reserve(Point c,Point along,Point halfSpan,Mark label=1,double verge=0.) {
        halfSpan+=Point(2.84);
        const Point side{-along.y,along.x};
        const auto reach=glm::abs(along)*halfSpan.x+glm::abs(side)*halfSpan.y;
        const auto lo=glm::max(bin(c-reach-low),glm::ivec2(0));
        const auto hi=glm::min(bin(c+reach-low),glm::ivec2(n-1));
        for (int j=lo.y;j<=hi.y;++j) for (int i=lo.x;i<=hi.x;++i) {
            auto& flag=blocked[j*n+i];
            if (flag==1 || flag==label) continue;
            const auto d=low+(Point(i,j)+.5)*double(step)-c;
            const auto across=halfSpan.x-std::abs(glm::dot(d,along));
            const auto depth=halfSpan.y-std::abs(glm::dot(d,side));
            if (across<0. || depth<0.) continue;
            // Keep a full crown's clearance from lot boundaries. A short
            // walk can pass through that outer margin without a hedge.
            if (std::min(across,depth)<verge) {
                footOnly[j*n+i]=true;
                continue;
            }
            if (!flag) ++marks;
            flag=flag ? 1 : label;
        }
    }

    void mark(Point a,Point b,double width,Mark street=1) {
        const auto min=glm::min(a,b)-width-3.,max=glm::max(a,b)+width+3.;
        if (min.x>low.x+n*step || min.y>low.y+n*step || max.x<low.x || max.y<low.y) return;
        const double len=glm::length(a-b);
        if (len<=.01) return;
        reserve((a+b)*.5,(b-a)/len,{len*.5+width,width},street);
        if (street>2 && len>6.) streets.push_back({a,b,width-5.,street});
    }

public:
    Sites(const town::Plan& source,grid::CellCoord cell)
        : plan(source),low(grid::cellOrigin(cell)-double(pad)) {
        const auto roads=plan.roadsNear(cell,pad+36.);
        Mark next=3;
        for (const auto& ref:roads.roads) {
            const auto& road=*ref.road;
            const auto room=road.halfCorridor()+(road.highwayRoute() ? 14. : 5.);
            const bool curb=road.sidewalk>=2. && !road.grade && !road.highwayRoute() &&
                            !road.dirt && !road.slip && next<65535;
            const Mark label=curb ? next++ : 1;
            for (std::size_t k=1;k<road.pts.size();++k) mark(road.pts[k-1],road.pts[k],room,label);
            if (road.deadEnd && !road.pts.empty())
                reserve(road.pts.back(),{1.,0.},Point(road.halfCorridor()+7.5));
        }
        for (const town::Track& track:plan.tracksIn(low-14.,low+double(n*step+14)))
            for (std::size_t k=1;k<track.pts.size();++k) mark(track.pts[k-1],track.pts[k],9.);
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const auto lots=plan.plotsAt({cell.x+x,cell.z+z});
            for (const auto& ref:lots.plots) {
                const auto& plot=*ref.plot;
                reserve(plot.centre,plot.right(),.5*plot.size+6.,1,2.95);
            }
        }
        for (const auto& p:plan.precincts()) reserve(p.centre,p.front,{62.,62.});
        for (const auto& base:plan.outposts()) reserve(base.centre,{1.,0.},{140.,140.});
    }

    bool full() const { return marks==blocked.size(); }

    bool open(Point p,Mark access=0) {
        const auto b=bin(p-low);
        if (b.x<0 || b.y<0 || b.x>=n || b.y>=n) return false;
        if (!access && footOnly[b.y*n+b.x]) return false;
        auto& tag=blocked[b.y*n+b.x];
        if (tag) return tag==2 || (access>2 && tag==access);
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

    bool passage(Point a,Point b,Mark access=0) {
        const auto length=glm::distance(a,b);
        const int steps=int(std::ceil(length/3.));
        double last=plan.island().ground(a);
        for (int i=1;i<=steps;++i) {
            const auto p=glm::mix(a,b,double(i)/steps);
            if (!open(p,access)) return false;
            if (access && (plan.waterReserved(p,5.) || plan.onAirfield(p,5.) || plan.nearRail(p,8.)))
                return false;
            const double h=plan.island().ground(p);
            if (std::abs(h-last)>.12*length/steps) return false;
            last=h;
        }
        return true;
    }

    // Close only through setbacks belonging to one street. Junctions,
    // neighbouring lots and industrial entrances stay reserved.
    std::optional<Point> sidewalk(Point p) {
        const auto halfCell=grid::kCellSize*.5;
        const auto mid=low+double(pad)+halfCell;
        std::optional<Point> best;
        double reach=66.;
        for (const auto& street:streets) {
            const auto v=street.b-street.a;
            const auto length=glm::length(v);
            const auto t=glm::dot(p-street.a,v)/length;
            if (t<2.1 || t>length-2.1) continue;
            const auto out=p-(street.a+v*(t/length));
            const auto d=glm::length(out),run=d-street.edge+.21;
            if (run<6. || run>=reach) continue;
            const auto end=p-out*(run/d);
            if (glm::any(glm::greaterThan(glm::abs(end-mid),Point(halfCell-4.)))) continue;
            // The same street may curve into its own setback. Keep the
            // lip of a path on the outer sidewalk and off the carriageway.
            const auto intrusion=[&](const auto& other) {
                return other.id==street.id && town::segmentDistance(end,other.a,other.b)<other.edge-.33;
            };
            if (std::any_of(streets.begin(),streets.end(),intrusion)) continue;
            const auto& land=plan.island();
            if (!passage(p,end,street.id)) continue;
            const auto shift=[&](Point q) { return town::roadHeight(land,q)+.15-land.ground(q); };
            const auto side=v*(half/length);
            if (std::max(shift(end-side),shift(end+side))>.56) continue;
            reach=run;
            best=end;
        }
        return best;
    }
};

bool covers(const Walk& w,Point p,double margin) {
    const auto radius=joint+margin;
    if (glm::any(glm::greaterThan(p,glm::max(w.from,w.to)+radius)) ||
        glm::any(glm::lessThan(p,glm::min(w.from,w.to)-radius))) return false;
    const auto a=p-w.from,b=p-w.to;
    return glm::dot(a,a)<=radius*radius || (!w.sidewalk && glm::dot(b,b)<=radius*radius) ||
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

void entrances(Park& park,Sites& sites,grid::CellCoord cell,std::uint64_t seed) {
    if (park.paths.empty()) return;
    for (int j=0;j<side;++j) for (int i=0;i<side;++i) {
        const int x=cell.x*side+i,z=cell.z*side+j;
        const auto a=junction(seed,x,z);
        const auto touches=[&](const auto& w){ return w.from==a || w.to==a; };
        if (std::none_of(park.paths.begin(),park.paths.end(),touches)) continue;
        const auto end=sites.sidewalk(a);
        if (!end) continue;
        const auto out=glm::normalize(*end-a);
        const auto close=[&](const auto& w) {
            if (w.sidewalk && glm::distance(w.to,*end)<26.) return true;
            if (!touches(w)) return false;
            return glm::dot(glm::normalize((w.from==a ? w.to : w.from)-a),out)>.72;
        };
        if (!std::any_of(park.paths.begin(),park.paths.end(),close))
            park.paths.push_back({a,*end,rng::hash(seed,0xF365,x,z),true});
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
        entrances(park,sites,cell,plan.seed());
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
    // Also allow one short sidewalk connection per interior node.
    static_assert(side*(side+1)*2+side*side<=128);
    constexpr int bins=16;
    std::array<std::array<std::uint64_t,2>,bins*bins> masks{};
    const auto bin=[&](Point p) {
        return glm::clamp(glm::ivec2(p*(bins/grid::kCellSize)),glm::ivec2{0},glm::ivec2{bins-1});
    };
    for (std::size_t k=0;k<paths.size();++k) {
        const auto& w=paths[k];
        const auto lo=bin(glm::min(w.from,w.to)-origin-5.5),hi=bin(glm::max(w.from,w.to)-origin+5.5);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            masks[z*bins+x][k/64]|=std::uint64_t(1)<<(k%64);
    }
    std::erase_if(plants,[&](const auto& t) {
        const bool tree=hasImpostor(t.model);
        if (!tree && !shrub(t.model) && !isGrass(t.model)) return false;
        const Point p(t.pos.x,t.pos.z);
        const auto b=bin(p);
        const auto margin=tree ? 2.45 : shrub(t.model) ? 1.27 : 1.24;
        const auto& bits=masks[b.y*bins+b.x];
        for (int index=0;index<2;++index)
            for (auto mask=bits[index];mask;mask&=mask-1)
                if (covers(paths[index*64+std::countr_zero(mask)],origin+p,margin)) return true;
        return false;
    });
}

} // namespace gen::greenway
