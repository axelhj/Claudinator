#pragma once

#include "gen/placement.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace gen::desert {

inline constexpr Surface lime{Material::TrimPaint,{1.f,.95f,.79f}};
inline constexpr Surface honey{Material::Concrete,{1.f,.85f,.60f}};
inline constexpr Surface ochre{Material::TrimPaint,{.77f,.48f,.23f}};
inline constexpr Surface timber{Material::TrimPaint,{.25f,.135f,.075f}};
inline constexpr Surface recess{Material::TrimPaint,{.067f,.048f,.027f}};
inline constexpr float parapet=.69f, gateHalf=1.72f;

// Keep ordinary houses and the homes inside compounds on the same
// residential interior, entrance, stair, glass breakage and damage paths.
inline BuildingParams house(const Placement& placement) {
    BuildingParams b;
    b.type=BuildingType::Villa;
    auto& p=b.villa;
    p.seed=placement.seed;
    p.desert=true;
    p.pitch=0;
    p.roof=lime;
    Rng r(rng::hash(p.seed,0xA7AB));
    const auto lot=placement.lot;
    const auto size=lot.size();
    if (size.x>=18.f && size.y>=19.f &&
        (size.x>30.f || rng::hash(p.seed,0xA27)%7==0)) {
        const float width=std::min(size.x-1.6f,43.f);
        const float depth=std::min(size.y-2.2f,37.f);
        p.courtyard=frontBox(lot,0,width,depth,1.35f);
        // Keep the recessed doorway within the 5.5 m entrance search.
        p.box=frontBox(p.courtyard,0,width-5.7f,depth-7.25f,5.f);
    } else {
        const float setback=std::clamp(size.y*.14f,1.2f,3.8f)*r.uniform(.82f,1.19f);
        const float width=std::min(size.x-1.45f,r.uniform(10.2f,17.2f));
        const float depth=std::min(size.y-setback-.86f,r.uniform(9.2f,15.4f));
        p.box=frontBox(lot,0,width,depth,setback);
    }
    auto& f=p.facade;
    f.seed=p.seed;
    f.windowGardens=false;
    f.floors=p.fortified() ? r.range(2,3) : r.chance(.38f) ? 1 : r.chance(.70f) ? 2 : 3;
    if (p.box.size().x<7.5f || p.box.size().y<8.65f) f.floors=1;
    f.groundHeight=r.uniform(3.43f,3.78f);
    f.floorHeight=r.uniform(3.16f,3.45f);
    f.corner=.45f;
    // Odd counts centre the entrance exactly on the outer gate.
    const float span=p.box.size().x-2*f.corner;
    const int bays=std::max(3,2*int(.5f*span/r.uniform(2.85f,3.56f))+1);
    f.bay=span/bays;
    constexpr std::array<glm::vec3,5> plaster{{
        {.98f,.95f,.86f},{.97f,.88f,.71f},{1.f,.97f,.91f},{.99f,.94f,.78f},{.96f,.96f,.92f}}};
    constexpr std::array<glm::vec3,5> paint{{
        {.06f,.34f,.33f},{.095f,.27f,.47f},{.37f,.17f,.08f},{.26f,.13f,.073f},{.08f,.23f,.27f}}};
    f.wall=f.groundWall=r.chance(.075f) ? Surface{Material::Brick,{.81f,.46f,.28f}}
                                          : Surface{Material::TrimPaint,r.pick(plaster)};
    const bool arched=r.chance(.52f);
    f.a=defaultWindow(arched ? WindowKind::Arched : WindowKind::Casement);
    f.a.width=r.uniform(.87f,1.22f);
    f.a.height=arched ? 1.94f : 1.51f;
    f.a.sill=arched ? .79f : .89f;
    f.a.depth=.24f;
    f.a.rows=arched ? 3 : 2;
    f.a.frameSurface=timber;
    f.a.trimSurface=r.chance(.45f) ? honey : lime;
    f.a.shutterTint=r.pick(paint);
    f.a.shutters=!arched && f.bay>2.6f && r.chance(.56f);
    f.b=f.a;
    f.b.cols=1;
    f.b.width*=.76f;
    f.door=true;
    f.doorSpec.arch=arched || rng::hash(p.seed,0xC203)%5==0;
    f.doorSpec.width=1.42f;
    f.doorSpec.height=2.74f;
    f.doorSpec.depth=.22f;
    f.doorSpec.frameSurface={Material::TrimPaint,f.a.shutterTint};
    f.doorSpec.trimSurface=honey;
    randomRhythm(r,f);
    return b;
}

