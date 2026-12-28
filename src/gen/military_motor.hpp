#pragma once

#include "military_colors.hpp"

#include "gen/military.hpp"
#include "gen/shapes.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen::military {

constexpr Surface steel{Material::Aluminum, {.27f,.27f,.25f}};
constexpr Surface iron{Material::Aluminum, {.13f,.14f,.135f}};
constexpr Surface rubber{Material::Rubber, {.084f,.082f,.076f}};
constexpr Surface lens{Material::CarGlass, {.15f,.25f,.31f}};
constexpr Surface lamp{Material::Lamp, {.84f,.78f,.51f}};
constexpr Surface red{Material::Lamp, {.66f,.058f,.025f}};

struct Kit {
    bool detail;
    Surface field, dark, canvas, band;
    explicit Kit(bool close, int side) : detail(close) {
        field = {Material::TrimPaint, side == 1 ? glm::vec3(.225f,.244f,.243f) : glm::vec3(.314f,.34f,.203f)};
        dark = {Material::TrimPaint, field.tint * .60f};
        canvas = {Material::Cloth, field.tint * 1.16f};
        band = {Material::TrimPaint, ::military::stripe(side)};
        if (side==0) field=dark=band=canvas={Material::Rubber,{.08f,.068f,.058f}};
    }
};

// Each horizontal section has separately tapered rear and front edges.
struct Slice {
    float y, rear, front, rearWidth, frontWidth;
};
inline void armour(Out& out, Slice a, Slice b, Surface s) {
    hexa(out, {{{-a.rearWidth,a.y,a.rear}, {-a.frontWidth,a.y,a.front},
                {a.frontWidth,a.y,a.front}, {a.rearWidth,a.y,a.rear},
                {-b.rearWidth,b.y,b.rear}, {-b.frontWidth,b.y,b.front},
                {b.frontWidth,b.y,b.front}, {b.rearWidth,b.y,b.rear}}}, s);
}

inline void box(Out& out, glm::vec3 c, glm::vec3 r, Surface s) {
    MeshBuilder m(out);
    m.surface = s;
    m.box(c,r);
}

inline void drum(Out& out, glm::vec3 c, float r, float halfWidth, Surface s, int segments = 10) {
    const auto start = out.size();
    tube(out, {{-halfWidth,0,r,r},{halfWidth,0,r,r}}, s, segments);
    for (auto i = start; i < out.size(); ++i) {
        const auto p = out[i].pos, n = out[i].normal;
        out[i].pos = c + glm::vec3(p.z,p.y,-p.x);
        out[i].normal = glm::vec3(n.z,n.y,-n.x);
    }
}

inline void roadWheel(Out& out, const Kit& k, float x, float z, float r, float width) {
    const float side = x < 0.f ? -1.f : 1.f;
    drum(out,{x,r,z},r,width,rubber,k.detail ? 16 : 8);
    drum(out,{x+side*width,r,z},r*.62f,.027f,k.field,k.detail ? 12 : 6);
    if (!k.detail) return;
    drum(out,{x+side*(width+.04f),r,z},r*.31f,.04f,iron);
    for (int i=0; i<8; ++i) {
        const float a = i*.7853982f;
        box(out,{x+side*(width+.036f),r+.44f*r*std::cos(a),z+.44f*r*std::sin(a)},
            {.016f,.018f,.018f},steel);
    }
}

