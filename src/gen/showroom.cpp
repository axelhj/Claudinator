#include "gen/showroom.hpp"
#include "gen/car.hpp"
#include "gen/shapes.hpp"

#include <cmath>

namespace gen {
namespace {

using Shop=town::Showroom;
constexpr Surface graphite{Material::TrimPaint,{.049f,.059f,.073f}};
constexpr Surface shell{Material::Concrete,{.86f,.855f,.81f}};
constexpr Surface light{Material::Lamp,{1.14f,1.08f,.96f}};

Surface accent(Shop kind) {
    if (kind==Shop::Motorcycles) return {Material::TrimPaint,{1.f,.31f,.014f}};
    if (kind==Shop::Performance) return {Material::TrimPaint,{.82f,.022f,.016f}};
    if (kind==Shop::Classics) return {Material::TrimPaint,{.05f,.39f,.26f}};
    return {Material::TrimPaint,{.036f,.45f,.79f}};
}

// Raised monoline letters above the open central entrance.
void sign(MeshBuilder& m,Shop kind,float z) {
    const std::string_view word=kind==Shop::Motorcycles ? "MOTO" : kind==Shop::Performance ? "SPORT" :
                                kind==Shop::Classics ? "CLASSIC" : "AUTO";
    float x=-.5f*(.92f*float(word.size())-.32f);
    const auto stroke=[&](std::string_view path) {
        const auto at=[&](int i) { return glm::vec3(x+.3f*(i%3),5.24f-.36f*(i/3),z); };
        for (std::size_t i=1;i<path.size();++i)
            rod(m.vertices(),at(path[i-1]-'0'),at(path[i]-'0'),.091f,light);
    };
    for (char c:word) {
        switch(c) {
            case 'A': stroke("6028"); stroke("35"); break;
            case 'C': stroke("2068"); break;
            case 'I': stroke("17"); break;
            case 'L': stroke("068"); break;
            case 'M': stroke("60428"); break;
            case 'O': stroke("02860"); break;
            case 'P': stroke("60253"); break;
            case 'R': stroke("60253"); stroke("48"); break;
            case 'S': stroke("203586"); break;
            case 'T': stroke("02"); stroke("17"); break;
            case 'U': stroke("0682"); break;
        }
        x+=.92f;
    }
}

}

Placement showroom(const town::ShowroomSite& site,const town::PlotRef& ref,glm::dvec2 origin) {
    Placement p;
    const auto& plot=*ref.plot;
    p.showroom=site.kind;
    p.plot=ref.index;
    p.seed=rng::hash(plot.seed,0x5107,site.cell().x,site.cell().z);
    p.base=site.base;
    p.footing=site.footing;
    p.apron=site.apron;
    p.centre=glm::vec2(plot.centre-origin);
    p.forward=glm::vec2(plot.front);
    const auto half=glm::vec2(plot.size)*.5f;
    p.lot={-half,half};
    const float z=half.y-4.f;
    p.footprint={{-kShowHalf,z-kShowDepth},{kShowHalf,z}};
    p.entry.start={0,0,z};
    p.walk={p.forward,{0,z},{0,half.y+.5f},kShowHalf,kShowHalf,plot.verge-.42f,true};
    return p;
}

// The slab, back, returns and roof are permanent. Keep the two panes last
// so their individual physics bodies can be removed without closing the room.
std::vector<LocalBox> showroomBoxes(const Placement& p) {
    const float w=kShowHalf,h=kShowHeight,z=p.footprint.max.y,b=p.footprint.min.y;
    std::vector<LocalBox> parts{
        {{-w,p.footing-p.base,b},{w,0,z}},
        {{-w,0,b},{w,h,b+.24f}},
        {{-w,0,b+.24f},{-w+.23f,h,z}},
        {{w-.23f,0,b+.24f},{w,h,z}},
        {{-w,h,b},{w,h+.31f,z}},
        {{-w,h+.31f,z-.39f},{w,h+1.39f,z+.14f}},
        {{-2.25f,0,b+1.98f},{2.25f,1.02f,b+2.72f}}
    };
    for (int i:{0,1}) {
        const auto centre=paneCentre(p,i);
        const glm::vec3 half(kPaneHalf,h*.5f,.04f);
        parts.push_back({centre-half,centre+half});
    }
    return parts;
}

bool missingPane(const fire::Cell* damage,const Placement& p,int pane) {
    if (!damage) return false;
    if (damage->showroomGlass&(1u<<pane)) return true;
    const auto* burn=damage->find(p.seed);
    if (!burn) return false;
    const auto* area=burn->area(paneCentre(p,pane));
    return area && area->stage>=fire::Stage::Vented;
}

void showroomRamp(MeshBuilder& m,const Placement& p) {
    const float w=kShowHalf,z=p.footprint.max.y,end=p.walk.gate.y;
    const float drop=p.apron-p.base;
    m.surface=shell;
    m.quad({-w,0,z},{-w,drop,end},{w,drop,end},{w,0,z},{0,0},{0,4.5f},{2*w,4.5f},{2*w,0});
}

void drawShowroom(MeshBuilder& m,const Placement& p,int lod,const fire::Cell* damage) {
    const auto parts=showroomBoxes(p);
    const float z=p.footprint.max.y,b=p.footprint.min.y,w=kShowHalf;
    const auto trim=accent(p.showroom);
    m.windowId=0;
    for (std::size_t i=0;i<parts.size()-2;++i) {
        const auto& box=parts[i];
        const auto centre=(box.min+box.max)*.5f,half=(box.max-box.min)*.5f;
        m.surface=i==5 ? graphite : shell;
        m.box(centre,half,i ? kAllFaces : kAllFaces & ~kTop);
        if (!i) {
            m.surface={Material::FloorTile,{.58f,.61f,.64f}};
            m.box(centre,half,kTop);
        }
    }
    for (int pane:{0,1}) {
        if (missingPane(damage,p,pane)) continue;
        const auto c=paneCentre(p,pane);
        m.surface={Material::CarGlass,{.59f,.75f,.8f}};
        m.windowId=0x58000000u;
        m.box(c,{kPaneHalf,c.y,.008f},kFront|kBack);
        m.windowId=0;
        m.surface=graphite;
        for (float end:{-1.f,1.f}) m.box(c+glm::vec3(end*kPaneHalf,0,0),{.042f,c.y,.066f});
        if (!lod) {
            m.surface=shell;
            for (float h:{1.01f,1.09f}) m.box({c.x,h,c.z},{kPaneHalf,.012f,.011f},kFront|kBack);
        }
    }
    m.surface=trim;
    m.box({0,5.57f,z+.15f},{w,.06f,.09f});
    m.box({0,4.29f,z+.28f},{w+.07f,.093f,.54f});
    if (lod>=2) return;
    sign(m,p.showroom,z+.21f);
    m.surface=graphite;
    m.box({0,2.1f,b+.29f},{w-.24f,2.1f,.048f});
    m.surface=trim;
    m.box({0,2.2f,b+.349f},{w-.25f,.19f,.013f});
    for (float side:{-1.f,1.f}) {
        m.box({side*(w-.24f),2.2f,b+6.f},{.02f,.19f,5.72f});
        m.surface=light;
        m.box({side*1.81f,2.09f,z},{.024f,2.09f,.022f});
        m.surface=trim;
    }
    // Suspended light strips and a two-tone reception counter.
    for (int i=-2;i<=2;++i) {
        m.surface=graphite;
        m.box({i*4.05f,4.13f,b+6.1f},{.16f,.072f,5.5f});
        m.surface=light;
        m.box({i*4.05f,4.05f,b+6.1f},{.115f,.012f,5.42f});
    }
    m.surface=graphite;
    m.box({0,1.05f,b+2.35f},{2.34f,.038f,.44f});
    m.surface=trim;
    m.box({0,.86f,b+2.73f},{2.24f,.07f,.02f});
    if (lod) return;
    for (float x:{-1.3f,1.3f}) {
        m.surface=graphite;
        m.box({x,1.21f,b+2.32f},{.042f,.13f,.043f});
        m.box({x,1.37f,b+2.32f},{.31f,.18f,.024f});
    }
    for (float x:{-6.38f,-2.36f,2.36f,6.38f}) {
        m.surface=graphite;
        m.box({x,.007f,z-4.9f},{1.63f,.007f,2.93f});
        m.surface=trim;
        m.box({x,.016f,z-2.04f},{1.625f,.003f,.035f},kTop);
    }
}

void displayVehicles(std::vector<Plant>& cars,const Placement& p) {
    using M=Model;
    constexpr glm::vec3 cream{.87f,.78f,.56f},green{.019f,.164f,.088f},navy{.025f,.075f,.22f};
    const auto add=[&](float x,M model,glm::vec3 paint) {
        const auto at=p.centre+p.forward*(p.footprint.max.y-4.9f)+p.walk.right()*x;
        cars.push_back({model,{at.x,p.base+.015f,at.y},std::atan2(p.forward.x,p.forward.y),1.f,paint});
    };
    switch(p.showroom) {
        case Shop::Motorcycles:
            add(-6.38f,M::CruiserBike,navy); add(-2.36f,M::SuperBike,kScarlet);
            add(2.36f,M::CafeBike,kCrimson); add(6.38f,M::CafeBike,cream);
            break;
        case Shop::Performance:
            add(-6.38f,M::Coupe,navy); add(-2.36f,M::Saetta,kScarlet);
            add(2.36f,M::CoupeShort,cream); add(6.38f,M::SaettaSport,{.98f,.48f,.012f});
            break;
        case Shop::Classics:
            add(-6.38f,M::Roadster,cream); add(-2.36f,M::Roadster,green);
            add(2.36f,M::Roadster,kCrimson); add(6.38f,M::Roadster,navy);
            break;
        case Shop::Combined:
            add(-6.38f,M::Roadster,green); add(-2.36f,M::SuperBike,kScarlet);
            add(2.36f,M::Saetta,{.98f,.48f,.012f}); add(6.38f,M::CoupeShort,navy);
            break;
        case Shop::None: break;
    }
}

}
