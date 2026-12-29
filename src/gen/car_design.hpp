#pragma once
#include "gen/saetta.hpp"

namespace gen::car_detail {

inline Model family(Model m) {
    if (m == Model::HatchUpright) return Model::Hatchback;
    if (m == Model::SaettaSport) return Model::Saetta;
    if (m == Model::CoupeShort) return Model::Coupe;
    return m;
}

// The chosen bodywork changes the cabin and the collision envelope together.
// Axle spacing, track, tyre size and the dimensions used for inertia stay fixed.
inline Shape coachwork(Shape s, Model model, bool alternate = false) {
    alternate = alternate || model != family(model);
    switch (family(model)) {
        case Model::Sedan: case Model::Taxi: s.belt=1.048f; break;
        case Model::Van: s.belt=1.278f; break;
        case Model::BoxVan: s.belt=1.424f; break;
        case Model::Pickup: s.belt=1.214f; break;
        case Model::Semi: s.belt=1.998f; break;
        case Model::Saetta:
            s.roof=1.351f; s.roofFront=.25f; s.belt=.959f;
            break;
        case Model::Executive: // Meridian
            s.nose=.78f; s.roof=1.435f; s.endRound=.474f;
            s.wsBase=1.42f; s.roofFront=.46f; s.roofRear=-.946f;
            s.blBase=-2.33f; s.tumble=.149f; s.belt=1.015f;
            break;
        case Model::Coupe: // Ember roof with a separate boot
            s.roof=1.375f; s.nose=.71f; s.wsBase=.925f; s.roofFront=-.025f;
            s.roofRear=-.833f; s.endRound=.48f; s.belt=.961f;
            s.blBase=alternate ? -1.32f : -1.57f;
            s.tail=alternate ? .94f : .92f;
            break;
        case Model::Suv: // Grove
            s.endRound=.39f; s.nose=.943f; s.tumble=.12f; s.roof=1.625f;
            s.roofRear=-1.29f; s.roofFront=.33f; s.blBase=-2.24f; s.tail=1.09f;
            s.belt=1.16f;
            break;
        case Model::Estate: // Ochre
            s.nose=.872f; s.tail=.93f; s.endRound=.134f; s.wsBase=.965f;
            s.roofFront=.492f; s.roofRear=-2.f; s.tumble=.071f;
            s.blBase=-2.32f; s.roof=1.591f; s.belt=1.102f;
            break;
        case Model::Hatchback:
            s.nose=alternate?.815f:.793f; s.belt=alternate?1.05f:1.021f;
            s.tail=alternate?1.04f:.975f; s.roof=alternate?1.493f:1.449f;
            s.wsBase=1.066f; s.roofFront=alternate?.33f:.16f;
            s.roofRear=alternate?-1.49f:-1.22f; s.blBase=-1.846f;
            s.endRound=alternate?.21f:.36f; s.tumble=alternate?.077f:.119f;
            break;
        default: break;
    }
    return s;
}

inline bool metallic(Model m) {
    return m==Model::Saetta || m==Model::Hatchback || m==Model::Coupe || m==Model::Suv ||
           m==Model::Executive || m==Model::Estate;
}

inline void finishPaint(std::vector<Vertex>& mesh, Model model, const Shape& s) {
    for (auto& v : mesh) if (v.material==std::uint32_t(Material::CarPaint)) {
        if (model==Model::Estate && v.pos.y>s.roof-.085f) {
            v.material=std::uint32_t(Material::TrimPaint);
            v.color={.861f,.816f,.673f};
        } else v.windowId=0x4D455441u;
    }
}

inline void coachFascia(MeshBuilder& m, const Shape& s, Model model, int lod, const DoorSplit* doors, bool cockpit) {
    if (model==Model::Saetta) return saetta(m,s,lod,doors,cockpit);
    constexpr Surface dark{Material::TrimPaint,{.038f,.045f,.059f}};
    constexpr Surface red{Material::Lamp,{1.14f,.014f,.009f}}, white{Material::Lamp,{1.03f,1.12f,1.17f}};
    const bool heritage=model==Model::Estate;
    const bool hatch=model==Model::Hatchback;
    const float edge=s.width*.5f-.085f;
    const int steps=lod?4:10;
    for (float end : {-1.f,1.f}) for (float side : {-1.f,1.f}) {
        const Fascia face{m,s,end,side};
        const bool front=end>0;
        const float h=(front?s.nose:s.tail)-(hatch?.14f:.205f);
        const float lip=s.sill+.119f;
        if (!lod) face.strip(heritage?kMetal:dark,0,edge,lip,lip+.02f,.045f,.036f,.04f,steps,.075f);
        if (heritage) {
            if (front) {
                face.strip(kMetal,0,.485f,h,h,.131f,.123f,.027f,4,.034f);
                face.strip(dark,0,.469f,h,h,.116f,.108f,.031f,4);
                if (!lod) for (int j=-3;j<=3;++j) face.strip(kMetal,0,.469f,h+.029f*j,h+.029f*j,.004f,.004f,.039f,4);
            }
            for (float x : {.55f,.729f}) {
                if (!lod) face.lens(kMetal,x,h,.088f,.046f);
                face.lens(front?white:red,x,h,front?.077f:.063f,.057f);
            }
            continue;
        }
        const float rise=hatch?.074f:.047f;
        const bool band=!front || model==Model::Executive;
        face.strip(dark,0,edge,h,h+rise,.073f,.048f,.031f,steps,lod?0.f:.04f);
        face.strip(front?white:red,band?.004f:.415f,edge,h+.018f,h+rise+.018f,.013f,.019f,.044f,steps);
        if (lod) continue;
        if (model==Model::Executive || model==Model::Coupe) {
            for (int j=0;j<4;++j)
                face.strip(front?white:red,.55f+.055f*j,.587f+.055f*j,h-.015f,h-.011f,.012f,.012f,.045f,3);
        } else face.strip(front?white:red,edge-.047f,edge,h+rise+.012f,h-.061f,.014f,.016f,.05f,4);
        if (front) face.strip(dark,0,.465f,lip+.098f,lip+.08f,.062f,.033f,.045f,6);
    }
    if (hatch && !lod) {
        m.surface=dark;
        m.box({0,s.roof-.003f,s.roofRear-.055f},{s.width*.5f-.25f,.019f,.12f});
    }
}
}