inline void tracks(Out& out, float side, const Kit& k) {
    const float x = 1.378f*side;
    // The upward ramps at both ends wrap the higher drive sprockets.
    constexpr glm::vec2 path[] = {{-2.54f,.045f},{2.54f,.045f},{3.29f,.42f},{3.42f,.75f},
                                 {3.15f,1.10f},{-3.15f,1.10f},{-3.42f,.75f},{-3.29f,.42f},{-2.54f,.045f}};
    MeshBuilder m(out);
    for (int i=0; i<8; ++i) {
        const auto p=path[i], q=path[i+1];
        const glm::vec3 a(x,p.y,p.x), b(x,q.y,q.x);
        const auto across=glm::vec3(.319f,0,0);
        const auto normal=glm::normalize(glm::cross(across,b-a));
        m.surface=iron;
        const auto corner=across+normal*.044f;
        m.beam(a-corner,b-corner,across*2.f,normal*.088f);
        if (!k.detail || i==0 || i==4) continue;
        const int steps=std::max(2,int(glm::length(q-p)*7.f));
        m.surface=steel;
        for (int j=0; j<steps; ++j) {
            const auto v=(b-a)/float(steps);
            const auto c=a+v*(.5f+j)+normal*.043f-across*1.04f;
            m.beam(c-v*.18f,c+v*.18f,across*2.08f,normal*.032f);
        }
    }
    for (int i=-4; i<=4; ++i) {
        const bool end=std::abs(i)==4;
        const float z=end ? .769f*i : .711f*i;
        const float y=end ? .718f : .439f;
        const glm::vec3 centre(x,y,z);
        drum(out,centre,end ? .283f : .347f,.243f,rubber,k.detail ? 12 : 6);
        if (k.detail) {
            drum(out,centre+glm::vec3(.25f*side,0,0),end ? .212f : .269f,.025f,k.dark);
            drum(out,centre+glm::vec3(.282f*side,0,0),.104f,.03f,steel,8);
        }
    }
    box(out,{x,1.226f,0},{.4f,.078f,3.43f},k.dark);
    const int panels=k.detail ? 8 : 1;
    const float span=3.26f/panels;
    for (int i=0; i<panels; ++i) {
        const float z=(2*i+1-panels)*span;
        box(out,{side*1.736f,1.013f,z},{.079f,.315f,span-.012f},i==1 || i==5 ? k.dark : k.field);
        if (k.detail) {
            box(out,{side*1.824f,1.257f,z},{.018f,.033f,.129f},iron);
            box(out,{side*1.745f,.654f,z},{.017f,.075f,.38f},rubber);
        }
    }
    box(out,{side*1.82f,1.f,1.25f},{.012f,.28f,.128f},k.band);
    box(out,{x,1.322f,3.285f},{.195f,.096f,.104f},iron);
    box(out,{x,1.32f,3.4f},{.118f,.061f,.018f},lamp);
    box(out,{x,1.275f,-3.45f},{.126f,.068f,.03f},red);
}

