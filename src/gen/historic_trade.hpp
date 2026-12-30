#pragma once

#include "gen/historic_facade.hpp"

namespace gen::stone::historic {

// Only borrow houses whose original shop bays are already arched. Keep
// their door, window apertures, partition depth and stair geometry.
inline bool shopHouse(const OfficeParams& p) {
    return p.historic && p.facade.ground.arch && p.box.size().x>=9.6f && p.box.size().y>=8.25f &&
           p.partyWalls!=10 && buildingCondition(BuildingType::Loft,p.seed)!=Condition::Neglected &&
           rng::hash(p.seed,0x71ADE)%8==0;
}

enum class Emblem { Book, Compass, Gift, Quill };
struct Trade {
    std::string_view title;
    glm::vec3 paint;
    Emblem emblem;
};
inline Trade trade(std::uint64_t seed) {
    constexpr Trade trades[]={{"LIVRES",{.061f,.161f,.141f},Emblem::Book},
                             {"CARTES",{.075f,.125f,.206f},Emblem::Compass},
                             {"CADEAUX",{.301f,.086f,.073f},Emblem::Gift},
                             {"ATELIER",{.091f,.207f,.224f},Emblem::Quill}};
    return trades[rng::hash(seed,0x7171)%4];
}

inline constexpr Surface cream{Material::TrimPaint,{1.037f,.949f,.736f}};
inline constexpr Surface gilding{Material::Aluminum,{1.04f,.807f,.389f}};

// Local coordinates on one side of the projecting enamel blade. Model
// both faces for people approaching from either end of the street.
inline void emblem(MeshBuilder& m,const Frame& f,Emblem sign) {
    const auto triangle=[&](glm::vec2 a,glm::vec2 b,glm::vec2 c) {
        const auto v=[&](glm::vec2 p){return f.at(p.x,p.y,.052f);};
        if ((b.x-a.x)*(c.y-a.y)<(b.y-a.y)*(c.x-a.x)) std::swap(b,c);
        m.tri(v(a),v(b),v(c),a,b,c);
    };
    m.surface=cream;
    if (sign==Emblem::Book) {
        for (const float dir:{-1.f,1.f}) {
            const auto leaf=dir*f.right*.094f+f.up*.027f;
            m.quad(f.at(dir*.113f,0,.052f),dir*leaf,f.up*.134f);
            m.surface=gilding;
            m.quad(f.at(dir*.117f,-.163f,.052f),dir*leaf,f.up*.009f);
            m.surface=cream;
        }
    } else if (sign==Emblem::Compass) {
        const auto radial=[](int i) {
            const float a=.7853981634f*float(i);
            return glm::vec2(std::cos(a),std::sin(a));
        };
        for (int i=0;i<8;++i) {
            const auto axis=radial(i),side=radial(i+2);
            const auto tip=axis*(i%2 ? .152f : .223f);
            const auto root=axis*.068f;
            m.surface=i%2 ? gilding : cream;
            triangle(tip,root+.028f*side,{});
            triangle(tip,root-.028f*side,{});
        }
    } else if (sign==Emblem::Gift) {
        for (float dir:{-1.f,1.f}) {
            m.surface=cream;
            m.quad(f.at(dir*.101f,-.075f,.052f),f.right*.079f,f.up*.089f);
            m.surface=gilding;
            m.quad(f.at(dir*.112f,.061f,.052f),f.right*.09f,f.up*.028f);
            triangle({0,.102f},{dir*.136f,.127f},{dir*.087f,.201f});
        }
    } else {
        m.quad(f.at(-.013f,-.026f,.052f),f.right*.146f+f.up*.173f,f.up*.012f-f.right*.012f);
        for (int i=0;i<5;++i) {
            const auto centre=glm::vec2(-.037f,-.04f)+float(i)*glm::vec2(.029f,.034f);
            const auto v=centre+glm::vec2(.028f,.033f);
            triangle(centre,v,centre+glm::vec2(.128f,.017f));
            m.surface=gilding;
            triangle(centre,v,centre+glm::vec2(-.008f,.124f));
            m.surface=cream;
        }
    }
}

inline void blade(MeshBuilder& m,const Frame& f,float x,const Trade& shop,int lod) {
    m.surface=castIron;
    m.block(f,{{x-.043f,2.911f},{x+.043f,2.974f}},0,1.128f,kNoBack);
    const auto mid=f.at(x,2.47f,.692f);
    const Frame side{mid,-f.out,f.up,f.right};
    m.surface={Material::TrimPaint,shop.paint};
    m.block(side,{{-.323f,-.311f},{.323f,.311f}},-.036f,.036f,kAllFaces);
    if (lod) return;
    m.surface=castIron;
    m.block(f,{{x-.084f,2.495f},{x+.084f,3.051f}},0,.088f);
    m.beam(f.at(x-.021f,2.513f,.057f),f.at(x-.021f,2.932f,.377f),f.right*.042f,f.up*.046f);
    for (float d:{.47f,.923f}) m.block(f,{{x-.017f,2.766f},{x+.017f,2.92f}},d,d+.029f,kAllFaces);
    m.surface=gilding;
    m.block(f,{{x-.058f,2.884f},{x+.058f,2.996f}},1.101f,1.164f,kAllFaces);
    for (float dir:{-1.f,1.f}) {
        m.block(side,{{-.327f,dir*.298f-.022f},{.327f,dir*.298f+.022f}},-.044f,.044f,kAllFaces);
        m.block(side,{{dir*.305f-.022f,-.28f},{dir*.305f+.022f,.28f}},-.044f,.044f,kAllFaces);
        emblem(m,{mid,side.right*dir,side.up,side.out*dir},shop.emblem);
        m.surface=gilding;
    }
}

inline void signboard(MeshBuilder& m,const Frame& f,float x,float y,float width,
                      std::string_view word,Surface paint,Surface trim,int lod) {
    const float half=width*.5f;
    m.surface=paint;
    m.block(f,{{x-half,y-.151f},{x+half,y+.151f}},0,.123f,lod ? kFront : kNoBack);
    if (lod) return;
    m.surface=trim;
    for (float d:{-.124f,.124f})
        m.face(f,{{x-half+.029f,y+d-.008f},{x+half-.029f,y+d+.008f}},.139f);
    for (float d:{-1.f,1.f})
        m.face(f,{{x+d*(half-.037f)-.008f,y-.117f},{x+d*(half-.037f)+.008f,y+.117f}},.139f);
    const float height=std::min(.187f,(width-.173f)*7.f/((6*float(word.size())-1.f)*.82f));
    lettering::text(m,f,x,y,.143f,word,height,false);
}

// No extra glazing. An opened pane reveals the same sales room that the
// player enters, and the painted panels end below the actual stone sill.
inline void shop(MeshBuilder& m,const OfficeParams& p,const Wall& wall,int lod) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto bays=repeatAlong(w-2.f*s.corner,s.bay);
    const auto t=trade(p.seed);
    const auto paint=Surface{Material::TrimPaint,t.paint};
    const int door=bays.count/2;
    const float middle=s.corner+bays.centre(door);
    signboard(m,f,middle,s.groundHeight-.352f,std::min(bays.step-.49f,2.302f),
              t.title,paint,gilding,lod);
    blade(m,f,middle+bays.step*.5f,t,lod);
    const float h=s.ground.sill-.165f,half=s.ground.width*.5f+.09f;
    for (int i=0;i<bays.count;++i) {
        if (i==door) continue;
        const float x=s.corner+bays.centre(i);
        m.surface=paint;
        m.block(f,{{x-half,.053f},{x+half,h}},0,.102f,lod ? kFront : kNoBack);
        if (lod) continue;
        for (float d:{-.5f,.5f}) {
            const auto centre=x+d*half;
            m.surface=gilding;
            m.face(f,{{centre-half*.433f,.089f},{centre+half*.433f,h-.036f}},.116f);
            m.surface=paint;
            m.surface.tint*=1.24f;
            m.face(f,{{centre-half*.41f,.105f},{centre+half*.41f,h-.052f}},.129f);
        }
    }
}

} // namespace gen::stone::historic
