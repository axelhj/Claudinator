#pragma once

#include "gen/historic_facade.hpp"
#include "gen/house_finish.hpp"

namespace gen::stone::historic {

enum class Balcony { None, Full, Bowed, Central };

inline Balcony balconyStyle(const OfficeParams& p) {
    const auto pick=rng::hash(p.seed,0xBA1C0)%10;
    if (pick < (p.stone==StoneHouse::Limestone ? 5u : 2u)) return Balcony::Full;
    if (pick<6u) return Balcony::Bowed;
    return pick<8u ? Balcony::Central : Balcony::None;
}

// Small lozenges between the verticals of a wrought iron balustrade.
inline void lozenge(MeshBuilder& m,const Frame& f,float x,float y,float depth,float size) {
    const float h=.219f*size,w=.14f*size;
    m.surface=castIron;
    for (float dx:{-w,w}) for (float dy:{-h,h}) {
        const auto centre=f.at(x+.5f*dx,y+.5f*dy,depth+.003f);
        const auto u=(f.right*dx-f.up*dy)*.52f;
        const auto v=(f.right*dy+f.up*dx)*.061f;
        m.quad(centre,u,v);
    }
    m.surface=brass;
    m.quad(f.at(x,y,depth+.009f),f.right*.038f+f.up*.038f,f.up*.038f-f.right*.038f);
}

inline void gallery(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,const Repeat& bays,int lod) {
    const auto& [f,w]=wall;
    const float h=s.groundHeight;
    m.surface=s.a.trimSurface;
    m.block(f,{{.19f,h-.17f},{w-.19f,h+.01f}},0,.841f);
    if (!lod) {
        m.surface.tint*=.833f;
        m.block(f,{{.25f,h-.23f},{w-.25f,h-.17f}},0,.717f,kNoBack&~kTop);
        for (int i=0;i<=bays.count;++i) {
            const float x=s.corner+i*bays.step;
            m.block(f,{{x-.139f,h-.312f},{x+.139f,h-.23f}},0,.642f,kNoBack&~kTop);
            m.block(f,{{x-.111f,h-.457f},{x+.111f,h-.312f}},0,.424f,kNoBack&~kTop);
        }
    }
    m.surface=castIron;
    for (float y:{h+.089f,h+.957f})
        m.block(f,{{.26f,y},{w-.26f,y+.061f}},.721f,.793f,kAllFaces);
    for (float x:{.3f,w-.3f}) {
        m.block(f,{{x-.031f,h+.957f},{x+.031f,h+1.018f}},0,.721f);
        if (!lod) for (int i=1;i<=4;++i)
            m.quad(f.at(x,h+.489f,.15f*i),f.out*(x<1.f ? .016f : -.016f),f.up*.48f);
    }
    for (int i=0;i<bays.count;++i) {
        const float x=s.corner+bays.centre(i);
        const float a=i==0 ? .297f : x-bays.step*.5f;
        const float b=i+1==bays.count ? w-.297f : x+bays.step*.5f;
        const int half=std::max(2,int((b-a)/(lod ? .815f : .284f)));
        m.surface=castIron;
        for (int j=0;j<=2*half;++j) {
            if (j==0 && i) continue;
            const float u=std::lerp(a,b,float(j)/(2*half));
            const bool post=j==0 || j==2*half;
            if (post) m.block(f,{{u-.026f,h},{u+.026f,h+.957f}},.719f,.794f,kFront|kBack|kLeft|kRight);
            else m.face(f,{{u-.015f,h+.15f},{u+.015f,h+.957f}},.767f);
        }
        if (!lod) {
            for (float y:{h+.244f,h+.838f})
                m.face(f,{{a,y},{b,y+.027f}},.775f);
            for (int j=-1;j<=1;++j)
                lozenge(m,f,x+j*(b-a)*.263f,h+.546f,.782f,1.14f);
        }
    }
}

// Shallow curved guards at individual windows, with turned-in ends. Their
// verticals and the upper and lower rails share the same swept outline.
inline void bow(MeshBuilder& m,const Frame& f,Rect o,int lod) {
    const float x=o.centre().x,base=o.min.y+.014f;
    const float half=.5f*o.w()+.094f;
    const int steps=lod ? 2 : 4;
    const auto edge=[&](int i) {
        const float t=2.f*i/steps-1.f;
        return f.at(x+half*t,base,.104f+.332f*(1.f-t*t));
    };
    m.surface=castIron;
    for (int i=0;i<steps;++i) {
        const auto a=edge(i),b=edge(i+1);
        for (float y:{.0f,.628f}) {
            const auto v=f.up*(.022f+.009f*(y>0));
            m.quad((a+b)*.5f+f.up*y,(b-a)*.5f,v);
            if (!lod && y>0) m.quad((a+b)*.5f+f.up*y+v-f.out*.029f,(b-a)*.5f,-f.out*.029f);
        }
        const int bars=lod ? 2 : 3;
        for (int j=0;j<bars+(i+1==steps);++j) {
            const auto c=glm::mix(a,b,float(j)/bars)+f.up*.314f-f.out*.022f;
            m.quad(c,f.right*.017f,f.up*.315f);
        }
    }
    if (lod) return;
    for (float dx:{-half,half})
        m.block(f,{{x+dx-.036f,base+.576f},{x+dx+.036f,base+.675f}},0,.116f);
    lozenge(m,f,x,base+.309f,.436f,.946f);
}

inline void flowerBox(MeshBuilder& m,const Frame& f,Rect o,const Surface& wood,Rng& r,int lod) {
    const float x=o.centre().x,half=o.w()*.461f,y=o.min.y;
    m.surface=wood;
    if (lod) {
        m.face(f,{{x-half,y-.195f},{x+half,y}},.403f);
        m.surface={Material::Hedge,{.72f,1.09f,.64f}};
        m.face(f,{{x-half,y},{x+half,y+.143f}},.414f);
        return;
    }
    m.block(f,{{x-half,y-.19f},{x+half,y+.019f}},.188f,.417f,kAllFaces);
    m.surface.tint*=1.24f;
    m.block(f,{{x-half-.018f,y-.032f},{x+half+.018f,y+.026f}},.183f,.437f,kNoBack);
    m.surface=castIron;
    for (float side:{-1.f,1.f}) {
        const float a=x+side*.718f*half;
        m.block(f,{{a-.026f,y-.246f},{a+.026f,y-.19f}},0,.382f);
    }
    windowFlowers(m,f,x,y,half*1.93f,r);
}

inline void balconies(MeshBuilder& m,const OfficeParams& p,const Wall& wall,int lod) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto bays=repeatAlong(w-2.f*s.corner,s.bay);
    const auto style=balconyStyle(p);
    if (style==Balcony::Full) gallery(m,wall,s,bays,lod);
    else {
        m.surface=s.a.trimSurface;
        m.block(f,{{0,s.groundHeight-.18f},{w,s.groundHeight}},0,.19f);
    }
    const bool tended=buildingCondition(BuildingType::Loft,p.seed)!=Condition::Neglected;
    const int garden=int(rng::hash(p.seed,0xF10)%unsigned(s.floors));
    const bool fitted=style==Balcony::Full;
    for (int level=0;level<s.floors;++level) {
        const float y=level ? s.groundHeight+(level-1)*s.floorHeight : 0;
        for (int i=0;i<bays.count;++i) {
            const auto& pane=windowAt(s,level,i,bays.count,true);
            if (pane.door) continue;
            const float x=s.corner+i*bays.step;
            const auto o=openingIn({{x,y},{x+bays.step,y+(level ? s.floorHeight : s.groundHeight)}},pane);
            const bool middle=i==bays.count/2 || i==(bays.count-1)/2;
            if (level==1 && (style==Balcony::Bowed || (style==Balcony::Central && middle))) {
                bow(m,f,o,lod);
                continue;
            }
            if (!tended || (!level && p.shops) || (level==1 && fitted)) continue;
            Rng r(rng::hash(p.seed,level,i,0xB10B));
            if (!r.chance(level==garden ? .628f : level==0 ? .255f : .082f)) continue;
            flowerBox(m,f,o,s.doorSpec.frameSurface,r,lod);
        }
    }
}