inline void tank(Out& body, Out& turret, const Kit& k) {
    armour(body,{.356f,-2.97f,2.79f,.933f,.862f},{1.115f,-3.38f,3.54f,1.26f,1.18f},k.dark);
    armour(body,{1.115f,-3.38f,3.54f,1.26f,1.18f},{1.524f,-3.32f,1.81f,1.27f,1.12f},k.field);
    for (float s : {-1.f,1.f}) tracks(body,s,k);
    if (k.detail) {
        for (int i=0; i<10; ++i)
            box(body,{0,1.546f,-3.19f+i*.105f},{1.093f,.028f,.036f},iron);
        box(body,{0,1.473f,2.117f},{.345f,.089f,.228f},k.dark);
        box(body,{0,1.503f,2.344f},{.238f,.036f,.013f},lens);
        for (float side : {-1.f,1.f}) {
            tube(body,{{-3.49f,.84f,.131f,.131f,.794f*side},{-3.2f,.84f,.151f,.151f,.794f*side}},iron,8);
            for (float z : {2.924f,3.184f})
                box(body,{.671f*side,1.164f+(3.54f-z)*.236f,z},{.185f,.048f,.104f},k.dark);
            rod(body,{.688f*side,1.301f,3.184f},{.688f*side,1.357f,2.924f},.036f,steel);
        }
    }

    MeshBuilder m(turret);
    m.surface=iron;
    m.cylinder({0,1.515f,0},1.066f,.15f,16);
    armour(turret,{1.64f,-1.97f,1.3f,1.028f,1.2f},{2.007f,-2.07f,1.81f,1.113f,1.402f},k.dark);
    armour(turret,{2.007f,-2.07f,1.81f,1.113f,1.402f},{2.437f,-1.86f,.665f,.951f,.98f},k.field);
    box(turret,{0,2.05f,1.48f},{.342f,.255f,.469f},k.dark);
    for (float side : {-1.f,1.f}) {
        box(turret,{side*.836f,2.076f,-2.075f},{.286f,.232f,.34f},k.dark);
        m.surface=k.dark;
        m.cylinder({side*.512f,2.427f,-.591f},.365f,.092f,k.detail ? 12 : 6);
        if (!k.detail) continue;
        rod(turret,{side*.9f,2.222f,-1.481f},{side*1.038f,3.894f,-1.773f},.014f,rubber);
        for (int i=0; i<4; ++i) {
            const float z=-1.52f+i*.632f;
            box(turret,{side*(1.15f+.088f*z),2.048f,z},{.149f,.209f,.302f},i==2 ? k.band : k.field);
        }
        for (int i=0; i<3; ++i) {
            const float x=side*(.801f+i*.137f);
            rod(turret,{x,2.181f,1.075f},{x,2.386f,1.384f},.053f,iron);
        }
    }
    box(turret,{.598f,2.561f,.23f},{.218f,.162f,.174f},iron);
    box(turret,{.598f,2.56f,.41f},{.171f,.096f,.021f},lens);
    if (k.detail) {
        box(turret,{-.52f,2.607f,-.641f},{.062f,.165f,.071f},steel);
        box(turret,{-.52f,2.796f,-.62f},{.081f,.073f,.306f},iron);
        rod(turret,{-.52f,2.818f,-.403f},{-.52f,2.818f,.492f},.028f,iron);
    }
}

