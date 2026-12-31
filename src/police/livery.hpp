#pragma once

#include "gen/car.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <array>

namespace police::livery {

constexpr glm::vec3 navy{.018f,.043f,.088f}, white{.86f,.89f,.92f}, cobalt{.012f,.114f,.55f};
constexpr glm::vec3 blue{.025f,.24f,1.f}, red{1.f,.045f,.017f};

struct Patch {
    float x0,x1,y0,y1;
    glm::vec3 tint;
};

// A stripe crossing a stamped door remains on its original triangles
// as the door swings. Work in the local side elevation of the vehicle.
inline void decals(std::vector<Vertex>& part,const std::vector<Patch>& patches) {
    const auto count=part.size();
    for (std::size_t i=0;i+2<count;i+=3) {
        const auto first=part[i];
        if (first.material!=std::uint32_t(Material::CarPaint)) continue;
        const auto a=first.pos,b=part[i+1].pos,c=part[i+2].pos;
        const auto n=glm::cross(b-a,c-a);
        if (std::abs(n.x)<1.e-7f || std::abs(n.x)<.68f*glm::length(n)) continue;
        const float side=std::copysign(1.f,a.x);
        if (n.x*side<=0 || std::abs(a.x)<.58f) continue;
        const auto project=[&](glm::vec3 p){ return glm::vec2(-side*p.z,p.y); };
        const auto lo=glm::min(project(a),glm::min(project(b),project(c)));
        const auto hi=glm::max(project(a),glm::max(project(b),project(c)));
        for (const auto& patch:patches) {
            if (patch.x1<=lo.x || patch.x0>=hi.x || patch.y1<=lo.y || patch.y0>=hi.y) continue;
            std::array<glm::vec3,8> poly{a,b,c},next{};
            int size=3;
            const auto trim=[&](int axis,float sign,float limit) {
                int out=0;
                for (int j=0;j<size;++j) {
                    const auto p=poly[j],q=poly[(j+1)%size];
                    const float u=sign*(project(p)[axis]-limit),v=sign*(project(q)[axis]-limit);
                    if (u>=0.f) next[out++]=p;
                    if ((u<0.f && v>0.f) || (u>0.f && v<0.f)) next[out++]=p+(q-p)*(u/(u-v));
                }
                std::swap(poly,next);
                size=out;
            };
            trim(0,1,patch.x0); trim(0,-1,patch.x1);
            trim(1,1,patch.y0); trim(1,-1,patch.y1);
            for (int j=2;j<size;++j) {
                if (glm::length(glm::cross(poly[j-1]-poly[0],poly[j]-poly[0]))<1.e-8f) continue;
                for (int k:{0,j-1,j}) {
                    auto v=first;
                    v.pos=poly[k]+glm::vec3(.004f*side,0,0);
                    v.color=patch.tint;
                    v.normal=glm::normalize(n);
                    v.uv=project(v.pos);
                    v.material=std::uint32_t(Material::TrimPaint);
                    part.push_back(v);
                }
            }
        }
    }
}

inline std::vector<Patch> markings(bool van) {
    std::vector<Patch> out;
    const float h=van ? .91f : .755f;
    const float edge=van ? 2.26f : 2.04f;
    const auto band=van ? white : cobalt;
    out.push_back({-edge,edge,h+.138f,h+.17f,band});
    out.push_back({-edge,edge,h-.17f,h-.138f,band});
    for (int i=0;i<10;++i) {
        const float x=.72f+.125f*i;
        const float bottom=h+(i%2 ? 0.f : -.121f);
        for (float sign:{-1,1}) {
            const float u=sign*x;
            out.push_back({u-.06f,u+.06f,bottom,bottom+.121f,band});
        }
    }
    // Five rows of three-bit lettering.
    constexpr int text[][5]={{7,5,7,4,4},{7,5,5,5,7},{4,4,4,4,7},{7,2,2,2,7},{7,4,4,4,7},{7,4,7,4,7}};
    for (int ch=0;ch<6;++ch) for (int y=0;y<5;++y) for (int x=0;x<3;++x) {
        if (!(text[ch][y]&(4>>x))) continue;
        const float u=(ch*4+x-11)*.047f,v=h+float(2-y)*.043f;
        out.push_back({u-.0235f,u+.0235f,v-.0215f,v+.0215f,van ? white : navy});
    }
    return out;
}

inline glm::vec3 barCentre(gen::Model model) {
    if (gen::isBike(model)) return {0.f,1.08f,-.79f};
    return {0.f,2.f*gen::carHalfExtents(model).y+.092f,model==gen::Model::Van ? .35f : -.22f};
}

inline void equip(gen::CarParts& parts,gen::Model model) {
    const bool bike=gen::isBike(model);
    const auto c=barCentre(model);
    if (!bike) {
        const auto patches=markings(model==gen::Model::Van);
        decals(parts.body,patches);
        for (auto& door:parts.doors) decals(door,patches);
    }
    MeshBuilder m(parts.body);
    for (float s:{-1.f,1.f}) {
        m.surface={Material::Rubber,navy};
        if (bike) {
            m.box({s*.256f,.685f,-.69f},{.114f,.148f,.256f});
            m.surface={Material::TrimPaint,white};
            m.box({s*.256f,.72f,-.69f},{.119f,.093f,.263f});
            m.surface={Material::TrimPaint,cobalt};
            m.box({s*.256f,.72f,-.69f},{.121f,.023f,.266f});
            m.box(c+glm::vec3(s*.078f,-.172f,0),{.019f,.161f,.02f});
        } else {
            m.box(c+glm::vec3(s*.446f,-.072f,0),{.064f,.059f,.088f});
        }
        m.surface={Material::TrimPaint,(s<0 ? blue : red)*.48f};
        m.box(c+glm::vec3(s*(bike ? .121f : .398f),0,0),{bike ? .114f : .239f,.047f,.102f});
    }
    m.surface={Material::Rubber,navy};
    m.box(c+glm::vec3(0,-.045f,0),{bike ? .24f : .65f,.016f,.105f});
    if (!bike) m.box(c,{.165f,.049f,.103f});
}

inline glm::vec3 flashPosition(gen::Model model,int phase) {
    const float side=phase ? 1.f : -1.f;
    return barCentre(model)+glm::vec3(side*(gen::isBike(model) ? .121f : .398f),0,0);
}

inline std::vector<Vertex> flash(gen::Model model,int phase) {
    std::vector<Vertex> out;
    MeshBuilder m(out);
    const bool bike=gen::isBike(model);
    const auto tint=phase ? red : blue;
    m.surface={Material::Lamp,tint};
    m.box(flashPosition(model,phase),
          {bike ? .117f : .242f,.049f,.105f});
    return out;
}

}
