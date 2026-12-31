#pragma once

#include "gen/placement.hpp"

#include <array>

namespace gen {

inline VillaParams lakeHouse(std::uint64_t seed) {
    constexpr std::array<glm::vec3, 6> paints{{
        {.71f,.15f,.09f}, {.50f,.28f,.14f}, {.24f,.40f,.31f},
        {.85f,.55f,.21f}, {.42f,.56f,.58f}, {.80f,.72f,.55f}
    }};
    Rng r(seed);
    VillaParams p;
    p.cottage = true;
    p.seed = seed;
    p.hip = false;
    p.chimney = true;
    p.pitch = r.uniform(.71f,.96f);
    p.garageSide = r.chance(.5f) ? 1 : -1;
    const glm::vec2 half{r.uniform(3.8f,4.8f),r.uniform(3.6f,4.5f)};
    p.box = {-half,half};
    p.roof = r.chance(.6f) ? Surface{Material::StandingSeam,{.24f,.29f,.30f}}
                           : Surface{Material::Shingles,{.62f,.34f,.23f}};
    auto& f = p.facade;
    f.seed = seed;
    f.floors = 1;
    f.groundHeight = 3.1f;
    f.corner = .32f;
    f.bay = (2.f*half.x-2.f*f.corner)/3.f;
    f.wall = f.groundWall = {Material::Clapboard,r.pick(paints)};
    f.a = defaultWindow(WindowKind::Sash);
    f.a.cols = 2;
    f.a.rows = 3;
    f.a.height = 1.46f;
    f.a.width = 1.14f;
    f.a.sill = .88f;
    f.a.sillTrim = true;
    f.a.shutters = r.chance(.75f);
    f.a.shutterTint = r.chance(.5f) ? glm::vec3(.11f,.22f,.19f) : glm::vec3(.31f,.16f,.12f);
    f.b = f.a;
    f.symmetric = f.door = true;
    f.doorSpec = defaultDoor();
    f.doorSpec.frameSurface.tint = f.a.shutterTint;
    return p;
}

inline void riverFinish(VillaParams& p) {
    Rng r(rng::hash(p.seed,0xB44C));
    const auto white=glm::vec3(.94f,.91f,.83f)*r.uniform(.82f,1.04f);
    p.facade.wall=p.facade.groundWall={Material::Concrete,white};
    p.roof={Material::Shingles,r.chance(.62f) ? glm::vec3(.64f,.32f,.19f) : glm::vec3(.27f,.30f,.32f)};
    p.facade.floors=r.chance(.6f) ? 2 : 1;
    p.pitch=r.uniform(.59f,.88f);
}

inline constexpr float kGalleryDepth = 1.85f, kGalleryTop = .04f, kGalleryEave = 2.45f;
inline constexpr float kGalleryGap = 1.13f, kGalleryRail = .94f;

inline std::vector<LocalBox> cottageBoxes(const VillaParams& p) {
    const auto half = p.box.max;
    const float w = half.x-.17f, z = half.y+kGalleryDepth;
    std::vector<LocalBox> boxes{{{-w,0,half.y},{w,kGalleryTop,z}}};
    for (const float side : {-1.f,1.f}) {
        for (const float x : {side*kGalleryGap,side*(w-.12f)})
            boxes.push_back({{x-.073f,kGalleryTop,z-.24f},{x+.073f,kGalleryEave,z-.094f}});
        const float x = side*(kGalleryGap+w-.12f)*.5f, h = (w-.12f-kGalleryGap)*.5f;
        boxes.push_back({{x-h,kGalleryTop,z-.22f},{x+h,kGalleryRail,z-.11f}});
    }
    return boxes;
}

inline void cottageDetails(MeshBuilder& m, const VillaParams& p, float H, float rise, int lod) {
    const auto half = p.box.max;
    const float w = half.x-.17f, z = half.y+kGalleryDepth;
    const Surface trim{Material::TrimPaint,{.96f,.90f,.77f}};
    const Surface wood{Material::TrimPaint,{.41f,.25f,.14f}};
    const auto chimney = glm::vec3(half.x*.27f*p.garageSide,H+rise,-half.y*.55f);
    m.surface = {Material::Brick,{.58f,.33f,.25f}};
    m.box(chimney-glm::vec3(0,.54f,0),{.36f,1.35f,.31f},kNoBottom);
    m.surface = {Material::Concrete,{.29f,.26f,.23f}};
    m.box(chimney+glm::vec3(0,.84f,0),{.44f,.055f,.38f});
    m.surface = p.roof;
    const float top=p.facade.groundHeight-.15f;
    m.beam({-half.x,top,half.y},{half.x,top,half.y},
           {0,kGalleryEave-top,kGalleryDepth+.24f},{0,.09f,0});
    const auto boxes = cottageBoxes(p);
    for (std::size_t i=0; i<boxes.size(); ++i) {
        auto b = boxes[i];
        m.surface = i == 0 ? Surface{Material::FloorBoards,{.72f,.52f,.37f}} : trim;
        if (b.max.y == kGalleryRail) b.min.y = kGalleryRail-.1f;
        else if (i) b.max.y += .079f;
        m.box((b.min+b.max)*.5f,(b.max-b.min)*.5f,kNoBottom);
    }

    const float y = H + .45f*rise;
    const Frame frame{{0,y,half.y+.04f},{1,0,0},{0,1,0},{0,0,1}};
    m.surface = trim;
    m.block(frame,{{-.67f,-.59f},{.67f,.59f}},-.045f,.055f);
    m.surface = {Material::Glass,{.72f,.80f,.83f}};
    m.windowId = windowId(rng::hash(p.seed,0x10F7),Glass::Home);
    m.face(frame,{{-.57f,-.49f},{.57f,.49f}},.060f);
    m.windowId = 0;
    if (lod >= 2) return;
    m.surface = trim;
    m.block(frame,{{-.76f,-.66f},{.76f,-.585f}},-.036f,.16f);
    m.block(frame,{{-.035f,-.5f},{.035f,.5f}},.058f,.082f);
    m.block(frame,{{-.57f,-.03f},{.57f,.03f}},.060f,.080f);
    m.box({0,kGalleryEave,z+.23f},{half.x,.072f,.035f});
    for (const float side : {-1.f,1.f}) {
        if (p.facade.a.shutters) {
            m.surface = {Material::TrimPaint,p.facade.a.shutterTint};
            m.box(frame.at(side*.94f,0),{.22f,.55f,.038f},kNoBack);
            if (!lod) {
                m.surface.tint *= 1.30f;
                for (float dy : {-.39f,.39f})
                    m.box(frame.at(side*.94f,dy,.05f),{.21f,.043f,.018f},kNoBack);
            }
        }
        const float inner = side*kGalleryGap, outer = side*(w-.12f);
        const float length = std::abs(outer-inner);
        m.surface = wood;
        m.box({(inner+outer)*.5f,.19f,z-.17f},{length*.5f,.048f,.05f});
        if (lod > 0) continue;
        m.surface = trim;
        for (int i=1; i<10; ++i)
            m.box({glm::mix(inner,outer,float(i)*.1f),.54f,z-.17f},{.042f,.32f,.032f},kNoBottom);
        for (const float x : {inner,outer}) {
            const float dx = x == inner ? .42f*side : -.42f*side;
            m.beam({x,2.f,z-.21f},{x+dx,2.50f,z-.21f},{.09f,0,0},{0,0,.08f});
        }
    }
}

}
