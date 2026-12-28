#include "gen/dugout.hpp"

#include "gen/interior.hpp"
#include "gen/shapes.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr float ceiling = -1.85f, floorY = -4.55f;
constexpr Surface dirt{Material::Rock, {.50f,.353f,.216f}};
constexpr Surface timber{Material::FloorBoards, {.68f,.55f,.39f}};
constexpr Surface beam{Material::FloorBoards, {.45f,.34f,.23f}};
constexpr Surface steel{Material::TrimPaint, {.123f,.136f,.12f}};
constexpr Surface olive{Material::TrimPaint, {.233f,.255f,.153f}};
constexpr Surface brass{Material::TrimPaint, {.66f,.44f,.13f}};
constexpr Surface canvas{Material::Cloth, {.27f,.27f,.175f}};
constexpr Surface light{Material::Lamp, {.86f,.69f,.43f}};

void box(MeshBuilder& m, Surface s, glm::vec3 centre, glm::vec3 half, unsigned faces = kAllFaces) {
    m.surface = s;
    m.box(centre,half,faces);
}

void trench(MeshBuilder& m, const battle::Dugout& d) {
    const float y = d.floor(0);
    m.surface = dirt;
    for (float end : {-1.f,1.f}) {
        m.quad({8*end,y*.5f,0},{2,-y*.5f*end,0},{0,0,-1});
        for (float z : {-1.f,1.f}) {
            glm::vec3 top(6*end,0,z), tip(10*end,0,z);
            if (end == z) std::swap(top,tip);
            m.tri({6*end,y,z},tip,top,{0,y},{tip.x-6*end,0},{top.x-6*end,0});
        }
    }
    for (float z : {-1.f,1.f})
        m.quad({0,y*.5f,z},{-6*z,0,0},{0,-y*.5f,0});
    m.surface = timber;
    if (!d.shelter) {
        m.quad({0,y,0},{6,0,0},{0,0,-1});
        return;
    }
    // The upper face also owns the vertical inner walls of the hatch.
    // The headroom beneath the whole trench remains continuous.
    const Rect opening{{-.82f,-.8f},{.82f,.8f}};
    const Frame deck{{0,y,0},{1,0,0},{0,0,-1},{0,1,0}};
    m.insetFrame(deck,{{-6,-1},{6,1}},opening,y-ceiling);
    m.windowId = kIndoorSurface;
    const Frame soffit{{0,ceiling,0},{1,0,0},{0,0,1},{0,-1,0}};
    m.surface = {Material::Concrete,{.58f,.52f,.42f}};
    m.insetFrame(soffit,{{-3.4f,-5.8f},{3.4f,1.15f}},opening,0);
    m.surface = timber;
    m.quad({0,floorY,-2.325f},{3.4f,0,0},{0,0,-3.475f});
    for (float s : {-1.f,1.f}) {
        m.surface = {Material::FloorBoards,{.91f,.8f,.59f}};
        m.quad({s*3.4f,-3.2f,-2.325f},{0,0,s*3.475f},{0,1.35f,0});
        m.quad({0,-3.2f,-2.325f+s*3.475f},{-s*3.4f,0,0},{0,1.35f,0});
    }
    m.windowId = 0;
}

// A low bank of excavated soil and two staggered courses of sandbags.
// The coarse version also serves as a smooth, snag-free collision boundary.
void breastwork(MeshBuilder& m, const battle::Dugout& d, bool detail) {
    float base = 0;
    if (d.wall) {
        hexa(m.vertices(),{{{-6.4f,-.12f,1},{-6.4f,-.12f,2.1f},{6.4f,-.12f,2.1f},{6.4f,-.12f,1},
                            {-5.98f,.23f,1},{-5.98f,.23f,1.59f},{5.98f,.23f,1.59f},{5.98f,.23f,1}}},dirt);
        base = .23f;
    }
    if (d.bags) {
        // A hit can take the earth bank before the bags. Retain the timber
        // sill below them so the stack meets the sloped lip on both sides.
        if (!d.wall) box(m,beam,{0,-.153f,1.28f},{5.97f,.15f,.168f});
        if (!detail) box(m,canvas,{0,base+.14f,1.29f},{6,.17f,.22f});
        else for (int row = 0; row < 2; ++row) for (int i = 0; i < 24-row; ++i) {
            const float n = float(i+24*row);
            const float x = (2*i+row-23)*.25f;
            const float z = 1.28f+.026f*std::sin(n*4.3f);
            const float y = base+.073f+.155f*row+.008f*std::cos(n*1.41f);
            const Surface fabric{Material::Cloth,glm::vec3(.41f,.36f,.25f)*(1.f-.037f*((5*i+row)%6))};
            for (float s : {-1.f,1.f}) {
                const float end = y+s*.088f;
                hexa(m.vertices(),{{{x-.258f,y,z-.219f},{x-.24f,y,z+.214f},
                                    {x+.25f,y,z+.21f},{x+.257f,y,z-.212f},
                                    {x-.196f,end,z-.158f},{x-.222f,end,z+.147f},
                                    {x+.213f,end,z+.123f},{x+.196f,end,z-.158f}}},fabric);
            }
        }
        base += .30f;
    }
    if (d.plate) for (float s : {-1.f,1.f}) {
        // Steel shields with an observation slot.
        const float x = 3.5f*s;
        box(m,olive,{x,base+.068f,1.33f},{.62f,.091f,.035f});
        for (float k : {-1.f,1.f})
            box(m,olive,{x+k*.47f,base+.218f,1.33f},{.15f,.059f,.035f});
        box(m,olive,{x,base+.324f,1.33f},{.62f,.047f,.035f});
        if (detail || (!d.wall && !d.bags)) for (float k : {-1.f,1.f})
            box(m,steel,{x+k*.536f,base+.01f,1.277f},{.027f,.338f,.02f});
    }
}

