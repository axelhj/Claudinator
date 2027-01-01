#pragma once

#include "gen/city_meadow.hpp"
#include "gen/road_parts.hpp"
#include "park_trails.hpp"
#include "plan_sites.hpp"

namespace gen::greenway {

// A park loop can be several cells away from its nearest pavement.
// Survey the district once and clip the same walks in every cell.
struct Gates {
    std::vector<Walk> paths;

    Gates(const town::Plan& plan,const town::MetroPark& park,glm::ivec2 tile) {
        const auto mid=town::layoutCentre(tile);
        const auto halfTile=town::kLayoutSize*.5;
        const auto roads=plan.roadsNear(mid-halfTile,mid+halfTile-.01);
        const auto lots=plan.layout(tile);
        const auto& land=plan.island();
        roadparts::Near near;
        near.net=&plan.roads();
        for (const auto& ref:roads.roads) near.roads.push_back(ref.road);
        near.collectBulbs();

        struct Option { Point from,to; double length; int quadrant; };
        std::vector<Option> options;
        const Point side{-park.along.y,park.along.x};
        for (int i=0;i<48;++i) {
            const double a=i*(std::numbers::pi/24.);
            const auto v=(park.along*(std::cos(a)*park.radius.x)+side*(std::sin(a)*park.radius.y))*pathRadius(a);
            const auto start=park.centre+v;
            for (const auto& ref:roads.roads) {
                const auto& road=*ref.road;
                if (road.grade || road.highwayRoute() || road.dirt || road.slip || road.sidewalk<sidewalkWidth) continue;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    const auto b=road.pts[k],c=road.pts[k-1],axis=b-c;
                    const auto span=glm::length(axis);
                    if (span<9.) continue;
                    const double t=glm::dot(start-c,axis)/span;
                    const bool bulb=t>=span && k+1==road.pts.size() && road.deadEnd && near.hasBulb(&road);
                    if (!bulb && (t<4. || t>span-4.)) continue;
                    const auto delta=(bulb ? b : c+axis*(t/span))-start;
                    const auto distance=glm::length(delta);
                    const auto reach=bulb ? roadparts::bulbRadius(road)+road.sidewalk : road.halfCorridor();
                    const auto run=distance-reach+.21;
                    if (run<8. || run>620. || glm::dot(delta,v)<0.) continue;
                    const auto end=start+delta*(run/distance);
                    if (glm::any(glm::greaterThan(glm::abs(end-mid),Point(halfTile-8.)))) continue;
                    const auto local=end-grid::cellOrigin(grid::cellAt(end.x,end.y));
                    if (glm::any(glm::greaterThan(glm::abs(local-grid::kCellSize*.5),Point(grid::kCellSize*.5-6.)))) continue;
                    options.push_back({start,end,run,i/12});
                }
            }
        }
        std::stable_sort(options.begin(),options.end(),[](auto& a,auto& b){ return a.length<b.length; });
        const auto clear=[&](Point a,Point b,double length) {
            for (const auto& ref:roads.roads) {
                const auto& road=*ref.road;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    const auto c=road.pts[k-1],d=road.pts[k];
                    const double room=road.halfCorridor()-.32;
                    if (town::segmentDistance(b,c,d)<room || town::segmentDistance(a,c,d)<room ||
                        town::segmentDistance(c,a,b)<room || town::segmentDistance(d,a,b)<room ||
                        town::segmentCross(a,b,c,d)) return false;
                }
            }
            const auto blocked=[&](const auto& plot) {
                return town::segmentDistance(plot.centre,a,b)<.5*glm::length(plot.size)+4.;
            };
            if (lots && std::any_of(lots->plots.begin(),lots->plots.end(),blocked)) return false;
            const auto lo=grid::cellAt(std::min(a.x,b.x)-80.,std::min(a.y,b.y)-80.);
            const auto hi=grid::cellAt(std::max(a.x,b.x)+80.,std::max(a.y,b.y)+80.);
            for (int j=lo.z;j<=hi.z;++j) for (int i=lo.x;i<=hi.x;++i)
                for (auto index:plan.plotsIn({i,j})) if (blocked(plan.plots()[index])) return false;
            const int count=int(std::ceil(length/4.));
            double previous=land.ground(a);
            for (int i=0;i<=count;++i) {
                const auto p=glm::mix(a,b,double(i)/count);
                const auto h=land.ground(p);
                if (std::abs(h-previous)>.16*length/count || park.onPitch(p,5.) || plan.waterReserved(p,5.) ||
                    plan.nearRail(p,8.) || plan.onAirfield(p,5.) || plan.onHarbour(p,5.)) return false;
                previous=h;
            }
            return std::abs(town::roadHeight(land,b)+.15-previous)<.56;
        };
        bool connected[4]{};
        for (const auto& o:options) {
            if (connected[o.quadrant]) continue;
            const auto conflict=[&](const Walk& w) {
                return glm::distance(w.from,o.from)<115. || glm::distance(w.to,o.to)<115. ||
                       town::segmentCross(w.from,w.to,o.from,o.to).has_value();
            };
            if (std::any_of(paths.begin(),paths.end(),conflict) || !clear(o.from,o.to,o.length)) continue;
            paths.push_back({o.from,o.to,rng::hash(plan.seed(),0xF368,tile.x,tile.y,o.quadrant),true});
            connected[o.quadrant]=true;
        }
    }

    static void append(Park& out,const town::Plan& plan,town::PlanSites* cache) {
        const auto mid=out.origin+grid::kCellSize*.5;
        const auto tile=town::layoutAt(mid);
        const auto* park=plan.metroPark(tile);
        if (!park) return;
        const auto key=grid::pack(tile.x,tile.y);
        std::shared_ptr<const Gates> gates;
        if (cache) {
            std::lock_guard lock(cache->greenwayLock);
            const auto it=cache->parkGates.find(key);
            if (it!=cache->parkGates.end()) gates=it->second;
        }
        if (!gates) {
            gates=std::make_shared<Gates>(plan,*park,tile);
            if (cache) {
                std::lock_guard lock(cache->greenwayLock);
                cache->parkGates.emplace(key,gates);
            }
        }
        for (const auto& w:gates->paths)
            if (town::segmentDistance(mid,w.from,w.to)<grid::kCellSize*.71+6.) out.paths.push_back(w);
    }
};
} // namespace gen::greenway
