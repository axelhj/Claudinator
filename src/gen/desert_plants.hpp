#pragma once

#include "gen/plants.hpp"
#include "gen/terrain_mesh.hpp"
#include "noise.hpp"
#include "plan.hpp"
#include "rng.hpp"

namespace gen {

// Half-open cells scatter the same plants at all distances. Palms extend
// through the tree atlas. Small succulents and dry brush use shrub LODs.
inline void desertPlants(std::vector<Plant>& out,const town::Plan& plan,
                         grid::CellCoord cell,int lod,const auto& clear) {
    const auto& land=plan.island();
    const auto origin=grid::cellOrigin(cell),mid=origin+grid::kCellSize*.5;
    const auto nearby=land.ponds().near(mid);
    if (lod>=2 && nearby.empty()) return;
    TerrainProbe floor(land);
    const auto put=[&](glm::dvec2 p,Model model,Rng& r,float scale,glm::vec3 tint) {
        const auto q=p-origin;
        const double y=floor.height(p);
        if (y<.88 || y>1320. || town::slopeAt(land,p)>.54 || !clear(p,hasImpostor(model) ? 3. : 1.75) ||
            plan.onAirfield(p,4.) || plan.onHarbour(p,3.) || plan.nearRail(p,8.)) return;
        out.push_back({model,{float(q.x),float(y),float(q.y)},r.uniform(0,6.283185f),scale,tint});
    };
    if (lod<2) {
        constexpr int n=12;
        for (int j=0;j<n;++j) for (int i=0;i<n;++i) {
            Rng r(rng::hash(plan.seed(),0xCA67,cell.x*n+i,cell.z*n+j));
            const auto p=origin+(glm::dvec2(i,j)+glm::dvec2{r.uniform(),r.uniform()})*(grid::kCellSize/n);
            const auto patch=noise::gradient(plan.seed()+0x8ACE,p/185.);
            if (!r.chance(.06f+.32f*float(glm::smoothstep(-.1,.5,patch))) ||
                land.ponds().at(p,42.) || plan.metro().district(p)!=town::District::Rural ||
                plan.region(p).hood>=0) continue;
            const auto species=r.chance(.38f) ? Model::Cactus :
                               (r.chance(.65f) ? Model::BarrelCactus : Model::BushC);
            const float size=r.uniform(.55f,1.34f);
            const float dry=r.uniform(.0f,1.f);
            const glm::vec3 tint=cactus(species) ? glm::vec3(.92f+.81f*dry,1.18f-.2f*dry,.83f)
                                               : glm::vec3(2.27f,1.32f,.82f);
            put(p,species,r,species==Model::BushC ? size*.49f : size,tint);
        }
    }

    // Clumps follow the irregular shoreline. Use separate random streams
    // for the canopy and understory so the same palm survives LOD changes.
    for (const auto i:nearby) {
        const auto& lake=land.ponds().all()[i];
        if (glm::distance(lake.centre,glm::clamp(lake.centre,origin,origin+grid::kCellSize))>lake.reach()) continue;
        for (int j=0;j<84;++j) for (int k=0;k<(lod==2 ? 1 : 9);++k) {
            Rng r(rng::hash(plan.seed(),0x0A51,int(lake.centre.x),int(lake.centre.y),j,k));
            const double a=(j+r.uniform(.1f,.9f))*6.28318530718/84.;
            const auto edge=lake.edge({std::cos(a),std::sin(a)});
            const auto p=edge+glm::normalize(edge-lake.centre)*double(r.uniform(k ? 1.3f : 3.8f,k ? 27.f : 26.f));
            if (grid::cellAt(p.x,p.y)!=cell || lake.bank(p)<1.15) continue;
            const double patch=noise::gradient(plan.seed()+0x76,p/47.)+
                               .55*noise::gradient(plan.seed()+0x77,p/16.);
            if (patch<(k ? -.32 : -.05)) continue;
            const Model species=k ? (r.chance(.24f) ? Model::PalmettoA : Model::BushA) :
                                    Model(int(Model::PalmA)+int(r.below(3)));
            const float scale=k ? r.uniform(.48f,1.58f) : r.uniform(.49f,1.41f);
            put(p,species,r,scale,{1.14f,1.13f,.86f});
        }
    }
}

}
