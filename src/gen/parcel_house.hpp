#pragma once

#include "gen/parcel_geometry.hpp"
#include "gen/office_roof.hpp"

namespace gen::parcel {

// The two long oblique edges of a wedge meet at its tip. Shrinking just
// the bounding box at the front would push those sides over the lot line.
// Scale about a point in the back fifth, inside every supported outline.
inline Footprint housePad(Footprint lot) {
    const auto size=lot.size();
    return size.y>1.12f
        ? Footprint{{lot.min.x+size.x*.56f/size.y,lot.min.y+.22f},
                    {lot.max.x-size.x*.56f/size.y,lot.max.y-.9f}}
        : lot;
}

inline void shopHouse(OfficeParams& p,Footprint lot,town::Outline outline) {
    p.outline=outline;
    p.box=housePad(lot);
    const auto front=walls(p.box,outline,0)[0];
    auto& f=p.facade;
    // One doorway on the street axis even on the narrow end of a
    // trapezoid. A two-pane door would shift the accessible leaf.
    f.door=true;
    f.groundOwn=true;
    f.ground=defaultWindow(WindowKind::Storefront);
    f.corner=outline.shape==town::Profile::Triangle ? .94f : .755f;
    const float span=front.width-2.f*f.corner;
    int bays=3;
    while (span/bays-.6f-2.f*f.doorSpec.frame>2.36f) bays+=2;
    f.bay=span/bays;
    f.detailFloors=std::min(f.floors,5);
    f.a.glass=f.b.glass=f.top.glass=Glass::Home;
    p.shops=true;
    p.parapet=1.12f;
    if (f.floors<=3) {
        // Timber shutters and limewash match the low market streets.
        const auto key=rng::hash(p.seed,0xA97C);
        constexpr glm::vec3 plaster[]={{.862f,.824f,.676f},{.79f,.895f,.812f},
            {.953f,.721f,.448f},{.917f,.848f,.69f},{.739f,.855f,.892f}};
        f.wall={Material::TrimPaint,plaster[key%5]};
        f.a.shutters=f.b.shutters=true;
        f.groundWall={Material::Concrete,f.wall.tint*.819f};
        if (!accessibleRoof(p)) p.parapet=.47f;
    }
    // Avenue flats keep their full-height French doors and balconies.
    if (outline.curved() && f.floors>3 && !f.frenchBalconies) {
        // Keep the street shop and the service returns in the same brick.
        // Buff stone surrounds and painted sash frames vary by address.
        const auto key=rng::hash(p.seed,0xF625);
        constexpr glm::vec3 brick[]={{.862f,.544f,.395f},{.638f,.421f,.416f},{.743f,.419f,.355f},
            {.810f,.867f,.799f},{.847f,.916f,1.15f},{.946f,.909f,.638f}};
        constexpr glm::vec3 paint[]={{.867f,.82f,.722f},{.149f,.284f,.243f},
            {.132f,.214f,.27f},{.872f,.876f,.847f}};
        const int offset=outline.shape==town::Profile::StreetWing ? 3 : 0;
        f.wall={Material::Brick,brick[offset+key%3]};
        f.a=f.b=defaultWindow(WindowKind::Casement);
        f.a.frameSurface=f.b.frameSurface={Material::TrimPaint,paint[(key/5)%4]};
        f.a.sillTrim=f.b.sillTrim=f.b.lintel=true;
        f.a.cols=f.b.cols=2;
        f.a.rows=f.b.rows=3;
        f.a.height=1.88f;
        f.b.height=1.71f;
        f.top=f.b;
        f.a.glass=f.b.glass=f.top.glass=Glass::Home;
    }
    p.hvac=0;
    p.waterTank=false;
}

inline void roof(MeshBuilder& m,const OfficeParams& p,float h,int lod) {
    const auto r=p.outline.ring(p.box.min,p.box.max);
    const float top=h+p.parapet;
    m.windowId=0;
    if (!accessibleRoof(p)) {
        // Hip roof follows the real eaves, including the cut back fifth
        // side. Its high point lies above the usable centre of the plan.
        m.surface=p.facade.wall;
        for (const auto& w:walls(p.box,p.outline,h))
            m.face(w.frame,{{0,0},{w.width,p.parapet}});
        const auto c=core(p.box,p.outline).centre();
        const auto peak=at(c,top+std::min(2.94f,p.box.size().x*.194f));
        const auto key=rng::hash(p.seed,0x015E);
        const bool market=p.facade.floors<=3;
        const auto lip=inset(r,market ? -.338f : -.194f);
        constexpr glm::vec3 metal[]={{.368f,.478f,.446f},{.684f,.374f,.243f},
                                    {.365f,.478f,.584f},{.673f,.52f,.35f}};
        const auto roof=market && key%3 ? Surface{Material::CorrugatedSteel,metal[key%4]} :
                                         Surface{Material::Shingles,{1.27f,.432f,.253f}};
        for (int i=0;i<r.count;++i) {
            const auto a=at(lip[i],top),b=at(lip.next(i),top);
            const auto e=glm::normalize(b-a);
            const float x=glm::dot(peak-a,e),y=glm::length(peak-a-e*x);
            m.surface=roof;
            m.tri(a,b,peak,{0,0},{glm::length(b-a),0},{x,y});
            if (!lod) {
                const auto slope=glm::normalize(peak-a);
                const auto side=glm::normalize(glm::cross(glm::vec3(0,1,0),slope));
                m.beam(a,peak,side*.063f,glm::cross(slope,side)*.047f);
                if (market) {
                    const auto inside=glm::cross(glm::vec3(0,1,0),e);
                    m.surface={Material::TrimPaint,{.37f,.263f,.157f}};
                    const int bays=std::max(2,int(glm::length(b-a)/1.62f));
                    for (int j=1;j<bays;++j) {
                        const auto end=glm::mix(a,b,float(j)/bays)-glm::vec3(0,.177f,0);
                        m.beam(end+inside*.025f,end+inside*.391f,e*.073f,{0,.063f,0});
                    }
                }
            }
        }
        m.surface={Material::Concrete,p.facade.wall.tint*.72f};
        if (lod<2) belt(m,lip,inset(r,.06f),top-.125f,top);
        return;
    }
    const auto key=rng::hash(p.seed,0x7329);
    const bool warm=p.facade.frenchBalconies;
    const auto finish=warm ? Surface{Material::FloorTile,{.894f,.698f,.543f}} :
        Surface{Material::Concrete,glm::vec3(.409f,.414f,.436f)+.058f*float(key%5)};
    if (lod>=2) {
        m.surface=p.facade.wall;
        for (const auto& w:walls(p.box,p.outline,h)) m.face(w.frame,{{0,0},{w.width,p.parapet}});
        m.surface=finish;
        cap(m,r,r.count,top);
        return;
    }
    const auto inner=inset(r,.247f);
    m.surface=finish;
    cap(m,inner,inner.count,h);
    m.surface=p.facade.wall;
    belt(m,r,inner,h,top);
    m.surface={Material::Concrete,{.837f,.804f,.734f}};
    belt(m,inset(r,-.051f),inset(r,.299f),top,top+.081f);
    if (lod) return;
    m.surface={Material::Aluminum,{.227f,.246f,.259f}};
    belt(m,inset(r,.21f),inset(r,.333f),h-.021f,h+.043f);
}

} // namespace gen::parcel
