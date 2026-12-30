#pragma once

#include "mesh.hpp"

namespace gen::market {
inline constexpr Surface trim{Material::TrimPaint,{.17f,.245f,.215f}};
inline constexpr Surface timber{Material::FloorBoards,{.72f,.485f,.278f}};
inline constexpr Surface rail{Material::FloorBoards,{.46f,.257f,.134f}};
inline constexpr Surface board{Material::TrimPaint,{.055f,.124f,.11f}};
inline constexpr Surface ink{Material::TrimPaint,{.95f,.855f,.67f}};
inline constexpr Surface steel{Material::Aluminum,{.38f,.42f,.39f}};

// Stalls open on both sides. Fit the base, drawers and display on the
// existing plinth, leaving circulation between adjacent pitches unchanged.
inline void display(MeshBuilder& m,glm::vec3 at,int index) {
    const auto box=[&](Surface s,float x,float y,float z,float a,float b,float c) {
        m.surface=s;
        m.box(at+glm::vec3(x,y,z),{a,b,c});
    };
    box(rail,0,.976f,0,1.77f,.043f,.711f);
    for (float end:{-1.f,1.f}) {
        const auto v=end*.659f;
        box(trim,0,.503f,v,1.645f,.4f,.014f);
        for (int i=-2;i<=2;++i)
            box(rail,i*.604f,.498f,end*.688f,.023f,.422f,.017f);
        box(timber,0,.154f,end*.679f,1.677f,.067f,.027f);
        box(timber,0,.871f,end*.679f,1.677f,.051f,.027f);
        box(steel,0,2.139f,end*1.41f,2.072f,.02f,.025f);
    }
    constexpr glm::vec3 colours[]{
        {.83f,.112f,.035f},{.93f,.54f,.063f},{.38f,.68f,.13f},
        {.89f,.811f,.215f},{.41f,.177f,.278f},{.10f,.36f,.134f}
    };
    for (int i=-2;i<=2;++i) {
        const float u=.567f*i;
        const int variety=int((unsigned(index)+unsigned(i+2))%6);
        box(rail,u,1.043f,0,.264f,.023f,.536f);
        for(float end:{-1.f,1.f}) {
            box(timber,u+end*.252f,1.135f,0,.014f,.097f,.53f);
            box(timber,u,1.118f,end*.526f,.254f,.072f,.013f);
            box(board,u,1.094f,end*.547f,.115f,.06f,.012f);
            box(ink,u,1.109f,end*.561f,.076f,.007f,.004f);
            box(ink,u,1.072f,end*.561f,.045f,.006f,.004f);
        }
        // Low-poly fruit with a lighter shoulder. All rows stay within
        // their trays, including on the narrower boardwalk counters.
        for(int a=-1;a<=1;++a) for(int b=-2;b<=2;++b) {
            const auto fruit=at+glm::vec3(u+a*.155f,1.138f,b*.182f);
            const float size=.072f+.006f*((a+2*b+7)%3);
            const auto tone=colours[variety]*(.89f+.08f*((b+3*a+5)%4));
            const glm::vec3 dx(size,0,0),dy(0,size,0),dz(0,0,size);
            for (float side:{-1.f,1.f}) {
                m.surface={Material::TrimPaint,tone*(side>0.f ? 1.f : .76f)};
                const auto p=fruit+side*dy;
                const auto r=side*dx;
                m.tri(p,fruit+dz,fruit+r,{0,0},{.1f,0},{0,.1f});
                m.tri(p,fruit+r,fruit-dz,{0,0},{.1f,0},{0,.1f});
                m.tri(p,fruit-dz,fruit-r,{0,0},{.1f,0},{0,.1f});
                m.tri(p,fruit-r,fruit+dz,{0,0},{.1f,0},{0,.1f});
            }
        }
    }
}

inline void terrace(MeshBuilder& m,glm::vec3 base) {
    for (float sign:{-1.f,1.f}) {
        const glm::vec3 at=base+glm::vec3(.39f*sign,.832f,.076f);
        m.surface=ink;
        m.cylinder(at,.129f,.015f,12);
        m.cylinder(at+glm::vec3(0,.015f,0),.068f,.088f,10);
        m.surface=rail;
        m.cylinder(at+glm::vec3(0,.101f,0),.058f,.005f,10);
        m.surface=steel;
        m.box(at+glm::vec3(.14f*sign,.018f,.047f),{.012f,.006f,.111f});
    }
    m.surface=trim;
    m.cylinder(base+glm::vec3(.0f,.831f,-.292f),.081f,.165f,8);
    m.surface={Material::TrimPaint,{.228f,.44f,.14f}};
    m.cone(base+glm::vec3(0,1.f,-.292f),.096f,.202f,7);
    m.surface=ink;
    m.cylinder(base+glm::vec3(0,2.875f,0),.055f,.101f,8);
}
}
