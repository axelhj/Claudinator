#pragma once

#include "gen/building_condition.hpp"
#include "gen/entry_light.hpp"
#include "gen/placement.hpp"
#include "gen/historic_roof.hpp"
#include "gen/historic_gardens.hpp"
#include "gen/historic_steps.hpp"
#include "gen/historic_trade.hpp"

namespace gen::stone {

inline BuildingParams house(const Placement& placement) {
    BuildingParams b;
    b.type = BuildingType::Loft;
    auto& p = b.office;
    p.stone = placement.stone;
    p.partyWalls = placement.partyWalls;
    p.historic = !placement.rowFloors;
    p.seed = placement.seed;
    p.style = OfficeStyle::Loft;
    p.box = placement.lot;
    if (placement.rowFloors) {
        // Leave a narrow isolation joint between adjacent walls. This also
        // keeps a destroyed neighbour's exposed side clean at oblique views.
        p.box.min.x+=.035f;
        p.box.max.x-=.035f;
    }
    p.box.max.y -= 1.48f;
    p.box.min.y = std::max(p.box.min.y + .16f, p.box.max.y - 13.6f);
    p.canopy = p.shops = p.waterTank = false;
    p.hvac = 0;
    const bool dark = p.stone == StoneHouse::Brownstone;
    Rng r(p.seed);
    constexpr glm::vec3 pale[]{{.94f,.84f,.67f},{.88f,.84f,.78f},{.78f,.73f,.61f},{.89f,.75f,.63f}};
    constexpr glm::vec3 brown[]{{.54f,.28f,.18f},{.62f,.35f,.23f},{.49f,.31f,.23f},{.67f,.46f,.33f}};
    constexpr glm::vec3 paint[]{{.06f,.135f,.16f},{.14f,.22f,.13f},{.22f,.092f,.057f},{.08f,.095f,.125f}};
    const auto tint = dark ? r.pick(brown) : r.pick(pale);
    const auto wood = r.pick(paint);
    auto& f = p.facade;
    f.seed = p.seed;
    f.wall = {Material::Concrete, tint};
    f.groundWall = {Material::Concrete, tint * r.uniform(.72f,.91f)};
    f.groundHeight = r.uniform(3.64f,3.94f);
    f.floorHeight = r.uniform(3.03f,3.32f);
    f.floors = r.chance(.56f) ? 4 : dark ? 3 : r.range(3,5);
    f.bay = r.uniform(2.48f,3.12f);
    f.corner = .45f;
    f.a = defaultWindow(dark ? WindowKind::Sash : WindowKind::Casement);
    f.a.frameSurface = {Material::TrimPaint, r.chance(.68f) ? glm::vec3(.85f,.81f,.71f) : wood};
    f.a.trimSurface = {Material::Concrete, tint*1.14f};
    f.a.width = r.uniform(1.13f,1.42f);
    f.a.height = dark ? 1.94f : 2.12f;
    f.a.sill = dark ? .59f : .45f;
    f.a.cols = 2; f.a.rows = dark ? 2 : 3;
    f.a.depth = .19f;
    f.a.lintel = false;
    f.a.shutters = !dark && p.seed%5 == 1;
    f.a.shutterTint = wood;
    if (p.seed%3 == 2) f.a.rows = dark ? 1 : 2;
    if (p.seed%5 == 3) f.a.cols = 3;
    f.b = f.a;
    f.topOwn = true;
    f.top = f.a;
    f.top.height = 1.61f;
    f.groundOwn = true;
    f.ground = f.a;
    f.ground.width = f.a.width + .12f;
    f.ground.height = 2.32f;
    f.ground.arch = dark ? r.chance(.33f) : p.seed%4 != 0;
    f.ground.shutters = false;
    f.door = true;
    f.doorSpec = defaultDoor();
    f.doorSpec.arch = true;
    f.doorSpec.lintel = false;
    f.doorSpec.height = 2.81f;
    f.doorSpec.width = 1.39f;
    f.doorSpec.frameSurface = {Material::TrimPaint, wood};
    p.parapet = r.uniform(.48f, .74f);
    if (p.historic) {
        historic::decorate(p);
        if (historic::shopHouse(p)) {
            p.shops=true;
            f.ground.glass=Glass::Shop;
            f.ground.rows=1;
            f.ground.cols=2;
            f.ground.frameSurface={Material::TrimPaint,historic::trade(p.seed).paint};
        }
    }
    return b;
}

inline constexpr Surface iron{Material::Aluminum,{.092f,.106f,.12f}};

inline void lintels(MeshBuilder& m, const Wall& wall, const FacadeSpec& f, int lod, bool front,bool old) {
    const auto bays = repeatAlong(wall.width-2.f*f.corner, f.bay);
    const auto& frame = wall.frame;
    const auto stone = f.a.trimSurface;
    for (int level = 0; level < f.floors; ++level) {
        const float y = level ? f.groundHeight+(level-1)*f.floorHeight : 0.f;
        for (int i = 0; i < bays.count; ++i) {
            const auto& pane = windowAt(f,level,i,bays.count,front);
            const float x = f.corner+i*bays.step;
            const auto o = openingIn({{x,y},{x+bays.step,y+(level ? f.floorHeight : f.groundHeight)}},pane);
            if (old && front) {
                if (!pane.door) historic::sill(m,frame,o,pane,level,lod);
                else if (!lod) historic::doorFurniture(m,frame,o,f);
                if (!pane.arch) {
                    historic::lintel(m,frame,o,f,level,i,bays.count,lod);
                    continue;
                }
            }
            if (old && !front && (lod || level>1)) {
                historic::mullions(m,frame,o,pane,!lod);
                m.surface=stone;
                m.face(frame,{{o.min.x-.13f,o.min.y-.093f},{o.max.x+.13f,o.min.y}},.094f);
            }
            m.surface = stone;
            if (!pane.arch) {
                if (old && (lod || level>1)) {
                    m.face(frame,{{o.min.x-.13f,o.max.y},{o.max.x+.13f,o.max.y+.14f}},.088f);
                    continue;
                }
                m.block(frame,{{o.min.x-.13f,o.max.y},{o.max.x+.13f,o.max.y+.14f}},.0f,.155f);
                if (lod == 0 && level == 1)
                    m.block(frame,{{o.min.x-.19f,o.max.y+.14f},{o.max.x+.19f,o.max.y+.21f}},0,.205f);
                continue;
            }
            const float radius = o.w()*.5f, cy = o.max.y-radius;
            const float trim = pane.door ? .205f : .125f;
            for (float side : {-1.f,1.f}) {
                const float a = o.centre().x + side*(radius+.5f*trim);
                m.block(frame,{{a-.5f*trim,o.min.y},{a+.5f*trim,cy}},0,trim);
                if (!lod) m.block(frame,{{a-.15f,cy-.12f},{a+.15f,cy}},0,trim+.06f);
            }
            // Wedge-shaped blocks meet the eight segments of the window arch.
            for (int j=0; j<8; ++j) {
                const auto point = [&](int k,float r,float z) {
                    const float t = float(k)*.392699082f;
                    return frame.at(o.centre().x+r*std::cos(t),cy+r*std::sin(t),z);
                };
                const auto a = point(j,radius,trim), b = point(j+1,radius,trim);
                const auto c = point(j+1,radius+trim,trim), d = point(j,radius+trim,trim);
                m.surface.tint = stone.tint*(j%2 ? 1.f : .91f);
                m.quad(a,d,c,b,{0,0},{.18f,0},{.18f,.31f},{0,.31f});
                if (old && lod) continue;
                m.quad(d,point(j,radius+trim,0),point(j+1,radius+trim,0),c,{0,0},{.15f,0},{.15f,.31f},{0,.31f});
                m.quad(a,b,point(j+1,radius,0),point(j,radius,0),{0,0},{.31f,0},{.31f,.15f},{0,.15f});
            }
            m.surface = stone;
            const float mid = o.centre().x;
            m.block(frame,{{mid-.113f,o.max.y-.03f},{mid+.113f,o.max.y+trim+.064f}},.01f,trim+.04f);
        }
    }
}

inline void endTrim(MeshBuilder& m, const Wall& wall, const FacadeSpec& f, float rise, int lod,bool old) {
    const auto& [frame,w] = wall;
    const auto h = facadeHeight(f);
    m.surface = f.a.trimSurface;
    m.block(frame,{{0,h-.19f},{w,h+.08f}},0,.19f);
    m.block(frame,{{0,f.groundHeight-.18f},{w,f.groundHeight}},0,.16f);
    if (!lod) {
        for (int i=0; i*.53f<h-.7f; ++i) {
            const float bottom = i*.53f, depth = i%2 ? .27f : .45f;
            for (float x : {0.f,w-depth})
                m.block(frame,{{x,bottom},{x+depth,bottom+.51f}},0,.083f,kFront|kLeft|kRight|kTop);
        }
    }
    if (rise < 1.83f) return;
    const float x = w*.5f, y = h+rise*.39f;
    if (old && (f.seed&2)) return roof::roundVent(m,frame,f,x,y,lod);
    m.block(frame,{{x-.57f,y-.53f},{x+.57f,y+.53f}},0,.087f);
    m.surface = iron;
    m.face(frame,{{x-.45f,y-.41f},{x+.45f,y+.41f}},.092f);
    if (!lod) for (int i=-3;i<=3;++i) {
        m.surface = f.doorSpec.frameSurface;
        m.block(frame,{{x-.45f,y+i*.109f},{x+.45f,y+i*.109f+.062f}},.09f,.127f);
    }
}

// Anchor the bracket lamp beside the doorway in its own bay.
inline void lantern(MeshBuilder& m, const Wall& wall, const FacadeSpec& f, int lod) {
    const auto& [frame,w] = wall;
    const auto bays = repeatAlong(w-2.f*f.corner,f.bay);
    const float x = f.corner + bays.step * (bays.count/2);
    m.surface = iron;
    m.block(frame,{{x-.045f,2.75f},{x+.045f,2.84f}},0,.91f);
    m.block(frame,{{x-.225f,2.67f},{x+.225f,2.76f}},.465f,.915f);
    m.block(frame,{{x-.18f,2.17f},{x+.18f,2.245f}},.51f,.87f);
    if (!lod) {
        m.block(frame,{{x-.093f,2.27f},{x+.093f,2.93f}},0,.126f);
        m.beam(frame.at(x-.025f,2.35f,.11f),frame.at(x-.025f,2.79f,.47f),frame.right*.05f,frame.up*.057f);
        for (float dx : {-.16f,.16f}) for (float dz : {.53f,.85f})
            m.block(frame,{{x+dx-.018f,2.245f},{x+dx+.018f,2.67f}},dz-.018f,dz+.018f);
    }
    const auto saved=m.windowId;
    m.windowId=kEntryLight;
    m.surface = {Material::Lamp,{1.f,.82f,.54f}};
    m.block(frame,{{x-.157f,2.245f},{x+.157f,2.67f}},.533f,.847f);
    m.windowId=saved;
}

inline void awnings(MeshBuilder& m, const Wall& wall, const FacadeSpec& f, int lod) {
    const auto& [frame,w] = wall;
    const auto bays = repeatAlong(w-2.f*f.corner,f.bay);
    for (int i=0; i<bays.count; ++i) {
        if (i == bays.count/2) continue;
        const float x = f.corner+bays.centre(i), y = f.ground.sill+f.ground.height+.26f;
        const auto half = std::min(bays.step*.46f,.5f*f.ground.width+.28f);
        const int strips = lod ? 1 : 11;
        for (int j=0; j<strips; ++j) {
            const float a = x-half+j*2*half/strips, b = x-half+(j+1)*2*half/strips;
            m.surface = {Material::TrimPaint,j%2 ? glm::vec3(.85f,.73f,.55f) : f.doorSpec.frameSurface.tint*1.35f};
            m.quad(frame.at(a,y,0),frame.at(a,y-.57f,1.08f),frame.at(b,y-.57f,1.08f),frame.at(b,y,0),
                   {0,0},{0,1.2f},{b-a,1.2f},{b-a,0});
            m.quad(frame.at(b,y,0),frame.at(b,y-.57f,1.08f),frame.at(a,y-.57f,1.08f),frame.at(a,y,0),
                   {0,0},{0,1.2f},{b-a,1.2f},{b-a,0});
            m.block(frame,{{a,y-.74f},{b,y-.57f}},1.063f,1.08f,kFront|kBack);
        }
        m.surface = iron;
        for (float dx : {-half,half})
            m.beam(frame.at(x+dx-.013f,y-.87f,.0f),frame.at(x+dx-.013f,y-.57f,1.08f),
                   frame.right*.026f,frame.up*.033f);
    }
}

inline void balcony(MeshBuilder& m, const Wall& wall, const FacadeSpec& f, int lod) {
    const auto& frame = wall.frame;
    const float h = f.groundHeight, w = wall.width;
    m.surface = f.a.trimSurface;
    m.block(frame,{{.23f,h-.17f},{w-.23f,h}},0,.82f);
    m.surface = iron;
    for (float y : {h+.08f,h+.94f})
        m.block(frame,{{.28f,y},{w-.28f,y+.062f}},.72f,.79f);
    const int count = int((w-.65f)/(lod ? .66f : .155f));
    for (int i = 0; i <= count; ++i) {
        const float x = std::lerp(.33f,w-.33f,float(i)/float(count));
        const float half = i%6 == 0 ? .032f : .016f;
        m.face(frame,{{x-half,h},{x+half,h+.96f}},.747f);
    }
    for (float x : {.32f,w-.32f})
        m.block(frame,{{x-.032f,h+.94f},{x+.032f,h+1.002f}},0,.72f);
}

inline void stoop(MeshBuilder& m, const Placement& p,int lod) {
    if (p.stone == StoneHouse::None || p.entry.count < 2) return;
    if (!p.rowFloors) return historic::rail(m,p,lod);
    const auto& a = p.entry;
    m.surface = iron;
    for (float side : {-1.f,1.f}) {
        const auto top = a.start+glm::vec3(side*.71f,p.base,.08f);
        const auto run = glm::vec3(0,-a.rise,.3f);
        for (int i=0; i<a.count; ++i)
            m.box(top+float(i)*run+glm::vec3(0,.405f,0),{.026f,.425f,.026f});
        const auto first = top + glm::vec3(0,.82f,0);
        m.beam(first,first+float(a.count-1)*run,{.061f,0,0},{0,.052f,0});
    }
}

inline float terraceRoof(MeshBuilder& m,const OfficeParams& p,const Wall& front,int lod) {
    const auto& f=p.facade;
    const auto& box=p.box;
    const auto& frame=front.frame;
    const float w=front.width, h=facadeHeight(f);
    const bool dark=p.stone==StoneHouse::Brownstone;
    const bool slate = !dark || p.seed%5 == 0;
    const float rise = slate ? std::min(3.5f,box.size().y*.305f) : p.parapet;
    if (slate) {
        const Surface roof{Material::Shingles,{.43f,.48f,.54f}};
        m.surface = roof;
        m.gableRoof(box.min,box.max,h,rise,true,0,&f.wall);
        if (lod < 2 && rise > 2.15f) {
            auto dormer = defaultWindow(WindowKind::Dormer);
            Frame at = frame;
            at.origin -= at.out * .54f;
            const auto slots = repeatAlong(w-2.f,4.2f);
            for (int i=0; i<slots.count; ++i)
                addDormer(m,at,1.f+slots.centre(i),h+.16f,3.3f,dormer,f.a.trimSurface,roof,
                          windowId(rng::hash(p.seed,i),Glass::Home),lod);
        }
    } else flatRoof(m,box,h,p.parapet,f.wall,lod);
    const float stack = h+rise+.65f;
    const auto chimney = glm::vec3(box.min.x+.56f,stack,box.centre().y);
    m.surface = {Material::Brick,{.67f,.46f,.38f}};
    m.box(chimney-glm::vec3(0,.72f,0),{.34f,.72f,.49f});
    if (lod == 2) return rise;
    m.surface = f.a.trimSurface;
    m.box(chimney,{.41f,.09f,.56f});
    for (float dz : {-.26f,.26f}) {
        m.surface = {Material::Brick,{.69f,.35f,.2f}};
        m.box(chimney+glm::vec3(0,.28f,dz),{.127f,.19f,.127f},kNoBottom);
        m.box(chimney+glm::vec3(0,.477f,dz),{.16f,.046f,.16f});
        m.surface = iron;
        m.box(chimney+glm::vec3(0,.525f,dz),{.102f,.004f,.102f},kTop);
    }
    return rise;
}

inline void draw(MeshBuilder& m, const OfficeParams& p, int lod) {
    const auto& f = p.facade;
    const auto& box = p.box;
    const auto walls = footprintWalls(box.min,box.max,0);
    const float h = facadeHeight(f);
    const bool dark = p.stone == StoneHouse::Brownstone;
    const auto start = m.size();
    if (p.historic && !lod) {
        auto street=f;
        street.a.sillTrim=street.b.sillTrim=street.top.sillTrim=street.ground.sillTrim=false;
        buildFacade(m,walls[0],street,0,lod);
    } else buildFacade(m,walls[0],f,0,lod);
    buildFacade(m,walls[2],f,2,std::max(lod,1));
    for (int face : {1,3}) {
        if (p.partyWalls & (1u << face)) {
            m.surface = f.wall;
            m.face(walls[face].frame,{{0,0},{walls[face].width,h}});
        } else {
            auto side = f;
            side.detailFloors = 2;
            buildFacade(m,walls[face],side,face,lod);
        }
    }
    const auto& front = walls[0];
    const auto& frame = front.frame;
    const float w = front.width;
    const float rise=p.historic ? roof::draw(m,p,front,lod) : terraceRoof(m,p,front,lod);
    if (lod>=2) return;
    historic::masonry(m.vertices(),start,p);
    m.surface = f.a.trimSurface;
    m.block(frame,{{0,h-.19f},{w,h+.08f}},0,.32f);
    if (!lod) {
        m.block(frame,{{0,h-.38f},{w,h-.19f}},0,.19f);
        const auto brackets = repeatAlong(w-.5f,.56f);
        for (int k=0;k<brackets.count;++k) {
            const float x = .25f+brackets.centre(k);
            m.block(frame,{{x-.074f,h-.48f},{x+.074f,h-.21f}},.02f,.25f);
        }
    }
    if (p.historic) {
        historic::piers(m,p,front,lod);
        historic::balconies(m,p,front,lod);
    } else if (!dark && p.seed%4) balcony(m,front,f,lod);
    else m.block(frame,{{0,f.groundHeight-.18f},{w,f.groundHeight}},0,.19f);
    lintels(m,front,f,lod,true,p.historic);
    for (int face : {1,3}) {
        if (p.partyWalls & (1u << face)) continue;
        endTrim(m,walls[face],f,rise,lod,p.historic);
        lintels(m,walls[face],f,lod,false,p.historic);
    }
    lantern(m,front,f,lod);
    if (p.historic && p.shops) historic::shop(m,p,front,lod);
    else if (p.seed%5 == 2) awnings(m,front,f,lod);
    if (p.historic) {
        if (!p.shops) historic::threshold(m,p,front,lod);
        historic::drain(m,front,f,lod);
        if (!lod) {
            historic::courtyard(m,walls[2],f);
            historic::lanternCap(m,front,f);
            const auto bays=repeatAlong(w-2.f*f.corner,f.bay);
            const float x=f.corner+bays.step*(bays.count/2);
            porchSpill(m.vertices(),start,frame.at(x,2.447f,.69f));
        }
    } else {
        m.surface=iron;
        m.block(frame,{{.16f,0},{.247f,h-.47f}},.01f,.118f);
    }
}

}