void revetment(MeshBuilder& m, const battle::Dugout& d) {
    const float y = d.floor(0);
    for (float s : {-1.f,1.f}) {
        for (int i = 0; i < 6; ++i) {
            const auto boards = Surface{Material::FloorBoards,timber.tint*(.77f+.08f*((i+2)%4))};
            box(m,boards,{0,y+.116f+i*.239f,.979f*s},{6,.115f,.028f},kAllFaces & ~(s<0 ? kBack : kFront));
        }
        for (int i = -5; i <= 5; ++i) {
            const float x = i*1.17f;
            box(m,beam,{x,-.781f,s*.922f},{.046f,.78f,.05f},kNoBottom);
            box(m,steel,{x,-.23f,s*.867f},{.029f,.025f,.012f});
        }
        // Drain slats are flush with the sloping approaches.
        for (int i = 0; i < 9; ++i) {
            const float x = s*(6.22f+.44f*i);
            m.surface = beam;
            m.quad({x,d.floor(x)+.012f,0},{.108f,-y*.027f*s,0},{0,0,-.8f});
        }
    }
}

void ladder(MeshBuilder& m, const battle::Dugout& d) {
    for (float s : {-1.f,1.f}) {
        box(m,steel,{.347f*s,-2.63f,.702f},{.032f,1.92f,.037f});
        box(m,brass,{.347f*s,-.92f,.702f},{.036f,.215f,.041f});
        for (float y : {d.floor(0)-.12f,floorY+.21f}) {
            const float length = y < -3 ? .224f : .054f;
            box(m,steel,{.347f*s,y,.70f+length},{.038f,.04f,length});
        }
        box(m,brass,{.852f*s,d.floor(0)+.009f,0},{.032f,.009f,.826f});
    }
    for (int i = 0; i < 11; ++i)
        box(m,i==10 ? brass : steel,{0,floorY+.22f+i*.275f,.694f},{.33f,.022f,.04f});
}

