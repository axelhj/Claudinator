#pragma once
#include "gen/building.hpp"
#include "gen/plant_parts.hpp"

#include <algorithm>

namespace gen {

inline void houseFinish(FacadeSpec& f, Surface& roof, std::uint64_t seed) {
    Rng r(rng::hash(seed,0xC07A6E));
    constexpr glm::vec3 walls[] = {{.82f,.91f,1.f},{.13f,.365f,.48f},{.93f,.60f,.18f},
        {.65f,.235f,.16f},{.22f,.415f,.33f},{.18f,.24f,.32f},{.89f,.75f,.54f},{.45f,.61f,.72f}};
    constexpr glm::vec3 accents[] = {{.06f,.19f,.22f},{.06f,.135f,.26f},{.42f,.075f,.036f},
        {.14f,.22f,.095f},{.065f,.073f,.092f}};
    const auto trim = r.pick(accents);
    const int style = r.range(0,7);
    if (style < 3) {
        f.wall = {Material::TrimPaint,style ? glm::vec3(.96f,.9f,.79f) : glm::vec3(.84f,.72f,.55f)};
        roof = {Material::Shingles,style==1 ? glm::vec3(1.95f,.48f,.23f) : glm::vec3(1.45f,.48f,.31f)};
    } else if (style < 7) {
        f.wall = {Material::Clapboard,r.pick(walls)};
        roof = {style==6 ? Material::StandingSeam : Material::Shingles, {.39f,.49f,.65f}};
    } else {
        f.wall = {Material::Brick,{.94f,.57f,.43f}};
        roof = {Material::Shingles,{.52f,.45f,.39f}};
    }
    f.groundWall = style==4 && f.floors>1 ? Surface{Material::Brick,{.73f,.48f,.36f}} : f.wall;
    f.doorSpec.frameSurface = {Material::TrimPaint,trim};
    for (auto* w : {&f.a,&f.b,&f.top}) {
        w->shutters = (style<3 || style==5) && w->kind!=WindowKind::Bay;
        w->shutterTint = trim;
        w->frameSurface = {Material::TrimPaint,style==6 ? trim : glm::vec3(.96f,.94f,.87f)};
        w->cols = style==6 ? 1 : 2;
        w->rows = style<3 ? 3 : 2;
        w->depth = style<3 ? .19f : .115f;
        w->sillTrim = true;
    }
}

inline void windowFlowers(MeshBuilder& m,const Frame& f,float x,float base,float width,Rng& r) {
    const float half=width*.5f;
    constexpr glm::vec3 blooms[]={{1.f,.055f,.076f},{1.25f,.76f,.19f},{.92f,.38f,.76f},{1.f,.96f,.9f}};
    const auto colour=r.pick(blooms);
    const int count=std::clamp(int(width/.215f),4,9);
    const auto savedId=m.windowId;
    // Cross the sprays above the planter lip so the flowers are visible
    // both from the street below and from the window above.
    const auto spray=[&](glm::vec3 centre, float radius, float tilt, plant::Pattern pattern) {
        const auto u=f.right*radius+f.out*r.uniform(-.031f,.031f);
        const auto v=f.up*radius+f.out*tilt;
        m.windowId=pattern | (r.below(16)<<8);
        m.quad(centre-u-v,centre+u-v,centre+u+v,centre-u+v,{0,0},{1,0},{1,1},{0,1});
    };
    for (int i=0;i<count;++i) {
        const float u=x-half+width*(i+r.uniform(.36f,.64f))/float(count);
        const float h=base+r.uniform(.025f,.085f);
        m.surface={Material::Leaves,{.86f,1.18f,.71f}};
        spray(f.at(u,h,.21f),.15f,-.085f,plant::kSmallLeaves);
        spray(f.at(u,h-.025f,.365f),.144f,.087f,plant::kSmallLeaves);
        m.surface.tint=colour*r.uniform(.8f,1.1f);
        spray(f.at(u-.025f,h+.065f,.29f),.11f,-.09f,plant::kFlowers);
        spray(f.at(u+.034f,h+.01f,.4f),.093f,.055f,plant::kFlowers);
    }
    m.windowId=savedId;
}

inline void windowGarden(MeshBuilder& m,const Frame& f,Rect cell,const WindowSpec& w,
                         std::uint64_t seed,int lod) {
    if (w.door || w.kind==WindowKind::Bay || lod>=2) return;
    Rng r(seed);
    const auto opening = openingIn(cell,w);
    const float x=opening.centre().x, base=opening.min.y, top=opening.max.y;
    const float half=opening.w()*.5f;
    if (!w.shutters && r.chance(.38f)) {
        m.surface={Material::TrimPaint,w.shutterTint};
        m.block(f,{{x-half-.14f,top+.035f},{x+half+.14f,top+.117f}},.02f,.58f);
        if (!lod) for (float sign : {-1.f,1.f}) {
            const float a=x+sign*(half+.08f);
            m.block(f,{{a-.03f,top-.24f},{a+.03f,top+.03f}},.01f,.34f);
        }
    }
    if (base<cell.min.y+.26f || !r.chance(.53f)) return;
    m.surface={Material::TrimPaint,w.shutterTint};
    m.block(f,{{x-half,base-.25f},{x+half,base-.07f}},.08f,.42f);
    if (!lod) {
        m.surface.tint *= 1.24f;
        m.block(f,{{x-half-.018f,base-.102f},{x+half+.018f,base-.052f}},.045f,.445f);
        m.surface={Material::Aluminum,{.12f,.117f,.10f}};
        for (const float side : {-1.f,1.f}) {
            const float a=x+side*half*.72f;
            m.block(f,{{a-.024f,base-.29f},{a+.024f,base-.247f}},0,.365f);
        }
    }
    m.surface={Material::Hedge,{.81f,1.14f,.69f}};
    m.block(f,{{x-half+.03f,base-.075f},{x+half-.03f,base+.008f}},.16f,lod ? .45f : .34f);
    if (lod) return;

    windowFlowers(m,f,x,base,opening.w(),r);
}
}
