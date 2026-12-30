#pragma once

#include "plan.hpp"
#include "province.hpp"
#include "province_workplaces.hpp"
#include "regional_style.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace town::province {

enum class Quarter { Market, Homes, Campus, Foundry, Garden, Historic };

// Build an entire centre in its own local number space. Only the splice into
// the active window knows the final road, town and neighbourhood indices.
struct Centre {
    const Plan& plan;
    const Settlement& site;
    RoadNet links;
    Workplaces workplaces;
    std::vector<Neighbourhood> hoods;
    Point gate{};
    bool tropical=false;
    bool warm=false;

    Centre(const Plan& current,const Settlement& seed) : plan(current),site(seed) {
        tropical=current.island().jungle();
        warm=mediterraneanSun(current,seed.centre)>.5f;
        // Local plot allocation reserves entry zero for the surrounding
        // district. A real neighbouring town would turn its plots unstable.
        auto& edge=hoods.emplace_back();
        edge.centre=seed.centre+Point{8000.,0.};
        edge.reach=0.;
    }

    bool planStreet(Point a,Point b) const {
        const auto& land=plan.island();
        const int steps=std::max(1,int(std::ceil(glm::distance(a,b)/24.)));
        const double rise=.145*glm::distance(a,b)/steps;
        double last=0.;
        for (int i=0;i<=steps;++i) {
            const auto p=glm::mix(a,b,double(i)/steps);
            if (land.shore(p)<50. || land.reservesWater(p,15.) || plan.onAirfield(p,28.)) return false;
            const auto y=land.ground(p);
            if (y<2. || (i && std::abs(y-last)>rise)) return false;
            last=y;
        }
        return true;
    }

    struct Block {
        std::vector<Road> streets;
        std::array<Point,4> exits{};
        double radius=0.;
        Point centre{};
        Quarter use{};
    };

    // An east-west market street fronts a single open block. Cross streets
    // are laid out once as shared vertices, including the slight bends on
    // the outer blocks. Shrink the grid when the next block meets a slope.
    bool grid(Block& b,Point at,Quarter use,int n,int hood,std::uint64_t id) const {
        const bool market=use==Quarter::Market;
        const bool industry=use==Quarter::Foundry;
        const bool campus=use==Quarter::Campus;
        const bool old=use==Quarter::Historic;
        const bool garden=use==Quarter::Garden;
        const int width=market ? 2*n : 2*n+1,depth=2*n+1;
        Rng r(rng::hash(site.id,id,0x679));
        std::array<double,9> xs{},ys{};
        if (market) { xs[n-1]=-42.; xs[n]=42.; }
        const float span=industry ? 104.f : campus ? 97.f : old ? 58.f : 74.f;
        for (int k=1;k<=n;++k) {
            if (k<n || !market) {
                xs[n+k]=xs[n+k-1]+r.uniform(span-8.f,span+12.f);
                const int left=n-k-int(market);
                xs[left]=xs[left+1]-r.uniform(span-8.f,span+12.f);
            }
            ys[n+k]=ys[n+k-1]+r.uniform(span-8.f,span+13.f);
            ys[n-k]=ys[n-k+1]-(market && k==1 ? 76. : r.uniform(span-8.f,span+13.f));
        }
        Point node[9][9];
        double far=0.;
        const float bow=garden ? 12.f : old ? 5.f : 3.4f;
        for (int y=0;y<depth;++y) for (int x=0;x<width;++x) {
            const bool middle=x==n || (market && x==n-1);
            const auto offset=Point(middle || y==n ? 0. : r.uniform(-bow,bow),
                                    y==n || middle ? 0. : r.uniform(-bow,bow));
            node[y][x]=at+Point(xs[x],ys[y])+offset;
            far=std::max(far,glm::distance(node[y][x],at));
        }

        for (bool row:{true,false}) for (int k=0;k<(row ? depth : width);++k) {
            const bool main=k==n || (!row && market && k==n-1);
            const double pavement=old ? 1.65 : industry ? 1.85 : main ? 2.8 : 2.2;
            const double road=old ? 5.7 : industry ? 10. : main ? 9.5 : garden ? 6.4 : 7.;
            Road street{main ? RoadKind::Collector : RoadKind::Street,road,pavement,hood,false,{}};
            const int count=row ? width : depth;
            street.pts.reserve(count);
            for (int i=0;i<count;++i) {
                const Point p=row ? node[k][i] : node[i][k];
                if (i && !planStreet(street.pts.back(),p)) return false;
                street.pts.push_back(p);
            }
            b.streets.push_back(std::move(street));
        }
        b.use=use;
        b.centre=at;
        b.exits={node[n][width-1],node[depth-1][n],node[n][0],node[0][n]};
        b.radius=far*1.08+53.;
        return true;
    }