enum class Part { Tower, Wall, Gate, Vent, Parapet };

// Main body supplies the deck. Separate shapes keep the walk through
// the gate, around the courtyard and across the roof free of solid boxes.
template<class Emit>
inline void pieces(const VillaParams& p,Emit emit) {
    const auto& b=p.box;
    const float h=facadeHeight(p.facade), edge=h+parapet;
    for (const float x:{b.min.x,b.max.x-.30f})
        emit(Part::Parapet,LocalBox{{x,h,b.min.y},{x+.30f,edge,b.max.y}});
    for (const float z:{b.min.y,b.max.y-.30f})
        emit(Part::Parapet,LocalBox{{b.min.x+.30f,h,z},{b.max.x-.30f,edge,z+.30f}});
    if (p.fortified() || rng::hash(p.seed,0xA18)%4==0) {
        const float x=b.min.x+1.87f,z=b.min.y+2.f;
        emit(Part::Vent,LocalBox{{x-.98f,h,z-.95f},{x+.98f,h+3.64f,z+.95f}});
    }
    if (!p.fortified()) return;
    const auto& court=p.courtyard;
    const float left=court.min.x,right=court.max.x,front=court.max.y,back=court.min.y;
    const float top=8.7f+float(rng::hash(p.seed,0xA27E)%5)*.51f;
    for (float x:{left,right-3.42f})
        emit(Part::Tower,LocalBox{{x,0,front-3.42f},{x+3.42f,top,front}});
    for (float x:{left+.43f,right-1.03f})
        emit(Part::Wall,LocalBox{{x,0,back+.49f},{x+.60f,3.85f,front-3.42f}});
    emit(Part::Wall,LocalBox{{left+.43f,0,back},{right-.43f,3.85f,back+.49f}});
    emit(Part::Wall,LocalBox{{left+3.42f,0,front-1.65f},{-gateHalf,4.78f,front-.83f}});
    emit(Part::Wall,LocalBox{{gateHalf,0,front-1.65f},{right-3.42f,4.78f,front-.83f}});
    emit(Part::Gate,LocalBox{{-gateHalf,3.87f,front-1.65f},{gateHalf,4.78f,front-.83f}});
}

// These pieces belong to the roof, unlike the free-standing gate and
// towers. A collapsed roof takes its shade, seat and their solids with it.
enum class Terrace { Post, Canopy, Seat };

template<class Emit>
inline void terraceParts(const VillaParams& p,Emit emit) {
    const auto plan=rng::hash(p.seed,0xD508);
    const auto size=p.box.size();
    if (size.x<7.5f || size.y<7.2f || plan%8>=(p.fortified() ? 6 : 4)) return;
    const float h=facadeHeight(p.facade);
    const float width=std::clamp(size.x*.37f,3.54f,5.73f);
    const float depth=std::clamp(size.y*.371f,2.77f,4.14f);
    const float left=(plan>>4)%2 ? p.box.min.x+1.153f : p.box.max.x-1.153f-width;
    const float right=left+width,front=p.box.max.y-1.181f,back=front-depth;
    const float y=h+2.464f+.112f*float((plan>>5)%4);
    for (float x:{left,right}) for (float z:{back,front})
        emit(Terrace::Post,LocalBox{{x-.08f,h,z-.08f},{x+.08f,y,z+.08f}});
    emit(Terrace::Canopy,LocalBox{{left-.16f,y,back-.16f},{right+.16f,y+.223f,front+.16f}});
    emit(Terrace::Seat,LocalBox{{left+.22f,h,back+.12f},{right-.22f,h+.475f,back+.75f}});
}

inline std::vector<LocalBox> boxes(const VillaParams& p) {
    std::vector<LocalBox> result;
    pieces(p,[&](Part,LocalBox box){result.push_back(box);});
    terraceParts(p,[&](Terrace,LocalBox box){result.push_back(box);});
    return result;
}

}
