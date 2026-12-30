#pragma once

#include "gen/airfield.hpp"
#include "mesh.hpp"

namespace gen::rural_pad {

inline std::optional<town::CountryPad> owner(const town::Plan& plan,grid::CellCoord cell) {
    auto site=plan.countryPad(town::layoutAt(grid::cellOrigin(cell)));
    if (!site || grid::cellAt(site->centre.x,site->centre.y)!=cell) return {};
    return site;
}

// The same blocks support the skids and the player's feet. Shallow
// steps carry the entrance from the junction grade onto the apron.
template<class Emit>
void blocks(const town::CountryPad& site,Emit emit) {
    constexpr double half=town::CountryPad::half;
    emit(0.,site.top,half,half);
    const double distance=glm::distance(site.entry,site.centre);
    const int count=std::max(5,int(std::ceil(std::abs(site.top-site.roadY)/.085)));
    const double depth=(distance-half-2.8)/count;
    for (int j=0;j<count;++j) {
        const auto z=2.8-distance+(j+.5)*depth;
        emit(z,glm::mix(site.roadY,site.top,double(j+1)/count),2.36,depth*.5);
    }
}

inline void mesh(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod) {
    const auto site=owner(plan,cell);
    if (!site) return;
    const auto start=out.size();
    MeshBuilder m(out);
    m.surface={Material::Concrete,{.44f,.43f,.39f}};
    blocks(*site,[&](double z,double y,double w,double d) {
        m.box({0.f,float((y+site->foot)*.5),float(z)},
              {float(w),float((y-site->foot)*.5),float(d)},kNoBottom);
    });
    if (lod<2) {
        const float h=float(site->top);
        constexpr Surface white{Material::TrimPaint,{.93f,.92f,.85f}};
        constexpr Surface amber{Material::TrimPaint,{.95f,.71f,.15f}};
        const auto stripe=[&](Surface s,float x,float z,float w,float d) {
            m.surface=s;
            m.box({x,h+.012f,z},{w,.012f,d},kTop);
        };
        stripe(white,0.f,0.f,1.49f,.41f);
        for (const float side:{-1.f,1.f}) {
            stripe(white,side*1.9f,0.f,.41f,3.3f);
            stripe(amber,side*8.6f,0.f,.16f,8.76f);
            stripe(amber,0.f,side*8.6f,8.44f,.16f);
            if (lod) continue;
            for (float end:{-1.f,1.f}) {
                m.surface={Material::Rubber,{.12f,.13f,.14f}};
                m.box({side*9.6f,h+.065f,end*9.6f},{.16f,.065f,.16f},kNoBottom);
                m.surface={Material::Lamp,{.99f,.64f,.22f}};
                m.box({side*9.6f,h+.187f,end*9.6f},{.108f,.057f,.108f},kNoBottom);
            }
        }
    }
    const auto offset=site->centre-grid::cellOrigin(cell);
    const auto d=site->along(),x=glm::dvec2(d.y,-d.x);
    for (auto k=start;k<out.size();++k) {
        auto& v=out[k];
        const auto p=offset+x*double(v.pos.x)+d*double(v.pos.z);
        v.pos={float(p.x),v.pos.y,float(p.y)};
        const auto n=x*double(v.normal.x)+d*double(v.normal.z);
        v.normal={float(n.x),v.normal.y,float(n.y)};
    }
}

inline void boxes(std::vector<ColliderBox>& out,const town::Plan& plan,grid::CellCoord cell) {
    const auto site=owner(plan,cell);
    if (!site) return;
    const auto along=site->along();
    blocks(*site,[&](double z,double y,double w,double d) {
        const auto p=site->centre+along*z-grid::cellOrigin(cell);
        out.push_back({{float(p.x),float((y+site->foot)*.5),float(p.y)},
            {float(w),float((y-site->foot)*.5),float(d)},glm::vec2(along)});
    });
}

}