    void insert(Block&& b) {
        auto& h=hoods.emplace_back();
        h.centre=b.centre;
        h.angle=0.;
        h.reach=b.radius;
        h.density=b.use==Quarter::Garden ? .96f : 1.12f;
        h.zone=grid::Zone::Residential;
        if (b.use==Quarter::Foundry) h.zone=grid::Zone::Industrial;
        else if (!tropical) {
            if (b.use==Quarter::Market) {
                h.zone=site.population>=60000 ? grid::Zone::Downtown : grid::Zone::Residential;
                h.centreReach=site.population>=60000 ? 0. : 108.;
            } else if (b.use==Quarter::Historic) h.zone=grid::Zone::Downtown;
            else if (b.use==Quarter::Campus) h.zone=grid::Zone::Office;
        }
        // A short strip of large retail lots supports dealerships and
        // studios. Tropical shops still use the local 2–3 storey roofs.
        if (tropical && b.use==Quarter::Market) h.centreReach=123.;
        h.dense=b.use==Quarter::Homes || b.use==Quarter::Market;
        h.mediterranean=warm && b.use!=Quarter::Foundry;
        h.oldTown=b.use==Quarter::Historic;
        h.suburb=b.use==Quarter::Garden;
        h.districtGroup=std::uint8_t(128+(site.id&127));
        if (b.use==Quarter::Campus || b.use==Quarter::Foundry) {
            h.density=1.28f;
            workplaces.block(b.streets,int(hoods.size())-1,h.zone,site.id);
        }
        if (b.use==Quarter::Market) {
            const auto right=Point(1.,0.),front=Point(0.,1.);
            SquareSite sq;
            sq.hood=1;
            sq.front=front;
            sq.centre=b.centre-38.*front;
            sq.size={65.,57.};
            sq.civic=b.centre-101.*front;
            sq.civicSize={36.,29.};
            links.squares.push_back(sq);
            gate=b.exits[0];
            // Leave one unobstructed outgoing stub before the first
            // regional turn. Its far endpoint is the trunk-road anchor.
            if (planStreet(gate,gate+right*76.)) {
                links.roads.push_back({RoadKind::Collector,9.5,2.8,-1,false,{gate,gate+right*76.}});
                workplaces.serviceLot(plan,links.roads.back(),site.id);
                gate+=right*76.;
            }
        }
        for (auto& r:b.streets) links.roads.push_back(std::move(r));
    }

    // All secondary centres have a two-way road back to an intersection on
    // the main block. Leave the eastern approach open for regional routes.
    void branch(const std::array<Point,4>& exits,int side,Quarter use,int metres) {
        const Point direction=side==2 ? Point(-1.,0.) : Point(0.,side==1 ? 1. : -1.);
        const auto a=exits[side];
        const int hood=int(hoods.size());
        for (int n:{2,1}) {
            Block b;
            if (!grid(b,a+direction*double(metres),use,n,hood,side)) continue;
            const auto z=b.exits[(side+2)%4];
            if (glm::distance(a,z)<54. || !planStreet(a,z)) continue;
            const int count=int(std::ceil(glm::distance(a,z)/96.));
            Road link{RoadKind::Collector,8.5,2.25,-1,false,{}};
            for (int k=0;k<=count;++k) link.pts.push_back(glm::mix(a,z,double(k)/count));
            if (use==Quarter::Campus || use==Quarter::Foundry)
                workplaces.approach(link,hood,use==Quarter::Campus ? grid::Zone::Office : grid::Zone::Industrial,site.id);
            links.roads.push_back(std::move(link));
            insert(std::move(b));
            return;
        }
    }

    bool grow(Point at) {
        const int size=site.population>=400000 ? 4 : site.population>=25000 ? 3 : 2;
        for (int n=size;n>=2;--n) {
            Block b;
            if (!grid(b,at,Quarter::Market,n,1,0)) continue;
            const auto exits=b.exits;
            insert(std::move(b));
            if (site.population>=11000) branch(exits,2,Quarter::Homes,410);
            if (site.population>=32000 && !tropical) {
                branch(exits,1,Quarter::Campus,485);
                const bool old=!plan.island().desert() && site.id%3==1;
                branch(exits,3,old ? Quarter::Historic : site.id%3 ? Quarter::Foundry : Quarter::Garden,520);
            }
            return true;
        }
        return false;
    }
};

} // namespace town::province
