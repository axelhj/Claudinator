#pragma once

#include "gen/barn_storage.hpp"

namespace gen {

// Only the selected barn or shed needs an inside. Leave the external
// collision box intact and line the walls around the real pane openings.
inline void storageRoom(MeshBuilder& m,const InteriorPlan& p) {
    const auto& room=p.floors.front();
    const auto& box=room.bounds;
    const auto c=box.centre(), half=.5f*box.size();
    const bool barn=p.use==InteriorUse::Barn;
    constexpr Surface timber{Material::TrimPaint,{.32f,.18f,.085f}};
    constexpr Surface wood{Material::TrimPaint,{.54f,.34f,.18f}};
    constexpr Surface metal{Material::Aluminum,{.18f,.23f,.27f}};
    const float floor=room.base+.013f;
    m.surface={Material::Concrete,{.58f,.54f,.49f}};
    m.box({c.x,floor-.05f,c.y},{half.x-.04f,.05f,half.y-.04f});
    m.surface=timber;
    m.box({c.x,room.top-.06f,c.y},{half.x-.04f,.06f,half.y-.04f});
    const auto walls=footprintWalls(box.min,box.max,0);
    for (int i=0;i<4;++i) {
        const auto& [f,w]=walls[i];
        const int windows=barn ? (i%2 ? int(std::round(w/room.facade.bay)) : i==2) : i==1;
        const auto panel=[&](float x,float y,float end,float top) {
            if (end>x && top>y) m.block(f,{{x,y},{end,top}},-.165f,-.12f,kBack);
        };
        m.surface={Material::TrimPaint,barn ? glm::vec3(.39f,.27f,.15f) : glm::vec3(.56f,.47f,.33f)};
        if (!windows) { panel(0,floor,w,room.top); continue; }
        const float sill=barn ? 1.7f : 1.18f, lintel=barn ? 2.6f : 1.62f;
        const float radius=barn ? .45f : .27f;
        panel(0,floor,w,sill);
        panel(0,lintel,w,room.top);
        float at=0.f;
        for (int j=0;j<windows;++j) {
            const float x=w*(j+.5f)/windows;
            panel(at,sill,x-radius,lintel);
            at=x+radius;
        }
        panel(at,sill,w,lintel);
    }
    const float x=box.min.x+(barn ? .969f : .45f);
    // Storage shelves face the shed window, with cans and crates.
    const float span=std::min(1.6f,half.y-.27f);
    m.surface=metal;
    for (float end:{c.y-span,c.y+span})
        for (float post:{x-.20f,x+.2f}) m.box({post,floor+.84f,end},{.029f,.84f,.03f});
    Rng r(p.seed);
    for (int level=0;level<4;++level) {
        const float y=floor+.17f+.45f*level;
        m.surface=wood;
        m.box({x,y,c.y},{.25f,.032f,span});
        for (float z=c.y-span+.23f;z<c.y+span-.12f;z+=.36f) {
            const float h=r.uniform(.09f,.18f);
            m.surface=r.chance(.42f) ? wood : Surface{Material::TrimPaint,{.17f,.36f,.42f}};
            m.box({x,y+.032f+h,z},{.17f,h,.14f});
        }
    }
    if (!barn) return;
    const bool steel=room.facade.wall.material==Material::CorrugatedSteel;
    farm::rafters(m,room,steel);
    if (steel) {
        if (half.y>2.96f) farm::seeder(m,{c.x,floor,c.y},p.seed);
        return;
    }
    if (half.y>4.06f) farm::roundBales(m,{c.x,floor,box.min.y+2.146f});
    for (int i=0;i<4;++i)
        for (int j=0;j<2+(i&1);++j) {
            const glm::vec3 at(c.x-2.f+1.24f*i,floor+.31f+.62f*j,c.y+1.5f);
            m.surface={Material::Cloth,{.68f,.485f,.19f}};
            m.box(at,{.61f,.31f,.42f});
            m.surface=timber;
            for (float s:{-.34f,.34f}) m.box(at+glm::vec3(s,0,0),{.019f,.313f,.425f});
        }
}
}
