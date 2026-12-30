#pragma once

#include "gen/showroom_panel.hpp"
#include "gen/car.hpp"

namespace gen::dealer {

struct Display {
    Model model;
    glm::vec3 paint;
    std::string_view plate;
};
constexpr std::array<float,4> centres{-6.38f,-2.36f,2.36f,6.38f};
constexpr float setback=4.9f;
constexpr glm::vec3 cream{.87f,.78f,.56f},green{.019f,.164f,.088f},navy{.025f,.075f,.22f};
constexpr glm::vec3 gold{.98f,.48f,.012f};

// A single stock list drives the parked vehicles, platform sizes, paint
// samples and plaques. The two cafe bikes have different engine tunes.
inline std::array<Display,4> lineUp(Shop shop) {
    using M=Model;
    switch (shop) {
        case Shop::Motorcycles:
            return {{{M::CruiserBike,navy,"CRUISER"},{M::SuperBike,kScarlet,"SUPERSPORT"},
                     {M::CafeBike,kCrimson,"CAFE SPORT"},{M::CafeBike,cream,"CAFE"}}};
        case Shop::Performance:
            return {{{M::Coupe,navy,"COUPE"},{M::Saetta,kScarlet,"SAETTA"},
                     {M::CoupeShort,cream,"COUPE S"},{M::SaettaSport,gold,"SAETTA SPORT"}}};
        case Shop::Classics:
            return {{{M::Roadster,cream,"ROADSTER"},{M::Roadster,green,"ROADSTER"},
                     {M::Roadster,kCrimson,"ROADSTER"},{M::Roadster,navy,"ROADSTER"}}};
        case Shop::Combined:
            return {{{M::Roadster,green,"ROADSTER"},{M::SuperBike,kScarlet,"SUPERSPORT"},
                     {M::Saetta,gold,"SAETTA"},{M::CoupeShort,navy,"COUPE S"}}};
        case Shop::None: return {};
    }
    return {};
}

inline void platform(MeshBuilder& m,const Frame& f,const Display& item,Surface trim) {
    const bool bike=isBike(item.model);
    const float x=bike ? 1.137f : 1.631f,y=bike ? 2.094f : 2.927f;
    m.surface=graphite;
    m.block(f,{{-x,-y},{x,y}},0,.014f,kNoBack);
    m.surface=trim;
    m.face(f,{{-x,-y},{x,.092f-y}},.022f);
    for (float side:{-1.f,1.f}) {
        const float u=side*(x-.059f);
        m.surface=slate;
        m.face(f,{{u-.042f,-y+.169f},{u+.042f,y-.124f}},.023f);
        m.surface=light;
        for (float end:{-1.f,1.f}) {
            const float v=end*(y-.477f);
            m.face(f,{{u-.029f,v-.291f},{u+.029f,v+.291f}},.032f);
        }
    }
    // A flush plaque is readable when entering from the street and low
    // enough to leave the full run out to both breakaway windows clear.
    m.surface=slate;
    m.face(f,{{-.938f,.149f-y},{.938f,.474f-y}},.023f);
    m.surface=enamel;
    lettering::text(m,f,0,.316f-y,.032f,item.plate,.187f,false);
}

inline void options(MeshBuilder& m,const Frame& f,Shop shop,bool paint,int lod) {
    m.surface=slate;
    m.block(f,{{-2.804f,.413f},{2.804f,3.682f}},.024f,.086f);
    m.surface=graphite;
    m.face(f,{{-2.787f,2.763f},{2.787f,3.63f}},.094f);
    m.surface=light;
    m.block(f,{{-2.786f,2.695f},{2.786f,2.754f}},.076f,.16f);
    lettering::text(m,f,0,3.207f,.109f,paint ? "FINISHES" : "WHEELS",.407f,false);
    if (!paint) {
        for (int i=0;i<3;++i)
            wheel(m,f,(i-1)*1.782f,1.598f,.096f,.799f,
                  i==0 ? Shop::Performance : i==1 ? Shop::Classics : Shop::Motorcycles,lod>0);
        return;
    }
    const auto inventory=lineUp(shop);
    for (int i=0;i<4;++i) {
        const float x=(i-1.5f)*1.302f;
        m.surface={Material::TrimPaint,inventory[i].paint};
        m.block(f,{{x-.556f,.817f},{x+.556f,2.397f}},.08f,.142f);
        if (lod) continue;
        m.surface=silver;
        m.polygon(f,{{x-.537f,1.995f},{x-.537f,1.694f},{x+.535f,2.115f},{x+.535f,2.355f}},.153f);
        m.surface=enamel;
        m.face(f,{{x-.556f,.867f},{x+.556f,.962f}},.153f);
        const char number[]{'0',char('1'+i)};
        lettering::text(m,f,x,.648f,.102f,{number,2},.163f,false);
    }
}

inline void desk(MeshBuilder& m,const Frame& f,Shop shop) {
    const auto trim=accent(shop);
    m.surface=graphite;
    m.block(f,{{-2.257f,.031f},{2.257f,.794f}},-.051f,.029f);
    for (int i=-11;i<=11;++i) {
        const float x=i*.186f;
        m.surface=shop==Shop::Classics ? brass : slate;
        m.block(f,{{x-.028f,.056f},{x+.028f,.781f}},.018f,.053f,kFront|kLeft|kRight);
    }
    m.surface=trim;
    m.block(f,{{-.856f,.108f},{.856f,.744f}},.05f,.073f);
    m.surface=graphite;
    m.face(f,{{-.81f,.134f},{.81f,.716f}},.083f);
    badge(m,{f.at(0,.416f,.093f)},shop,0,.688f);
    for (float side:{-1.f,1.f}) {
        const float x=side*1.364f;
        m.surface=slate;
        m.block(f,{{x-.186f,1.089f},{x+.186f,1.132f}},-.531f,-.243f,kNoBottom);
        m.block(f,{{x-.042f,1.126f},{x+.042f,1.364f}},-.445f,-.353f,kFront|kRight|kLeft|kBack);
        m.surface=graphite;
        m.block(f,{{x-.351f,1.236f},{x+.351f,1.648f}},-.44f,-.371f,kAllFaces);
        const Frame screen{f.at(x,1.44f,-.452f),-f.right,f.up,-f.out};
        m.surface={Material::Lamp,{.114f,.474f,.736f}};
        m.face(screen,{{-.313f,-.173f},{.313f,.173f}},0);
        m.surface=light;
        for (int i=0;i<4;++i)
            m.face(screen,{{-.254f,.069f-i*.058f},{.199f-i*.057f,.095f-i*.058f}},.008f);
        m.surface=silver;
        m.block(f,{{x-.092f,1.298f},{x+.092f,1.331f}},-.378f,-.359f,kFront);
    }
    // Fan out a few hardbound catalogues between terminals.
    for (int i=-1;i<=1;++i) {
        const float a=i*.19f;
        const Frame copy{f.at(.335f*i,1.087f,-.362f),{std::cos(a),0,std::sin(a)},
                         {std::sin(a),0,-std::cos(a)},f.up};
        m.surface=enamel;
        m.block(copy,{{-.128f,-.177f},{.128f,.177f}},0,.058f);
        m.surface=i ? graphite : trim;
        m.face(copy,{{-.128f,-.177f},{.128f,.177f}},.063f);
        m.surface=i ? trim : silver;
        m.face(copy,{{-.119f,-.074f},{.119f,-.036f}},.069f);
    }
}

inline void room(MeshBuilder& m,const Placement& p,int lod) {
    const auto shop=p.showroom;
    const auto trim=accent(shop);
    const float b=p.footprint.min.y;
    for (float side:{-1.f,1.f}) {
        options(m,{{5.819f*side,0,b+.327f}},shop,side<0,lod);
        if (lod) continue;
        const Frame wall{{side*(kShowHalf-.23f),0,b+6.114f},{0,0,side},{0,1,0},{-side,0,0}};
        m.surface=graphite;
        m.block(wall,{{-5.721f,0},{5.721f,.274f}},-.006f,.049f);
        vehicleArt(m,wall,shop,shop==Shop::Motorcycles || (shop==Shop::Combined && side<0));
    }
    m.surface=slate;
    m.block({{0,0,b}},{{-2.807f,1.677f},{2.807f,3.691f}},.343f,.418f);
    badge(m,{{0,2.661f,b+.435f}},shop,0,2.304f);
    if (lod) return;
    desk(m,{{0,0,b+2.722f}},shop);
    const auto inventory=lineUp(shop);
    for (std::size_t n=0;n<inventory.size();++n) {
        const Frame floor{{centres[n],0,p.footprint.max.y-setback},{1,0,0},{0,0,-1},{0,1,0}};
        platform(m,floor,inventory[n],trim);
    }
}

} // namespace gen::dealer
