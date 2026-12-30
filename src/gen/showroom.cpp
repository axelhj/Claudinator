#include "gen/showroom.hpp"
#include "gen/showroom_detail.hpp"
#include "gen/shapes.hpp"

#include <cmath>

namespace gen {
namespace {

using dealer::Shop;
using dealer::graphite;
using dealer::light;
constexpr Surface shell{Material::Concrete,{.86f,.855f,.81f}};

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
    const auto trim=dealer::accent(p.showroom);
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
        if (lod<2) {
            m.surface=light;
            m.box({pane ? 1.858f : -1.858f,2.095f,c.z+.03f},{.021f,2.094f,.027f});
        }
        if (!lod) {
            // The etched visibility marks disappear with their pane.
            m.surface=dealer::silver;
            for (int i=-11;i<=11;++i)
                m.box({c.x+.296f*i,1.053f,c.z},{.073f,.024f,.018f},kFront|kBack);
        }
    }
    m.surface=trim;
    m.box({0,5.57f,z+.15f},{w,.06f,.09f});
    m.box({0,4.29f,z+.28f},{w+.07f,.093f,.54f});
    if (lod>=2) return;
    sign(m,p.showroom,z+.21f);
    dealer::fascia(m,p,lod);
    m.surface=graphite;
    m.box({0,2.1f,b+.29f},{w-.24f,2.1f,.048f});
    m.surface=trim;
    m.box({0,2.2f,b+.349f},{w-.25f,.19f,.013f});
    for (float side:{-1.f,1.f}) m.box({side*(w-.24f),2.2f,b+6.f},{.02f,.19f,5.72f});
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
    dealer::room(m,p,lod);
}

void displayVehicles(std::vector<Plant>& cars,const Placement& p) {
    if (p.showroom==Shop::None) return;
    const auto inventory=dealer::lineUp(p.showroom);
    for (std::size_t n=0;n<inventory.size();++n) {
        const auto at=p.centre+p.forward*(p.footprint.max.y-dealer::setback)+p.walk.right()*dealer::centres[n];
        const auto& item=inventory[n];
        cars.push_back({item.model,{at.x,p.base+.015f,at.y},std::atan2(p.forward.x,p.forward.y),1.f,item.paint});
    }
}

}
