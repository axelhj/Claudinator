#pragma once

#include "gen/news.hpp"
#include "gen/service_letters.hpp"

namespace gen::facility {

constexpr Surface iron{Material::Aluminum,{.131f,.153f,.169f}};
constexpr Surface zinc{Material::Aluminum,{.664f,.709f,.712f}};
constexpr Surface enamel{Material::TrimPaint,{.875f,.854f,.739f}};
constexpr Surface olive{Material::TrimPaint,{.148f,.189f,.127f}};
constexpr Surface gold{Material::TrimPaint,{.891f,.61f,.134f}};
constexpr Surface red{Material::TrimPaint,{.772f,.044f,.017f}};
constexpr Surface navy{Material::TrimPaint,{.034f,.064f,.121f}};
constexpr Surface lamp{Material::Lamp,{1.14f,1.041f,.867f}};
constexpr Surface beacon{Material::Lamp,{1.478f,.079f,.018f}};

inline void plinth(MeshBuilder& m,const OfficeParams& p,bool barracks) {
    const auto walls=footprintWalls(p.box.min,p.box.max,0);
    for (int i=0;i<4;++i) {
        const auto& [f,w]=walls[i];
        const auto foot=[&](float lo,float hi) {
            m.surface=barracks ? Surface{Material::Concrete,{.58f,.546f,.457f}} : navy;
            m.block(f,{{lo,.014f},{hi,.442f}},-.012f,.056f);
            m.surface=barracks ? olive : red;
            m.face(f,{{lo,.334f},{hi,.411f}},.074f);
        };
        if (i) foot(0,w);
        else {
            const float edge=p.facade.doorSpec.width*.5f+.21f;
            foot(0,w*.5f-edge);
            foot(w*.5f+edge,w);
        }
    }
}

inline void sconce(MeshBuilder& m,const Frame& f,float x,float y) {
    m.surface=iron;
    m.block(f,{{x-.169f,y-.173f},{x+.169f,y+.204f}},-.013f,.132f);
    m.surface=lamp;
    m.block(f,{{x-.108f,y-.138f},{x+.108f,y+.136f}},.12f,.221f);
    m.surface=iron;
    m.block(f,{{x-.184f,y+.124f},{x+.184f,y+.198f}},.103f,.299f);
    for (int i=-1;i<=1;++i) {
        const float h=y+.079f*i;
        m.block(f,{{x-.151f,h-.008f},{x+.151f,h+.008f}},.128f,.239f,kFront|kTop|kBottom);
    }
}

inline void barracks(MeshBuilder& m,const OfficeParams& p,float h,int lod) {
    const float w=p.box.max.x,d=p.box.max.y;
    const Frame f{{0,0,d}};
    const auto n=rng::hash(p.seed,0xC12A)%89+10;
    const char sign[]{'B','-',char('0'+n/10),char('0'+n%10)};
    m.surface=olive;
    m.block(f,{{-1.263f,3.068f},{1.263f,3.894f}},.013f,.132f);
    m.surface=enamel;
    lettering::text(m,f,.281f,3.48f,.147f,{sign,4},.411f,false);
    for (float side:{-1.f,1.f}) for (float y:{3.371f,3.547f})
        m.quad(f.at(-.781f+.133f*side,y,.147f),{.133f,-.076f*side,0},{0,.049f,0});
    m.surface=gold;
    m.block(f,{{-1.44f,2.733f},{1.44f,2.808f}},1.365f,1.411f);
    // Masonry flues pass through the rear pitch. The feet extend inside
    // the roof to hide the slope, without extending into the upper room.
    const int stacks=1+int(p.seed%2);
    for (int j=0;j<stacks;++j) {
        const float x=stacks==2 ? (j ? -5.23f : 5.23f) : (n%2 ? 3.65f : -3.65f);
        m.surface={Material::Brick,p.facade.wall.tint*.818f};
        m.box({x,h+1.632f,-1.088f},{.408f,.604f,.357f},kNoBottom);
        m.surface=iron;
        m.box({x,h+2.232f,-1.088f},{.507f,.078f,.415f});
        if (lod) continue;
        m.surface=zinc;
        for (float dx:{-.204f,.204f}) {
            m.cylinder({x+dx,h+2.29f,-1.088f},.123f,.319f,8);
            m.cylinder({x+dx,h+2.572f,-1.088f},.156f,.06f,8);
        }
    }
    if (lod) return;
    plinth(m,p,true);
    m.surface=lamp;
    m.quad(f.at(0,2.677f,.777f),f.right*.683f,f.out*.099f);
    for (float side:{-1.f,1.f}) {
        sconce(m,f,side*1.012f,2.123f);
        const Frame end{{side*w,0,0},{0,0,-side},{0,1,0},{side,0,0}};
        m.surface=olive;
        m.block(end,{{-1.627f,2.738f},{1.627f,3.773f}},.016f,.091f);
        m.surface=enamel;
        lettering::text(m,end,0,3.264f,.108f,{sign,4},.661f,false);
        for (float z:{-1.382f,1.382f}) {
            m.surface=gold;
            m.face(end,{{z-.068f,2.837f},{z+.068f,3.665f}},.117f);
        }
        m.surface=iron;
        for (float x:{-w+.21f,w-.21f}) {
            for (float y:{.674f,3.233f,h-.482f})
                m.box({x,y,side*(d+.074f)},{.101f,.045f,.084f});
            m.box({x,h-.168f,side*(d+.184f)},{.065f,.059f,.132f});
        }
    }
    // A compact utility panel and external conduit at the back pier.
    const Frame back{{0,0,-d},{-1,0,0},{0,1,0},{0,0,-1}};
    const float x=1.5f*p.facade.bay;
    m.surface=iron;
    m.block(back,{{x-.384f,.731f},{x+.384f,1.698f}},.014f,.257f);
    m.block(back,{{x-.054f,1.618f},{x+.054f,h-.225f}},.029f,.119f);
    m.surface=zinc;
    m.face(back,{{x-.334f,.778f},{x+.334f,1.649f}},.273f);
    m.surface=olive;
    for (int i=0;i<3;++i)
        m.face(back,{{x-.203f,1.404f+i*.062f},{x+.203f,1.436f+i*.062f}},.282f);
    m.surface=gold;
    m.face(back,{{x-.123f,1.073f},{x+.123f,1.27f}},.274f);
}

inline void networkMark(MeshBuilder& m,const Frame& f,float r) {
    // Concentric broadcast waves, centred on a live tally light.
    for (float side:{-1.f,1.f}) for (int i=0;i<2;++i) {
        const float d=r*(.48f+.421f*i);
        const float t=r*.152f;
        m.surface=i ? lamp : enamel;
        for (int j=0;j<8;++j) {
            const float a=(j-4)*.21f,b=a+.21f;
            const auto v=[&](float distance,float angle) {
                return glm::vec2(side*distance*std::cos(angle),distance*std::sin(angle));
            };
            const auto p=v(d,a),q=v(d+t,a),s=v(d,b),u=v(d+t,b);
            if (side>0) m.polygon(f,{p,q,u,s});
            else m.polygon(f,{q,p,s,u});
        }
    }
    m.surface=beacon;
    m.polygon(f,{{0,-r*.36f},{r*.302f,-r*.174f},{r*.302f,r*.174f},
                 {0,r*.36f},{-r*.302f,r*.174f},{-r*.302f,-r*.174f}});
}

inline void news(MeshBuilder& m,const OfficeParams& p,float h,int lod) {
    const float w=p.box.max.x,d=p.box.max.y;
    const Frame front{{0,0,d}};
    for (float side:{-1.f,1.f}) {
        const Frame f{{side*w,0,0},{0,0,-side},{0,1,0},{side,0,0}};
        m.surface=navy;
        m.block(f,{{-d,3.207f},{d,4.211f}},-.019f,.084f);
        m.surface=red;
        m.face(f,{{-d,3.29f},{d,3.413f}},.103f);
        m.surface=lamp;
        lettering::text(m,f,0,3.79f,.108f,"NEWS",.571f,false);
        m.surface=navy;
        m.block(front,{{side*(w-.214f)-.207f,.013f},{side*(w-.214f)+.207f,h-.227f}},-.058f,.143f);
        m.block(front,{{side*2.53f-.53f,3.13f},{side*2.53f+.53f,3.958f}},.019f,1.758f);
        networkMark(m,{front.at(side*2.53f,3.544f,1.78f)},.359f);
        if (lod) continue;
        m.surface=red;
        m.face(front,{{side*(w-.222f)-.073f,.51f},{side*(w-.222f)+.073f,h-.48f}},.159f);
        for (float x:{-d+.227f,d-.227f}) {
            m.surface=navy;
            m.block(f,{{x-.18f,.016f},{x+.18f,h-.334f}},.013f,.131f);
        }
        sconce(m,front,side*1.128f,2.211f);
    }
    if (lod) return;
    plinth(m,p,false);
    m.surface=lamp;
    m.quad(front.at(0,3.019f,.831f),front.right*1.681f,front.out*.103f);
}

} // namespace gen::facility
