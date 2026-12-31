#include "gen/police_station.hpp"

#include "gen/station_roof.hpp"
#include "gen/front_walk.hpp"
#include "gen/hillside.hpp"
#include "gen/port_access.hpp"
#include "gen/office_roof.hpp"

namespace gen::station {
namespace {
using Site=town::Precinct;
constexpr Surface blue{Material::TrimPaint,{.055f,.145f,.35f}};
constexpr Surface pale{Material::Concrete,{.774f,.787f,.765f}};
constexpr Surface white{Material::TrimPaint,{.926f,.956f,.97f}};

Footprint stair(Footprint box) {
    const auto lo=box.min+glm::vec2{.87f,1.86f};
    return {lo,lo+glm::vec2{2.94f,4.59f}};
}

glm::vec3 antenna(Footprint box,float height) {
    return {box.centre().x,height,box.min.y+2.55f};
}

float deckHeight(std::uint64_t seed) {
    return 84.f+float(rng::hash(seed,0xF47)%58);
}

void tower(MeshBuilder& m,glm::vec3 base,std::uint64_t seed,int lod) {
    using namespace facility;
    const auto deck=deckHeight(seed);
    const int n=lod==2 ? 8 : lod==1 ? 12 : 24;
    const auto lift=[&](float dy) { return base+glm::vec3(0,dy,0); };
    const auto ring=[&](Surface s,float y,float r,float h) {
        m.surface=s;
        m.cylinder(lift(y),r,h,n);
    };
    const auto accent=seed%2 ? red : blue;
    ring(pale,0,1.52f,deck);
    ring(iron,deck-.46f,3.8f,1.1f);
    ring(pale,deck+.48f,4.15f,1.38f);
    ring({Material::Glass,{.214f,.327f,.371f}},deck+1.79f,4.06f,3.55f);
    ring(accent,deck+5.25f,4.25f,1.04f);
    ring(iron,deck+6.21f,3.52f,1.63f);
    ring(pale,deck+7.61f,1.83f,10.45f);
    ring(white,deck+14.45f,2.52f,.47f);
    for (int i=0;i<8;++i)
        ring(i%2 ? red : white,deck+18.f+i*4.8f,.81f-.078f*i,4.8f);
    ring(beacon,deck+56.4f,.42f,.58f);
    if (lod>=2) return;
    for (int i=0;i<8;++i) {
        const float h=deck+7.75f+i*1.25f;
        ring(i%2 ? zinc : pale,h,2.17f,.36f);
    }
    for (int i=0;i<n;++i) {
        const float a=6.2831853f*i/n;
        const glm::vec3 d(std::cos(a),0,std::sin(a));
        m.surface=iron;
        m.box(lift(deck+3.55f)+d*4.046f,{.072f,1.77f,.072f});
        if (i%3) continue;
        m.surface=beacon;
        m.box(lift(deck+6.383f)+d*4.02f,{.132f,.108f,.132f});
        m.surface=zinc;
        m.cylinder(base+d*1.5f,.116f,deck-.38f,6);
    }
    for (int i=0;i<4;++i) {
        ring(zinc,deck-3.f-i*1.37f,2.36f,.25f);
        ring(accent,deck-3.23f-i*1.37f,2.29f,.22f);
    }
}

void pad(MeshBuilder& m,glm::vec2 offset,float h,int lod) {
    const Frame f{{offset.x,h,offset.y},{1,0,0},{0,0,-1},{0,1,0}};
    const int n=lod==0 ? 48 : lod==1 ? 24 : 12;
    m.surface={Material::Asphalt,{.342f,.403f,.417f}};
    m.cylinder(f.origin,5.21f,Site::padHeight,n);
    const auto radial=[n](int i) {
        const float a=6.2831853f*i/n;
        return glm::vec2(std::cos(a),std::sin(a));
    };
    constexpr float paint=Site::padHeight+.016f;
    if (lod<2) for (int i=0;i<n;++i) {
        const auto a=radial(i),b=radial(i+1);
        m.surface=facility::gold;
        m.polygon(f,{a*4.72f,a*4.93f,b*4.93f,b*4.72f},paint);
        if (lod || i%4) continue;
        m.surface={Material::Lamp,{.035f,1.35f,.48f}};
        m.box(f.at(a.x*5.f,a.y*5.f,.072f),{.08f,.044f,.08f});
    }
    m.surface=white;
    for (float x:{-1.34f,1.34f}) m.face(f,{{x-.3f,-2.f},{x+.3f,2.f}},paint);
    m.face(f,{{-1.04f,-.27f},{1.04f,.27f}},paint);
}

void badge(MeshBuilder& m,const Frame& f,float x,float y,float z,float r) {
    const auto shield=[&](Surface material,float size,float depth) {
        m.surface=material;
        std::vector<glm::vec2> points{{0,-1},{.69f,-.37f},{.88f,.72f},{0,1},{-.88f,.72f},{-.69f,-.37f}};
        for (auto& v:points) v=glm::vec2(x,y)+v*size;
        m.polygon(f,points,depth);
    };
    shield(facility::gold,r,z);
    shield(blue,r*.81f,z+.011f);
    m.surface=white;
    for (float side:{-1.f,1.f}) for (float dy:{.16f,-.19f}) {
        const auto at=f.at(x+.225f*side*r,y+dy*r,z+.025f);
        m.quad(at,(f.right*.225f-f.up*(side*.158f))*r,f.up*(.08f*r));
    }
}
}

Placement reserve(const town::Plan& plan,const Site& site,const town::PlotRef& plot,glm::dvec2 origin) {
    Placement p;
    p.facility=site.headquarters ? Facility::Headquarters : Facility::PoliceOffice;
    p.seed=site.seed;
    p.plot=plot.index;
    p.forward=glm::vec2(site.front);
    p.base=float(site.base);
    p.footing=site.footing;
    p.centre=glm::vec2(site.centre-origin-site.right()*double(Site::laneWidth*.5f));
    p.footprint=p.lot={-site.half,site.half};
    fitEntrance(plan.island(),origin,p,float(plot.plot->size.y*.5));
    planWalk(p,*plot.plot,origin);
    p.carport=site.underground ? Carport::Underground : Carport::Street;
    carport::connect(p);
    return p;
}

BuildingParams model(const Placement& placement) {
    BuildingParams b;
    auto& p=b.office;
    p.box=placement.footprint;
    p.facility=placement.facility;
    p.seed=placement.seed;
    const bool large=p.facility==Facility::Headquarters;
    p.style=OfficeStyle::Punched;
    p.parapet=large ? .9f : .65f;
    auto& f=p.facade;
    f.seed=p.seed;
    f.floors=large ? 5 : 2;
    f.groundHeight=Site::groundHeight;
    f.floorHeight=Site::storey;
    f.corner=.58f;
    const auto span=p.box.size().x-2.f*f.corner;
    f.bay=span/(large ? 9.f : 3.f);
    f.wall=large ? pale : Surface{Material::Brick,{.674f,.411f,.327f}};
    f.groundWall={Material::Concrete,{.55f,.579f,.593f}};
    f.door=true;
    f.doorSpec=defaultDoor();
    f.doorSpec.width=1.81f;
    f.doorSpec.frameSurface=blue;
    f.a=defaultWindow(WindowKind::Casement);
    f.a.height=1.97f;
    f.a.width=f.bay-.57f;
    f.a.sill=.82f;
    f.a.glass=Glass::Office;
    f.a.frameSurface=facility::navy;
    f.b=f.ground=f.a;
    return b;
}

void draw(MeshBuilder& m,const OfficeParams& p,int lod) {
    const auto h=facadeHeight(p.facade);
    const bool large=p.facility==Facility::Headquarters;
    const float w=p.box.max.x,d=p.box.max.y;
    facadeAround(m,p.box,p.facade,0,lod);
    const auto access=stair(p.box);
    // A parked patrol keeps its world altitude as cells change detail.
    // Keep the deck below the parapet even on the skyline model.
    const int roofDetail=large ? std::min(lod,1) : lod;
    flatRoof(m,p.box,h,p.parapet,pale,roofDetail,large && lod<2 ? &access : nullptr);
    const auto roof=h+(roofDetail>=2 ? p.parapet : 0.f);
    if (large) {
        if (lod<2) drawEntry(m,access,h,true,lod);
        tower(m,antenna(p.box,roof),p.seed,lod);
        for (int i=0;i<2;++i) pad(m,Site::padOffset(i,d),roof,lod);
    } else facility::aerial(m,{-w+1.1f,roof,-d+1.1f},lod);
    m.surface=blue;
    m.trimBand(p.box.min,p.box.max,3.72f,4.27f,.071f);
    m.trimBand(p.box.min,p.box.max,h-.432f,h+.071f,.17f);
    const Frame f{{0,0,d}};
    m.surface=facility::navy;
    m.block(f,{{-2.67f,2.74f},{2.67f,2.92f}},-.02f,1.95f);
    m.surface=blue;
    m.block(f,{{-2.68f,2.9f},{2.68f,3.83f}},1.83f,1.98f,kAllFaces);
    if (lod>=2) return;
    m.surface=facility::lamp;
    lettering::text(m,f,.37f,3.38f,1.992f,"POLICE",.613f,false);
    badge(m,f,-1.62f,3.37f,2.f,.406f);
    if (large) {
        for (float side:{-1.f,1.f}) {
            m.surface=blue;
            m.block(f,{{side*(w-.61f)-.415f,0},{side*(w-.61f)+.415f,h}},.021f,.34f);
        }
        m.surface=facility::navy;
        m.block(f,{{-4.1f,h-1.47f},{4.1f,h+.35f}},.088f,.474f);
        m.surface=white;
        lettering::text(m,f,.51f,h-.56f,.486f,"POLICE",1.14f,false);
        badge(m,f,-2.62f,h-.56f,.485f,.796f);
    }
    if (lod) return;
    for (float side:{-1.f,1.f}) {
        facility::sconce(m,f,side*1.22f,1.96f);
        m.surface=facility::zinc;
        m.beam(f.at(2.4f*side,2.95f,1.64f),f.at(2.4f*side,3.674f,.03f),{.033f,0,0},{0,.046f,0});
        m.surface=facility::lamp;
        m.quad(f.at(side*1.52f,2.728f,.94f),{.76f,0,0},{0,0,.076f});
    }
}

void interiorSigns(MeshBuilder& m,const InteriorPlan& plan,int level) {
    const Reception counter(plan);
    const bool large=plan.facility==Facility::Headquarters;
    const auto& floor=plan.floors[level];
    if (!level) {
        const Frame desk{{counter.x*counter.side,plan.door.y,counter.z}};
        const float h=std::min(counter.span*.179f,.299f);
        badge(m,desk,-2.61f*h,.56f,.44f,h*1.04f);
        m.surface=white;
        lettering::text(m,desk,h*.791f,.56f,.439f,"POLICE",h,false);
        const Frame back{{desk.origin.x,desk.origin.y,counter.z-2.07f}};
        if (large) {
            badge(m,back,0,2.646f,.117f,.462f);
            m.surface=facility::lamp;
            lettering::text(m,back,0,1.816f,.135f,"PUBLIC ENQUIRIES",.275f,false);
        } else {
            m.surface=facility::lamp;
            lettering::text(m,back,0,1.89f,.139f,"DISTRICT OFFICE",.175f,false);
        }
    }
    if (large && plan.shaft) {
        const Frame f{{0,level ? floor.base : plan.door.y,plan.shaft->max.y}};
        constexpr std::string_view names[]{"RECEPTION","DISPATCH","BRIEFING","RECORDS","AIR UNIT"};
        m.surface=facility::navy;
        m.block(f,{{-1.18f,2.582f},{1.18f,2.962f}},.074f,.209f);
        m.surface=white;
        lettering::text(m,f,0,2.775f,.223f,names[level],.198f,false);
    }
}

void core(InteriorPlan& p) {
    if (p.facility==Facility::PoliceOffice) return planInteriorCore(p);
    const auto box=p.floors.front().bounds;
    p.stairs=stair(box);
    p.switchback=p.enclosed=true;
    p.roofParapet=.9f;
    const auto c=glm::vec2(0,box.min.y+2.55f);
    p.shaft=Footprint{c-glm::vec2(1.23f,1.25f),c+glm::vec2(1.23f,1.25f)};
}

std::vector<LocalBox> roofFixtures(Footprint box,float height,std::uint64_t seed) {
    auto base=antenna(box,height);
    const auto deck=deckHeight(seed);
    const auto part=[&](float y,float h,float r) {
        return LocalBox{base+glm::vec3(-r,y,-r),base+glm::vec3(r,h,r)};
    };
    return {part(0,deck-.45f,1.45f),part(deck-.45f,deck+7.84f,4.03f),
            part(deck+7.84f,deck+18.f,1.84f),part(deck+18.f,deck+56.9f,.56f)};
}

}
