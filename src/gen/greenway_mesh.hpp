#pragma once

#include "gen/city_meadow.hpp"
#include "gen/terrain_drape.hpp"
#include "plan.hpp"

namespace gen::greenway {

void Park::mesh(std::vector<Vertex>& out,const TerrainSurface& terrain,int lod) const {
    // All lengths and texture coordinates are based on the original
    // endpoints. Cross-cell paths agree even when the owner is offscreen.
    // dirtFinish uses the cool tint to select crushed stone. A zero lane
    // code retains its aggregate without painting motor traffic ruts.
    constexpr glm::vec3 gravel(1.27f,1.36f,1.51f),stone(.387f,.365f,.328f);
    const double level=lod==0 ? .032 : lod==1 ? .071 : .119;
    for (const auto& w:paths) {
        const auto axis=glm::normalize(w.to-w.from);
        const Point side{-axis.y,axis.x};
        const auto a=w.from-origin,b=w.to-origin;
        if (glm::any(glm::greaterThan(glm::min(a,b),Point(grid::kCellSize+6.))) ||
            glm::any(glm::lessThan(glm::max(a,b),Point(-6.)))) continue;
        const double lift=level+.001*double(w.id%5);
        const auto band=[&](double l,double r,double setback,Material material,glm::vec3 tint) {
            const auto v0=a+axis*setback;
            const auto v1=b-axis*(w.sidewalk ? std::max(0.,setback*.15) : setback);
            drape::polygon(out,terrain,{v0+side*l,v1+side*l,v1+side*r,v0+side*r},lift,
                [&](Point p,double h,glm::vec3 n) {
                    const auto d=p-a;
                    return Vertex{{float(p.x),float(h),float(p.y)},n,
                                  {float(glm::dot(d,axis)),float(glm::dot(d,side))},
                                  tint,std::uint32_t(material),0};
                });
        };
        band(-half,half,-.52,Material::DirtTrack,gravel);
        if (lod<2) for (double s:{-1.,1.}) {
            const double start=half*s;
            band(std::min(start,start+s*.192),std::max(start,start+s*.192),3.7,Material::Kerb,stone);
        }
    }

    // Small stone discs join the branches without visible corner holes.
    std::vector<Point> joints;
    for (const auto& w:paths) for (const auto q:{w.from,w.to}) {
        if (w.sidewalk && q==w.to) continue;
        const auto p=q-origin;
        if (glm::any(glm::greaterThan(glm::abs(p-grid::kCellSize*.5),Point(grid::kCellSize*.5+3.)))) continue;
        if (std::find(joints.begin(),joints.end(),p)!=joints.end()) continue;
        // A through bend already overlaps its continuation. Reserve the
        // stone landings for the ends of routes and actual branches.
        int links=0;
        bool entrance=false;
        for (const auto& other:paths) if (other.from==q || other.to==q) {
            ++links;
            entrance|=other.sidewalk;
        }
        if (links==2 && !entrance) continue;
        joints.push_back(p);
        std::vector<Point> ring;
        for (int k=0;k<12;++k) {
            const auto angle=k*.5235987755982989;
            ring.push_back(p+Point(std::cos(angle),std::sin(angle))*joint);
        }
        drape::polygon(out,terrain,ring,level+.016,[&](Point v,double h,glm::vec3 n) {
            return Vertex{{float(v.x),float(h),float(v.y)},n,glm::vec2(v-p),
                          {.751f,.672f,.528f},std::uint32_t(Material::Paving),0};
        });
    }
}

void Park::borders(MeshBuilder& m,const town::Plan& plan,int lod,
                          std::vector<FencePanel>* panels,const fire::Cell* damage) const {
    if (lod>=2) return;
    const auto& land=plan.island();
    const auto ground=[&](glm::vec2 q){ return float(land.ground(origin+Point(q))); };
    for (const auto& w:paths) {
        if (w.sidewalk || w.id%4==0) continue;
        const auto p=(w.from+w.to)*.5;
        const auto d=glm::normalize(w.to-w.from);
        const Point side=Point(-d.y,d.x)*(w.id&64 ? 3.64 : -3.64);
        const auto centre=p+side-origin;
        if (centre.x<0 || centre.y<0 || centre.x>=grid::kCellSize || centre.y>=grid::kCellSize) continue;
        Rng rng(w.id);
        const double length=std::min(glm::distance(w.from,w.to)*.195,double(rng.uniform(6.f,12.f)));
        const auto a=p+side-d*length,b=p+side+d*length;
        if (plan.waterReserved(a,1.) || plan.waterReserved(b,1.)) continue;
        bool clear=true;
        for (int k=0;k<=6 && clear;++k) clear=!paved(glm::mix(a,b,k/6.),1.31);
        if (!clear) continue;
        FenceSpec leaves{FenceStyle::Hedge};
        leaves.seed=rng.next();
        leaves.height=rng.uniform(.72f,1.26f);
        leaves.color=glm::vec3(rng.uniform(.93f,1.17f));
        fenceRun(m,{glm::vec2(a-origin),glm::vec2(b-origin)},leaves,ground,lod,panels,damage);
    }
}

} // namespace gen::greenway
