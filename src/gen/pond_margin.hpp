#pragma once

#include "gen/plants.hpp"
#include "mesh.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <numbers>

namespace gen::margin {

// The seed depends on the water body, never on a cell or view. Split
// ownership after sampling, so a group can straddle two streaming cells.
template<class Emit>
void patches(const terrain::Pond& lake,std::uint64_t seed,grid::CellCoord cell,Emit emit) {
    if (lake.urban || lake.rim!=terrain::Pond::Rim::Natural || lake.surface>1080.f) return;
    const auto origin=grid::cellOrigin(cell);
    const auto reach=lake.reach()+8.;
    if (glm::distance(lake.centre,glm::clamp(lake.centre,origin,origin+grid::kCellSize))>reach) return;
    const auto key=rng::hash(seed,0xBED5,int(lake.centre.x),int(lake.centre.y));
    const auto arc=[&](double angle){return lake.edge({std::cos(angle),std::sin(angle)});};
    const int groups=std::clamp(int((lake.half.x+lake.half.y)*.106),7,172);
    for (int i=0;i<groups;++i) {
        Rng r(rng::hash(key,i));
        constexpr double tau=2.*std::numbers::pi;
        const double a=(i+r.uniform(.02f,.98f))*tau/groups;
        const auto anchor=arc(a);
        if (glm::distance(anchor,glm::clamp(anchor,origin,origin+grid::kCellSize))>21.) continue;
        const double speed=glm::length(arc(a+.005)-arc(a-.005))/.01;
        const double spread=r.uniform(2.4f,11.8f);
        const int count=r.range(9,24);
        const bool pads=r.chance(.21f) && lake.surface<480.f;
        for (int j=0;j<count;++j) {
            Rng plant(r.next());
            const double b=a+(plant.uniform()+plant.uniform()-1.)*spread/std::max(3.,speed);
            const auto bank=arc(b);
            const auto along=glm::normalize(arc(b+.001)-arc(b-.001));
            const auto shore=glm::dvec2(along.y,-along.x);
            const auto p=bank+shore*double(pads ? plant.uniform(-4.7f,-.89f) : plant.uniform(-1.32f,1.34f));
            if (grid::cellAt(p.x,p.y)!=cell) continue;
            const auto d=lake.bank(p);
            if ((pads && (d>-.43 || d< -5.8)) || (!pads && (d< -2.6 || d>2.6))) continue;
            emit(p,pads,plant);
        }
    }
}

inline void reeds(std::vector<Plant>& out,const terrain::Island& land,grid::CellCoord cell,int lod) {
    const auto origin=grid::cellOrigin(cell);
    const auto add=[&](const terrain::Pond& lake) {
        patches(lake,land.seed(),cell,[&](auto p,bool pads,Rng& r) {
            const auto sparse=r.next()&1u;
            if (pads || (lod && sparse)) return;
            const float floor=float(land.ground(p));
            const float depth=lake.surface-floor;
            if (depth>.55f || depth<-.51f) return;
            const auto q=p-origin;
            const float height=r.uniform(.69f,1.38f)+.41f*std::max(0.f,depth);
            const auto green=glm::vec3(.86f,1.15f,.93f),straw=glm::vec3(1.48f,1.f,.72f);
            const auto tint=glm::mix(green,straw,r.uniform(.01f,.55f));
            out.push_back({Model::Reeds,{float(q.x),floor-.055f,float(q.y)},r.uniform(0.f,6.28f),height,tint});
        });
    };
    for (unsigned id:land.ponds().near(origin+grid::kCellSize*.5)) add(land.ponds().all()[id]);
    if (const auto* pools=land.ponds().field()) pools->visit(land,origin,grid::kCellSize,add);
}

// Shallow, notched pads with the lip just above the water plane.
inline void lily(MeshBuilder& m,glm::vec3 centre,Rng& r) {
    const float spin=r.uniform(0.f,6.28f),size=r.uniform(.105f,.231f);
    const auto dir=[](float a){return glm::vec3(std::cos(a),0,std::sin(a));};
    const auto lip=[&](float a) {
        return centre+size*dir(a)+glm::vec3(0,.01f+.008f*std::cos(2.f*a+spin),0);
    };
    const auto colour=glm::mix(glm::vec3(.152f,.344f,.078f),glm::vec3(.443f,.546f,.136f),r.uniform());
    m.surface={Material::TrimPaint,colour};
    for (int k=0;k<8;++k)
        m.tri(centre,lip(spin+.735f*(k+1)),lip(spin+.735f*k),{0,0},{size,0},{0,size});
    if (!r.chance(.137f)) return;
    const auto base=centre+glm::vec3(0,.016f,0);
    m.surface={Material::TrimPaint,{1.f,.814f,.834f}};
    for (int i=0;i<6;++i) {
        const auto d=dir(spin+1.0472f*i);
        const auto across=glm::vec3(-d.z,0,d.x);
        m.tri(base-across*.032f,base+across*.032f,base+d*.083f+glm::vec3(0,.073f,0),
              {0,0},{.064f,0},{.032f,.11f});
    }
    m.surface={Material::TrimPaint,{1.f,.62f,.046f}};
    m.cone(base,.024f,.063f,5);
}

}
