#pragma once

#include "mesh.hpp"

namespace gen::intermodal {

// Container given in a local frame with the long axis along right.
// Use the same livery sea and land side, independent of the site's seed.
constexpr glm::vec3 colours[]{{.623f,.131f,.071f},{.968f,.311f,.068f},{.107f,.339f,.55f},
    {.135f,.464f,.348f},{.893f,.673f,.212f},{.754f,.789f,.743f},{.091f,.501f,.554f},
    {.363f,.183f,.162f},{.258f,.328f,.465f},{.724f,.189f,.142f},{.543f,.67f,.665f}};

constexpr Surface dark{Material::TrimPaint,{.049f,.073f,.089f}};
constexpr Surface light{Material::TrimPaint,{.913f,.89f,.807f}};
constexpr Surface metal{Material::Aluminum,{.633f,.662f,.633f}};

inline void doors(MeshBuilder& m,const Frame& f,float h,glm::vec3 tone) {
    m.surface=dark;
    m.face(f,{{-1.153f,-h+.069f},{1.153f,h-.069f}},.016f);
    for (float end:{-1.f,1.f}) {
        m.surface={Material::CorrugatedSteel,tone*1.082f};
        const float u=end*.569f;
        m.face(f,{{u-.541f,-h+.109f},{u+.541f,h-.109f}},.026f);
        m.surface=metal;
        for (float bar:{u-.282f,u+.282f}) {
            m.face(f,{{bar-.031f,-h+.058f},{bar+.031f,h-.058f}},.044f);
            m.face(f,{{bar-.096f,-.428f},{bar+.096f,-.364f}},.055f);
        }
        m.surface=dark;
        for (float y:{-.868f,.848f}) {
            const float hinge=1.116f*end;
            m.face(f,{{hinge-.077f,y-.084f},{hinge+.077f,y+.084f}},.044f);
        }
    }
    m.surface=light;
    m.face(f,{{.361f,.679f},{.763f,.977f}},.04f);
    m.surface={Material::TrimPaint,{.971f,.666f,.074f}};
    m.quad(f.at(-.584f,.053f,.036f),f.right*.119f-f.up*.119f,f.right*.119f+f.up*.119f);
}

inline void insignia(MeshBuilder& m,const Frame& f,float u,int pattern) {
    // Letters are too fine at yard scale. A few contrasting curves and
    // diagonals are recognizable across the entire stack.
    if (!pattern) {
        for (int i=0;i<3;++i)
            m.quad(f.at(u+.537f*(i-1),0,.017f),.201f*f.right,.348f*f.right+.624f*f.up);
    } else if (pattern==1) {
        for (float side:{-1.f,1.f}) {
            const auto v=f.at(u+side*.721f,0,.017f);
            m.quad(v,.73f*f.right+side*.325f*f.up,.187f*f.up);
        }
        m.face(f,{{u-1.288f,-.819f},{u+1.288f,-.651f}},.017f);
    } else {
        const auto v=f.at(u,0,.017f);
        m.quad(v,f.right*.435f-f.up*.435f,f.right*.435f+f.up*.435f);
        for (float side:{-1.f,1.f}) {
            const float x=u+side*1.284f;
            m.face(f,{{x-.259f,-.107f},{x+.259f,.107f}},.017f);
        }
    }
}

inline void container(MeshBuilder& m,const Frame& f,float h,float depth,glm::vec3 tint,
                      unsigned exposed,std::uint64_t id,int lod) {
    // Retain every side including the gaps between neighbouring boxes.
    // Only the uppermost tier has a visible roof. Buried doors and bars
    // never need separate meshes, even at the closest distance.
    constexpr float w=6.05f;
    m.surface={Material::CorrugatedSteel,tint};
    m.block(f,{{-w,-h},{w,h}},-depth,depth,kLeft|kRight|kFront|kBack);
    if (exposed&kTop) {
        m.surface.tint=glm::mix(tint,glm::vec3(.867f,.826f,.716f),.214f);
        m.quad(f.at(0,h),f.right*w,-f.out*depth);
    }
    if (lod>=2) return;
    if (!lod && (exposed&(kLeft|kRight))) {
        const float side=exposed&kRight ? 1.f : -1.f;
        doors(m,{f.at(side*w,0),-side*f.out,f.up,side*f.right},h,tint);
    }
    for (float side:{-1.f,1.f}) {
        if (!(exposed&(side>0 ? kFront : kBack))) continue;
        const Frame longSide{f.at(0,0,side*depth),f.right*side,f.up,f.out*side};
        m.surface={Material::TrimPaint,tint*.547f};
        m.face(longSide,{{-w,-h+.011f},{w,-h+.106f}},.013f);
        const auto mark=tint.x+tint.y+tint.z>1.55f ? dark : light;
        if (!lod) {
            m.face(longSide,{{-w,h-.117f},{w,h-.006f}},.013f);
            for (float end:{-1.f,1.f}) {
                const float x=(w-.087f)*end;
                m.face(longSide,{{x-.082f,-h+.112f},{x+.082f,h-.122f}},.013f);
            }
            m.surface=mark;
            m.face(longSide,{{4.678f,.709f},{5.674f,1.027f}},.018f);
            for (int i=0;i<3;++i)
                m.face(longSide,{{5.244f,.411f+.09f*i},{5.673f,.449f+.09f*i}},.018f);
        }
        if (id%4==0) continue;
        m.surface=mark;
        insignia(m,longSide,(id&4) ? -3.109f : .03f,int((id>>3)%3));
    }
}

} // namespace gen::intermodal
