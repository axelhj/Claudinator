#pragma once
#include "gen/tree_habitat.hpp"
#include "gen/city_ground.hpp"

#include "gen/trails.hpp"
#include "gen/vegetation.hpp"
#include "rng.hpp"

namespace gen {

// Small shaded seating areas on free corners in the paved parts of town.
template<class Context>
void cornerGardens(Context& c,const CityGround& city) {
    if (!c.plan.island().planetary()) return;
    for(const auto& site:city.gardens()) {
        const auto p=site.at,n=site.front;
        const auto t=glm::dvec2(n.y,-n.x);
        Rng r(site.seed);
        if(c.owns(p) && c.clearOfTrees(p,4.2)) {
            const auto model=townTree(r,c.plan,p);
            c.put(model,p,r,.89f);
        }
        const bool jungle=c.plan.island().jungle();
        if (jungle && site.seed%3) {
            const auto at=p+t*(site.seed%2 ? 2.65 : -2.65)-n*1.1;
            if (c.owns(at) && c.clearOfTrees(at,2.4)) {
                Rng sapling(rng::hash(site.seed,0xF101));
                c.put(Model(int(Model::PalmA)+int(site.seed%3)),at,sapling,.63f);
            }
        }
        if(!c.bushes) continue;
        const auto seat=p+n*2.35;
        if(site.seed%3 && c.owns(seat) && c.clearOfTrees(seat,1.8))
            c.bench(seat,n,c.plan.island().ground(seat));
        Rng flowers(rng::hash(site.seed,0xF107));
        for(int k=-2;k<=2;++k) {
            const auto at=p+t*(1.15*k)+n*(.29*k*k-1.6);
            const float size=flowers.uniform(.72f,1.14f);
            if(c.owns(at) && c.clearOfTrees(at,.83)) {
                Rng bush(rng::hash(site.seed,0x4B,k));
                const auto model=k%2 ? Model::BushB : (site.seed%2 ? Model::AzaleaA : Model::AzaleaB);
                c.put(jungle && k%2 ? Model::PalmettoA : model,at,bush,size);
            }
            if (jungle && k!=0) {
                const auto q=p+t*(k*.85)+n*.73;
                if (!c.owns(q) || !c.clearOfTrees(q,.85)) continue;
                Rng fringe(rng::hash(site.seed,0xF103,k));
                c.put(k%2 ? Model::ElephantEar : Model::Heliconia,q,fringe,.96f);
            }
        }
    }
}


// Group flowering shrubs around intermittent shade trees. Leave views
// along the approach paths and keep the open side of each counter clear.
template<class Context>
void waterfrontTrees(Context& c) {
    const auto& walks=c.plan.waterfronts();
    for (const auto id:walks.in(c.cell)) {
        const auto* site=walks.find(c.plan,id);
        if (!site) continue;
        const auto& lake=c.plan.island().ponds().all()[site->pond];
        if (!lake.urban) continue;
        for (unsigned j=1;j<site->ring.size();j+=4) {
            Rng r(rng::hash(c.plan.seed(),0xFE77,int(lake.centre.x),int(lake.centre.y),j));
            const auto& q=site->ring[j];
            const auto tangent=glm::dvec2(-q.outward.y,q.outward.x);
            const auto tree=q.edge(r.uniform(7.f,13.f));
            const auto vacant=[&](glm::dvec2 p,double radius) {
                if (!c.owns(p) || !site->clearOfGates(p,radius+2.) ||
                    !c.clear(p,radius,float(radius)) || c.onSquare(p,radius) ||
                    c.plan.waterReserved(p,radius+1.)) return false;
                for (const auto& bay:site->bays)
                    if (glm::length(p-site->ring[bay.station].edge(4.))<5.+radius) return false;
                return true;
            };
            if (vacant(tree,3.) && c.clearOfTrees(tree,8.)) {
                const auto kind=townTree(r,c.plan,tree);
                c.put(kind,tree,r,1.18f);
            }
            if (!c.bushes || j%3==0) continue;
            const auto shrub=j%3==1 ? Model::AzaleaA : Model::AzaleaB;
            for (int k=-2;k<=2;++k) {
                const auto p=q.edge(5.5+.22*k*k)+tangent*(1.17*k);
                if (vacant(p,1.) && c.clearOfTrees(p,1.3))
                    c.put(k%2 ? shrub : Model::BushB,p,r,.91f);
            }
        }
    }
}

template<class Context>
void parkTrees(Context& c) {
    waterfrontTrees(c);
    const auto* park = c.plan.metroPark(town::layoutAt(c.origin + grid::kCellSize * .5));
    if (!park || glm::distance(park->centre, c.origin + grid::kCellSize * .5) > park->radius.x + 212.) return;
    const auto& land = c.plan.island();
    const glm::dvec2 side(-park->along.y, park->along.x);
    const auto open = [&](glm::dvec2 p, double room) {
        return c.owns(p) && !c.plan.waterReserved(p, 3.) && c.clear(p, room, 5.f) && c.clearOfTrees(p, room);
    };
    for (const double sign : {-1., 1.}) {
        for (int i = -int(park->radius.x * .8 / 23.); i <= int(park->radius.x * .8 / 23.); ++i) {
            if (i == 0) continue;
            const auto p = park->centre + park->along * (i * 23.) + side * (sign * 10.);
            if (!open(p, 5.) || onTrail(park, p, 3.)) continue;
            Rng r(rng::hash(c.plan.seed(), 0x7A11, int(park->centre.x), int(sign), i));
            const auto m = matureTree(townTree(r, c.plan, p));
            const float scale = matureScale(m, r.uniform(28.f, 34.f));
            const glm::vec2 local(p - c.origin);
            c.out.push_back({m, {local.x, float(land.ground(p)), local.y}, r.uniform(0.f, 6.28f),
                             scale, {r.uniform(.87f, 1.1f), r.uniform(.89f, 1.08f), .89f}});
        }
        if (!c.bushes) continue;
        for (int i = -5; i <= 5; ++i) {
            if (i == 0) continue;
            const auto p = park->centre + park->along * (i * 32.) + side * (sign * 3.55);
            if (open(p, 1.8)) c.bench(p, -side * sign, land.ground(p));
        }
    }
    const auto& path = park->promenade;
    for (std::size_t k = 1; k + 1 < path.size(); k += 2) {
        const auto p = path[k] + side * 8.5;
        if (!open(p, 5.) || onTrail(park, p, 3.)) continue;
        Rng r(rng::hash(c.plan.seed(), 0x7A12, int(park->centre.x), k));
        const auto model = matureTree(townTree(r, c.plan, p));
        const glm::vec2 local(p - c.origin);
        c.out.push_back({model, {local.x, float(land.ground(p)), local.y}, r.uniform(0.f, 6.28f),
                         matureScale(model, r.uniform(22.f, 32.f)), {.92f, 1.03f, .89f}});
    }
    if (c.bushes) for (std::size_t k = 2; k + 1 < path.size(); k += 4) {
        const auto axis = glm::normalize(path[k + 1] - path[k - 1]);
        const glm::dvec2 inland(-axis.y, axis.x);
        const auto p = path[k] + inland * 4.;
        if (open(p, 2.) && !onTrail(park, p, 1.4)) c.bench(p, -inland, land.ground(p));
    }
}

}
