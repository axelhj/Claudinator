#pragma once

#include "block_division.hpp"
#include "city_mix.hpp"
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

struct Centre {
    const Plan& plan;
    const Settlement& site;
    RoadNet links;
    Workplaces workplaces;
    std::vector<Neighbourhood> hoods;
    std::vector<Plot> mergedLots;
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
        std::vector<Plot> mergedLots;
        std::array<Point,4> exits{};
        double radius=0.;
        Point centre{};
        Quarter use{};
    };

    void reshape(Block& b,int n,std::uint64_t seed) const {
        using Cell=glm::ivec2;
        const bool market=b.use==Quarter::Market;
        const int width=2*n+1-int(market),depth=2*n+1;
        const auto point=[&](Cell q) { return b.streets[q.y].pts[q.x]; };
        const auto index=[&](Cell q,Cell axis) { return axis.x ? q.y : depth+q.x; };
        bool open[8][8]{},busy[9][9]{};
        std::vector<Cell> cells;
        for (int y=0;y<depth-1;++y) for (int x=0;x<width-1;++x) {
            if (market && x==n-1 && (y==n-1 || y==n-2)) continue;
            cells.push_back({x,y});
            open[y][x]=true;
        }
        for (int x:{0,n,width-1}) busy[n][x]=true;
        for (int y:{0,n,depth-1}) busy[y][n]=true;
        if (market) for (int y=n-2;y<=n;++y) busy[y][n-1]=busy[y][n]=true;
        Rng r(seed);
        for (int k=int(cells.size())-1;k>0;--k) std::swap(cells[k],cells[r.below(k+1)]);

        const int count=(width-1)*(depth-1);
        std::vector<std::pair<int,int>> cuts;
        for (const Cell c:cells) {
            if (int(cuts.size())>=(count+8)/16) break;
            if (!open[c.y][c.x]) continue;
            const bool row=r.chance(.5f);
            for (bool horizontal:{row,!row}) {
                const Cell along(horizontal,!horizontal),across(!horizontal,horizontal);
                const auto d=c+across;
                if (d.x>=width-1 || d.y>=depth-1 || !open[d.y][d.x]) continue;
                const int line=index(d,along);
                if (b.streets[line].kind==RoadKind::Collector) continue;
                cuts.emplace_back(line,horizontal ? d.x : d.y);
                open[c.y][c.x]=open[d.y][d.x]=false;

                // Reserve frontage across the former divider before ordinary infill.
                const bool reverse=r.chance(.5f);
                const auto edge=d+int(reverse)*along;
                const auto& road=b.streets[index(edge,across)];
                const Point tangent=point(edge+across)-point(edge-across);
                const auto span=point(d+along)-point(d);
                auto& lot=b.mergedLots.emplace_back();
                lot.hood=road.hood;
                lot.size={r.uniform(50.f,64.f),std::min(42.,.51*glm::length(span))};
                lot.seed=rng::hash(seed,c.x,c.y);
                lot.verge=2.5f;
                blocks::faceStreet(lot,point(edge),point(d+int(!reverse)*along),tangent,road.halfCorridor());
                break;
            }
        }

        // Each divider adds one bounded face and splits the block in two.
        int pending=0;
        int wanted=(count-int(cuts.size())+int(r.below(9)))/9;
        for (const Cell c:cells) {
            if (!wanted) break;
            if (!open[c.y][c.x]) continue;
            const bool flip=r.chance(.5f);
            for (bool reverse:{flip,!flip}) {
                const auto a=c+Cell(reverse,0),z=c+Cell(!reverse,1);
                if (busy[a.y][a.x] || busy[z.y][z.x]) continue;
                const auto from=point(a),to=point(z);
                if (!blocks::diagonalFits(from,to,point({a.x,z.y}),point({z.x,a.y})) || !planStreet(from,to)) continue;
                const auto& side=b.streets.front();
                const auto p=blocks::freeDivider(rng::hash(seed,0xA178,c.x,c.y),from,to,
                    point({a.x,z.y}),point({z.x,a.y}),28.,pending,
                    [&](Point at){return planStreet(from,at) && planStreet(at,to);});
                Road cross{RoadKind::Street,side.width,side.sidewalk,side.hood,false,{from,to}};
                if (p) cross.pts.insert(cross.pts.begin()+1,*p);
                b.streets.push_back(std::move(cross));
                busy[a.y][a.x]=busy[z.y][z.x]=true;
                --wanted;
                break;
            }
        }

        // Descending cuts leave each earlier index valid on the original street.
        std::sort(cuts.rbegin(),cuts.rend());
        for (const auto& [line,k]:cuts) {
            auto& lane=b.streets[line];
            Road tail{RoadKind::Street,lane.width,lane.sidewalk,lane.hood,false,{}};
            tail.pts.assign(lane.pts.begin()+k+1,lane.pts.end());
            lane.pts.resize(k+1);
            if (tail.pts.size()>1) b.streets.push_back(std::move(tail));
        }
        std::erase_if(b.streets,[](const Road& road){ return road.pts.size()<2; });
    }

    bool grid(Block& b,Point at,Quarter use,int n,int hood,std::uint64_t id) const {
        const bool market=use==Quarter::Market;
        const bool regular=!tropical && continuousGrid(site.id,site.population);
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
        // Shift interior lines in pairs, keeping every gate and the market
        // square fixed. Industrial yards need space for two service fronts.
        const auto seed=rng::hash(site.id,id,0x679A);
        Rng offsets(seed);
        const double minimum=industry || campus || garden ? .85*span : .76*span;
        if (!regular) for (bool row:{true,false}) {
            auto& lines=row ? ys : xs;
            for (int k=1;k+1<(row ? depth : width);k+=2) {
                if (k==n || (market && (k==n-1 || (row && k==n-2)))) continue;
                const double room=(lines[k+1]-lines[k-1])*.5-minimum;
                if (room<=0.) continue;
                const double sign=offsets.chance(.5f) ? 1. : -1.;
                lines[k]=(lines[k+1]+lines[k-1])*.5+sign*room*offsets.uniform(.55f,1.f);
            }
        }
        Point node[9][9];
        double far=0.;
        const float bow=garden ? 12.f : old ? 5.f : 4.8f;
        for (int y=0;y<depth;++y) for (int x=0;x<width;++x) {
            const bool middle=x==n || (market && x==n-1);
            // Vary the shared boundary locally, leaving the market and
            // the four gates in their surveyed positions.
            const float drift=offsets.chance(.45f) ? std::min(9.4f,span/6.f) : bow;
            const Point offset{middle || y==n ? 0. : r.uniform(-drift,drift),
                               middle || y==n ? 0. : r.uniform(-drift,drift)};
            node[y][x]=at+Point(xs[x],ys[y])+(regular ? Point(0.) : offset);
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
        if (!regular && !industry && !campus && n>1) reshape(b,n,rng::hash(seed,n));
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
            if (planStreet(gate,gate+right*76.)) {
                links.roads.push_back({RoadKind::Collector,9.5,2.8,-1,false,{gate,gate+right*76.}});
                workplaces.serviceLot(plan,links.roads.back(),site.id);
                gate+=right*76.;
            }
        }
        for (auto& lot:b.mergedLots) {
            lot.zone=h.inCentre(lot.centre,kCentreFringe) ? grid::Zone::Downtown : h.zone;
            mergedLots.push_back(lot);
        }
        for (auto& r:b.streets) links.roads.push_back(std::move(r));
    }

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

}
