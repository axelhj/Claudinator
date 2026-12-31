#pragma once

#include "mesh.hpp"

#include <algorithm>
#include <array>

namespace gen::awning {

inline constexpr std::array<glm::vec3,3> cloth{glm::vec3(.024f),glm::vec3(.235f),glm::vec3(.91f)};

// A single piece of cloth with a straight hem, visible from underneath.
inline void panel(MeshBuilder& m,const Frame& f,float left,float right,float back,float lip,
                  float start,float reach,float hem,glm::vec3 tint) {
    m.surface={Material::Cloth,tint};
    const auto sheet=[&](float y0,float z0,float y1,float z1) {
        const auto a=f.at(left,y0,z0), b=f.at(right,y0,z0), c=f.at(right,y1,z1), d=f.at(left,y1,z1);
        const float u=right-left, v=glm::length(c-b);
        m.quad(a,b,c,d,{0,0},{u,0},{u,v},{0,v});
        m.quad(a,d,c,b,{0,0},{0,v},{u,v},{u,0});
    };
    sheet(lip,reach,back,start);
    sheet(lip-hem,reach,lip,reach);
}

inline void wall(MeshBuilder& m,const Frame& f,float left,float right,float back,
                 float reach,glm::vec3 tint,int lod) {
    constexpr float hem=.16f;
    if (back<2.4f+hem+.08f || right-left<.5f) return;
    const float lip=std::max(back-.36f*reach,2.4f+hem);
    panel(m,f,left,right,back,lip,.06f,reach,hem,tint);
    if (lod) return;
    for (const float x:{left,right}) {
        const auto a=f.at(x,back,.06f), b=f.at(x,lip,reach), c=f.at(x,lip,.06f);
        m.tri(a,b,c,{0,back-lip},{reach,0},{0,0});
        m.tri(c,b,a,{0,0},{reach,0},{0,back-lip});
    }
}

}