inline void drain(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,int lod) {
    const auto& [f,w]=wall;
    constexpr float x=.194f;
    const float h=facadeHeight(s);
    m.surface={Material::StandingSeam,{.252f,.304f,.348f}};
    m.block(f,{{.023f,h+.078f},{w-.023f,h+.182f}},.244f,.384f,kFront|kTop|kBottom|kLeft|kRight);
    m.surface=castIron;
    m.block(f,{{x-.058f,.152f},{x+.058f,h-.48f}},.124f,.236f,kFront|kLeft|kRight);
    if (lod) return;
    m.block(f,{{.037f,h+.149f},{w-.037f,h+.188f}},.35f,.397f,kNoBack);
    m.beam(f.at(x-.058f,h-.48f,.123f),f.at(x-.058f,h-.14f,.326f),f.right*.116f,f.out*.111f);
    m.block(f,{{x-.058f,h-.14f},{x+.058f,h+.141f}},.326f,.437f);
    for (int i=0;i<s.floors;++i) {
        const float y=i ? s.groundHeight+.415f+(i-1)*s.floorHeight : .624f;
        m.block(f,{{x-.069f,y},{x+.069f,y+.063f}},0,.252f);
    }
    m.block(f,{{x-.079f,.148f},{x+.079f,.398f}},.083f,.267f);
    m.block(f,{{x-.079f,.083f},{x+.079f,.161f}},.095f,.345f);
    m.surface={Material::TrimPaint,{.023f,.019f,.017f}};
    m.face(f,{{x-.057f,.104f},{x+.057f,.142f}},.351f);
}

inline void lanternCap(MeshBuilder& m,const Wall& wall,const FacadeSpec& s) {
    const auto& [f,w]=wall;
    const auto bays=repeatAlong(w-2.f*s.corner,s.bay);
    const float x=s.corner+bays.step*(bays.count/2);
    const auto centre=f.at(x,2.77f,.69f),peak=centre+.192f*f.up;
    m.surface=castIron;
    const auto a=.218f*f.right,b=.219f*f.out;
    const auto face=[&](glm::vec3 p,glm::vec3 q) {
        m.tri(centre+p,centre+q,peak,{0,0},{.465f,0},{.225f,.294f});
    };
    face(b-a,b+a); face(b+a,a-b); face(a-b,-a-b); face(-a-b,b-a);
    m.surface=brass;
    m.block(f,{{x-.046f,2.921f},{x+.046f,3.015f}},.647f,.733f,kAllFaces);
    m.block(f,{{x-.039f,2.092f},{x+.039f,2.171f}},.651f,.729f,kAllFaces);
}

} // namespace gen::stone::historic
