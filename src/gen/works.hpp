#pragma once
#include "gen/cell.hpp"
#include "gen/terrain_drape.hpp"
#include "mesh.hpp"

namespace gen {

// Park along the fence, leaving an 8.6 m entry and a cross aisle at the docks.
constexpr float kBayEdge=4.3f, kBayWidth=3.1f, kBayDepth=6.3f;

template<class Visit>
void worksBays(const Placement& p, Visit visit) {
    for (float side : {-1.f,1.f}) {
        const int first=side>0 && p.gatehouse() ? 1 : 0;
        for (int i=first;kBayEdge+(i+1)*kBayWidth<=p.drive.width;++i)
            visit(side*(kBayEdge+(i+.5f)*kBayWidth),p.drive.gate.y-kBayDepth*.5f,side,i==first);
    }
}

inline void paintBays(std::vector<Vertex>& out,const TerrainSurface& surface,glm::dvec2 c,const Placement& p) {
    const glm::dvec2 x(p.drive.right()), z(p.drive.front);
    worksBays(p,[&](float at,float depth,float side,bool first) {
        const auto stripe=[&](float offset) {
            const auto mid=c+x*double(offset)+z*double(depth);
            auto u=x*.051, v=z*(kBayDepth*.5-.16);
            drape::polygon(out,surface,{mid-u-v,mid+u-v,mid+u+v,mid-u+v},.045,
                [](glm::dvec2 q,double y,glm::vec3 normal) {
                    return Vertex{{float(q.x),float(y),float(q.y)},normal,{0,0},
                                  {1.17f,1.15f,1.04f},std::uint32_t(Material::TrimPaint),0};
                });
        };
        if (first) stripe(at-side*kBayWidth*.5f);
        stripe(at+side*kBayWidth*.5f);
    });
}

inline glm::vec3 gatehouseBase(const town::Plan& plan,grid::CellCoord cell,const Placement& p) {
    const float x=kBayEdge+.5f*kBayWidth, z=p.drive.gate.y-1.96f;
    const auto at=grid::cellOrigin(cell)+glm::dvec2(p.centre+p.drive.right()*x+p.forward*z);
    return {x,float(plan.island().ground(at))+.04f,z};
}

inline void drawGatehouse(MeshBuilder& m,glm::vec3 base,int lod) {
    constexpr Surface trim{Material::Aluminum,{.07f,.13f,.19f}}, wall{Material::TrimPaint,{.73f,.78f,.76f}};
    const auto box=[&](Surface s,glm::vec3 c,glm::vec3 half) {
        m.surface=s;
        m.box(base+c,half);
    };
    box({Material::Concrete,{.58f,.57f,.55f}},{0,-.17f,0},{1.25f,.37f,1.4f});
    box(wall,{0,.70f,0},{1.2f,.5f,1.35f});
    box(trim,{0,1.21f,0},{1.23f,.055f,1.38f});
    box({Material::Glass,{.16f,.34f,.45f}},{0,1.85f,0},{1.175f,.59f,1.32f});
    box(trim,{0,2.50f,0},{1.4f,.12f,1.54f});
    box(wall,{0,2.69f,0},{1.42f,.08f,1.56f});
    for (float x : {-1.16f,1.16f}) for (float z : {-1.3f,1.3f})
        box(trim,{x,1.84f,z},{.055f,.6f,.06f});
    if (lod) return;
    box(trim,{0,1.29f,-1.37f},{.48f,1.09f,.037f});
    box(wall,{0,1.25f,-1.415f},{.41f,1.04f,.014f});
    box({Material::Glass,{.18f,.31f,.41f}},{0,1.79f,-1.436f},{.32f,.39f,.014f});
    box(trim,{.28f,1.12f,-1.46f},{.088f,.024f,.027f});
    for (float z : {-.92f,.92f}) {
        box({Material::TrimPaint,{1.27f,.73f,.025f}},{-1.51f,.39f,z},{.084f,.55f,.084f});
        box(trim,{-1.51f,.73f,z},{.085f,.078f,.085f});
    }
}
}
