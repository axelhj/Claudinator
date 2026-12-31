#pragma once

#include "gen/tower_massing.hpp"

namespace gen::towers {

struct Finish {
    Surface wall,trim,highlight;
    glm::vec3 glass;
    WindowKind pane;
    float pitch;
};

inline Finish finish(Style s) {
    using M=Material;
    using K=WindowKind;
    switch(s) {
        case Style::Deco:
            return {{M::Concrete,{1.14f,1.02f,.82f}}, {M::Aluminum,{.31f,.29f,.22f}},
                    {M::Aluminum,{1.f,.72f,.28f}}, {.49f,.65f,.73f}, K::Casement,2.52f};
        case Style::Sail:
            return {{M::Aluminum,{.32f,.58f,.67f}}, {M::Aluminum,{.88f,.95f,1.f}},
                    {M::TrimPaint,{1.05f,1.08f,1.1f}}, {.38f,.81f,.94f}, K::CurtainWall,1.85f};
        case Style::Arcade:
            return {{M::Brick,{.97f,.61f,.41f}}, {M::Concrete,{1.15f,1.02f,.8f}},
                    {M::TrimPaint,{.22f,.34f,.33f}}, {.8f,.78f,.63f}, K::Arched,3.54f};
        case Style::Truss:
            return {{M::Aluminum,{.22f,.29f,.35f}}, {M::Aluminum,{.85f,.85f,.8f}},
                    {M::TrimPaint,{.94f,.43f,.12f}}, {.43f,.56f,.67f}, K::CurtainWall,2.28f};
        case Style::Pagoda:
            return {{M::Concrete,{1.02f,.96f,.86f}}, {M::Aluminum,{.23f,.31f,.31f}},
                    {M::TrimPaint,{.73f,.23f,.11f}}, {.63f,.78f,.76f}, K::Ribbon,3.1f};
        case Style::Lantern:
            return {{M::Concrete,{.63f,.71f,.65f}}, {M::Aluminum,{.36f,.61f,.54f}},
                    {M::Aluminum,{.98f,.54f,.28f}}, {.41f,.75f,.63f}, K::CurtainWall,1.71f};
        default:
            return {{M::Aluminum,{.18f,.24f,.39f}}, {M::Aluminum,{.82f,.86f,.91f}},
                    {M::Aluminum,{.88f,.59f,.27f}}, {.48f,.63f,.96f}, K::Ribbon,2.9f};
    }
}

inline void design(HighRiseParams& p) {
    const auto s=style(p);
    if (s==Style::Classic) return;
    const auto palette=finish(s);
    Rng r(rng::hash(p.seed,0xC205));
    const auto tint=r.uniform(.87f,1.09f);
    p.crown=s==Style::Lantern ? Crown::Spire :
            (s==Style::Deco || s==Style::Arcade || s==Style::Pagoda) ? Crown::Stepped : Crown::Flat;
    p.crownHeight=p.floors>=16 ? r.uniform(9.f,18.f) : r.uniform(4.f,7.f);
    for (auto* f:{&p.podiumFacade,&p.tower}) {
        f->wall=palette.wall;
        f->wall.tint*=tint;
        f->groundWall=f->wall;
        f->ground.frameSurface=f->doorSpec.frameSurface=palette.trim;
        f->ground.glassTint=f->doorSpec.glassTint=palette.glass;
        auto w=defaultWindow(palette.pane);
        w.frameSurface=s==Style::Arcade ? palette.highlight : palette.trim;
        w.trimSurface=palette.trim;
        w.glassTint=palette.glass*tint;
        w.width=s==Style::Arcade ? 2.26f : 1.68f;
        w.sill=s==Style::Deco ? .46f : .63f;
        w.height=f->floorHeight-w.sill-(s==Style::Pagoda ? .84f : .47f);
        if (w.kind!=WindowKind::CurtainWall) w.glass=Glass::Office;
        f->windowGardens=false;
        f->a=f->b=w;
        f->bay=palette.pitch;
        f->corner=s==Style::Arcade ? .82f : s==Style::Twins ? .28f : .51f;
    }
}

}