// Solid objects follow the same dimensions in the rendering and physics
// meshes. Tiny lamp fittings, map details and the rungs stay non-blocking.
void furniture(MeshBuilder& m, const battle::Dugout& d, bool detail) {
    for (int i = 0; i < d.seats; ++i) {
        const auto at = d.seat(i);
        const float side = at.x < 0 ? -1.f : 1.f;
        box(m,canvas,at+glm::vec3(0,.419f,0),{.263f,.041f,.315f});
        box(m,canvas,at+glm::vec3(.255f*side,.745f,0),{.028f,.154f,.302f});
        for (float s : {-1.f,1.f}) {
            box(m,steel,at+glm::vec3(.258f*side,.45f,s*.254f),{.019f,.45f,.019f},kNoBottom);
            box(m,steel,at+glm::vec3(-.212f*side,.197f,s*.254f),{.021f,.197f,.019f},kNoBottom);
            if (detail) box(m,beam,at+glm::vec3(.01f,.345f,s*.254f),{.25f,.036f,.022f});
        }
    }
    const auto top = glm::vec3(0,floorY+.782f,-4.5f);
    box(m,timber,top-glm::vec3(0,.04f,0),{.85f,.04f,.47f});
    for (float x : {-.74f,.74f}) {
        for (float z : {-.387f,.387f})
            box(m,beam,top+glm::vec3(x,-.426f,z),{.044f,.356f,.044f},kNoBottom);
        box(m,steel,top+glm::vec3(x,-.188f,0),{.036f,.046f,.405f});
    }
    if (!detail) return;
    // Paper, a pair of route markers, and a field radio with aerial.
    box(m,{Material::Cloth,{.86f,.75f,.49f}},top+glm::vec3(-.16f,.006f,.03f),{.454f,.005f,.32f});
    for (int i = -3; i <= 3; ++i)
        box(m,olive,top+glm::vec3(-.16f+.081f*i,.013f,.02f),{.003f,.002f,.287f});
    box(m,{Material::TrimPaint,{.21f,.39f,.55f}},top+glm::vec3(-.18f,.017f,.046f),{.378f,.003f,.012f});
    for (float s : {-1.f,1.f})
        box(m,s>0 ? brass : steel,top+glm::vec3(-.18f+s*.215f,.032f,.037f+s*.115f),{.021f,.02f,.026f});
    box(m,olive,top+glm::vec3(.574f,.105f,-.21f),{.192f,.105f,.131f});
    box(m,steel,top+glm::vec3(.574f,.105f,-.073f),{.17f,.08f,.013f});
    box(m,steel,top+glm::vec3(.716f,.458f,-.25f),{.008f,.266f,.008f});
    box(m,light,top+glm::vec3(.483f,.14f,-.057f),{.057f,.018f,.005f});
    for (int i = 0; i < 3; ++i)
        box(m,brass,top+glm::vec3(.59f+.049f*i,.062f,-.05f),{.015f,.015f,.018f});
}

void lining(MeshBuilder& m) {
    // Props and roof beams stay clear of both approaches and the shaft.
    for (float z : {-5.6f,-3.32f,-1.035f,.995f}) {
        box(m,beam,{0,ceiling-.08f,z},{3.4f,.08f,.092f},kAllFaces & ~kTop);
        for (float s : {-1.f,1.f}) {
            box(m,beam,{3.303f*s,-3.26f,z},{.09f,1.291f,.092f},kNoBottom);
            box(m,steel,{3.303f*s,-2.16f,z},{.098f,.053f,.101f});
        }
    }
    for (float z : {-2.15f,-4.42f}) {
        box(m,steel,{0,ceiling-.04f,z},{.615f,.041f,.128f});
        box(m,light,{0,ceiling-.121f,z},{.566f,.045f,.085f});
        for (float s : {-1.f,1.f}) box(m,steel,{s*.528f,ceiling-.135f,z},{.016f,.055f,.095f});
    }
    // A planning board on the rear wall, visible straight off the ladder.
    box(m,beam,{0,-3.005f,-5.73f},{1.24f,.668f,.061f});
    box(m,olive,{0,-3.005f,-5.66f},{1.182f,.612f,.013f});
    constexpr Surface paper{Material::Cloth,{.776f,.723f,.566f}};
    box(m,paper,{-.375f,-3.005f,-5.639f},{.715f,.525f,.008f});
    for (int i = -2; i <= 2; ++i) {
        box(m,canvas,{-.375f+i*.21f,-3.005f,-5.629f},{.004f,.51f,.003f});
        box(m,canvas,{-.375f,-3.005f+i*.157f,-5.629f},{.69f,.004f,.003f});
        box(m,i>0 ? brass : olive,{-.375f+i*.176f,-3.04f+.149f*std::sin(float(i*2)),-5.61f},
            {.044f,.03f,.021f});
    }
    for (float x : {.576f,.938f}) for (float y : {-2.725f,-3.245f}) {
        box(m,paper,{x,y,-5.632f},{.144f,.201f,.012f});
        box(m,brass,{x,y+.175f,-5.611f},{.014f,.014f,.012f});
    }
}
}

void addDugout(std::vector<Vertex>& out, const battle::Dugout& d, int lod) {
    MeshBuilder m(out);
    trench(m,d);
    breastwork(m,d,lod == 0);
    if (lod == 0) revetment(m,d);
    if (!d.shelter) return;
    if (lod < 2) ladder(m,d);
    if (lod == 0) {
        m.windowId = kIndoorSurface;
        furniture(m,d,true);
        lining(m);
    }
}

void dugoutCollision(std::vector<glm::vec3>& triangles, const battle::Dugout& d) {
    std::vector<Vertex> shell;
    MeshBuilder m(shell);
    trench(m,d);
    breastwork(m,d,false);
    if (d.shelter) furniture(m,d,false);
    triangles.reserve(triangles.size()+shell.size());
    for (const auto& v : shell) triangles.push_back(v.pos);
}

}