inline void transport(Out& out, const Kit& k) {
    box(out,{0,.859f,0},{.784f,.224f,4.059f},iron);
    box(out,{0,1.204f,-1.137f},{1.209f,.106f,2.988f},k.dark);
    box(out,{0,1.544f,3.041f},{1.184f,.395f,1.151f},k.field);
    armour(out,{1.92f,1.91f,4.16f,1.168f,1.168f},{2.986f,2.01f,3.878f,1.087f,1.085f},k.field);
    box(out,{0,3.01f,2.948f},{1.118f,.057f,.974f},k.dark);
    box(out,{0,.816f,4.171f},{1.218f,.167f,.167f},iron);
    box(out,{0,1.458f,4.21f},{.72f,.341f,.042f},rubber);
    for (int i=0; i<(k.detail ? 7 : 3); ++i)
        box(out,{0,1.193f+i*(k.detail ? .085f : .249f),4.259f},{.69f,.018f,.019f},steel);
    // Split windscreen recessed behind the central pillar.
    armour(out,{2.107f,4.081f,4.134f,1.082f,1.082f},{2.876f,3.868f,3.931f,1.012f,1.012f},rubber);
    armour(out,{2.13f,4.119f,4.143f,1.057f,1.057f},{2.842f,3.933f,3.957f,.989f,.989f},lens);
    for (float s : {-1.f,1.f}) {
        const float x=s*1.024f;
        for (float z : {-2.992f,-1.548f,3.007f}) roadWheel(out,k,x,z,.563f,.221f);
        box(out,{x,1.141f,3.01f},{.282f,.061f,.821f},k.dark);
        box(out,{x,1.305f,4.204f},{.152f,.095f,.028f},lamp);
        box(out,{x,1.104f,-4.143f},{.146f,.071f,.027f},red);
        box(out,{s*1.148f,2.494f,3.122f},{.011f,.352f,.651f},rubber);
        box(out,{s*1.162f,2.494f,3.122f},{.006f,.323f,.615f},lens);
        box(out,{s*1.18f,1.979f,3.019f},{.027f,.069f,.926f},k.band);
        box(out,{s*1.121f,1.592f,-1.128f},{.089f,.295f,2.964f},k.field);
        box(out,{s*.876f,1.436f,-1.148f},{.178f,.149f,2.845f},k.dark);
        box(out,{x,.849f,-3.66f},{.206f,.365f,.036f},rubber);
        if (k.detail) {
            rod(out,{x,2.837f,3.674f},{s*1.454f,2.837f,3.674f},.026f,iron);
            box(out,{s*1.466f,2.564f,3.677f},{.069f,.333f,.092f},rubber);
            box(out,{s*1.212f,1.841f,2.334f},{.037f,.038f,.133f},iron);
            box(out,{s*.997f,.677f,1.873f},{.271f,.078f,.309f},steel);
            box(out,{s*.97f,.876f,.437f},{.234f,.293f,.678f},k.dark);
            box(out,{s*1.001f,2.017f,-1.167f},{.085f,.239f,2.748f},k.dark);
            for (int i=0; i<5; ++i)
                box(out,{s*.813f,1.665f,-3.38f+i*1.096f},{.201f,.079f,.524f},k.canvas);
            rod(out,{s*.919f,2.158f,4.173f},{s*.406f,2.317f,4.122f},.018f,iron);
            rod(out,{s*.268f,2.254f,4.137f},{s*.543f,2.431f,4.098f},.016f,rubber);
            box(out,{s*1.136f,1.049f,4.242f},{.08f,.041f,.076f},red);
        }
    }
    rod(out,{0,2.016f,4.174f},{0,2.938f,3.927f},.044f,k.dark);
    // Slatted loading gate and bowed canvas roof with an open, shaded rear.
    box(out,{0,1.635f,-4.088f},{1.169f,.315f,.059f},k.field);
    box(out,{0,2.011f,1.788f},{1.16f,.701f,.067f},k.dark);
    armour(out,{2.691f,1.719f,1.846f,1.179f,1.179f},{3.212f,1.719f,1.846f,.809f,.809f},k.canvas);
    armour(out,{3.20f,1.719f,1.846f,.803f,.803f},{3.321f,1.719f,1.846f,.044f,.044f},k.canvas);
    if (k.detail) {
        for (int i=0; i<3; ++i) box(out,{0,1.426f+.181f*i,-4.152f},{1.131f,.023f,.019f},k.dark);
        for (float s : {-1.f,1.f}) {
            rod(out,{s*.405f,.776f,-4.16f},{s*.405f,1.421f,-4.16f},.024f,iron);
            box(out,{s*.857f,1.692f,-4.181f},{.041f,.249f,.028f},iron);
        }
        for (int i=0; i<2; ++i) box(out,{0,.79f+.222f*i,-4.176f},{.415f,.026f,.069f},steel);
        drum(out,{0,3.063f,-4.136f},.131f,.859f,k.canvas,10);
        for (float x : {-.68f,0.f,.68f}) drum(out,{x,3.063f,-4.136f},.143f,.033f,k.dark,10);
    }
    constexpr glm::vec2 arch[]={{-1.189f,1.824f},{-1.189f,2.814f},{-.823f,3.218f},
                                {0,3.327f},{.823f,3.218f},{1.189f,2.814f},{1.189f,1.824f}};
    MeshBuilder m(out);
    const int bays=k.detail ? 7 : 2;
    for (int i=0; i<=bays; ++i) {
        const float z=1.739f-5.826f*i/bays;
        for (int j=0; j<6; ++j) {
            const glm::vec3 a(arch[j],z), b(arch[j+1],z);
            rod(out,a,b,.039f,k.dark);
            if (i==bays) continue;
            const auto seam=glm::normalize(glm::cross(b-a,glm::vec3(0,0,-1)));
            m.surface=k.canvas;
            m.beam(a,b,{0,0,-5.826f/bays},seam*.018f);
        }
        if (k.detail) for (float side : {-1.f,1.f})
            box(out,{1.215f*side,1.594f,z},{.027f,.293f,.054f},k.dark);
    }
}

}
