#pragma once
#include "gen/placement.hpp"
#include "gen/shopfront.hpp"
#include "plan.hpp"
#include "gen/stop_clearance.hpp"

namespace gen {
template<class F> void stopBays(F bay) {
    for(float z:{-5.f,8.f,13.4f}) for(int i=0;i<17;++i)
        bay(-21.f+i*2.85f,z);
}

template<class Emit> void stopBuildings(const Placement& p,int lod,Emit emit) {
    const Surface tile{Material::Concrete,{.81f,.79f,.71f}},frame{Material::Aluminum,{.12f,.15f,.17f}};
    const Surface red{Material::TrimPaint,{.76f,.091f,.035f}},gold{Material::TrimPaint,{1.f,.63f,.056f}};
    const Surface glass{Material::Glass,{.29f,.42f,.48f}},paint{Material::TrimPaint,{.94f,.92f,.82f}};
    const float h=.5f*(p.base-p.footing);
    emit({Material::Asphalt,{.76f,.74f,.72f}},{0,-h,0},{43,h,23},true);
    emit(tile,{0,.06f,-11.f},{42.f,.06f,1.9f},true);
    for(int i=0;i<5;++i) {
        const float x=-32.f+16*i;
        const bool food=i>=3;
        const float top=food?4.95f:6.25f+.54f*(i%2);
        emit(food?tile:Surface{Material::Brick,{.77f,.62f,.48f}},{x,top*.5f,-17.5f},{7.96f,top*.5f,5.f},true);
        emit(frame,{x,top,-17.5f},{8,.15f,5.17f},false);
        if(lod>=2) continue;
        emit(glass,{x,1.64f,-12.46f},{7.26f,1.38f,.06f},false);
        for(int j=-4;j<=4;++j)
            emit(frame,{x+j*1.76f,1.65f,-12.39f},{.048f,1.48f,.05f},false);
        emit(frame,{x,2.52f,-12.36f},{1.78f,.072f,.1f},false);
        if(!food) {
            emit(tile,{x,top-.62f,-12.45f},{7.94f,.18f,.22f},false);
            if(!lod) emit(frame,{x+4,top+.48f,-18.f},{1.6f,.46f,1.24f},false);
        } else {
            emit(i==3?red:frame,{x,3.98f,-12.35f},{7.95f,.89f,.33f},false);
            emit(gold,{x,3.12f,-11.8f},{7.93f,.1f,1.13f},false);
            for(float side:{-1.f,1.f}) {
                const float u=x+side*5;
                if(i==3) {
                    // Stacked bun, lettuce and patty emblems.
                    emit(gold,{u,4.32f,-11.98f},{1.02f,.18f,.14f},false);
                    emit(frame,{u,4,-11.97f},{1.1f,.12f,.14f},false);
                    emit(gold,{u,3.72f,-11.98f},{1.02f,.11f,.14f},false);
                } else for(int j=-2;j<=2;++j)
                    emit(gold,{u+.34f*j,4,-11.95f},{.116f,.62f-.14f*std::abs(j),.13f},false);
            }
        }
    }
    if(lod<2) stopBays([&](float x,float z){
        emit(paint,{x-1.42f,.016f,z},{.045f,.009f,2.45f},false);
        if(x>23.f) emit(paint,{x+1.42f,.016f,z},{.045f,.009f,2.45f},false);
    });
}

inline void stopSigns(MeshBuilder& m,const Placement& p,int lod) {
    FacadeSpec spec;
    spec.groundHeight=4.68f;
    for(int i=0;i<3;++i) {
        const float x=-32.f+i*16;
        const auto w=footprintWalls({x-8,-22},{x+8,-12.34f},0)[0];
        shopfront(m,w,spec,rng::hash(p.seed,i),lod);
    }
    if(lod>0) return;
    // Block lettering on the two restaurant fascias.
    const auto word=[&](float x,const std::array<unsigned,5>& text) {
        m.surface={Material::Lamp,{1.f,.91f,.69f}};
        for(auto bits:text) {
            for(int j=0;j<15;++j) if(bits&(1u<<(14-j)))
                m.box({x+(j%3)*.214f,4.47f-(j/3)*.22f,-11.988f},{.107f,.11f,.046f});
            x+=.88f;
        }
    };
    word(14.f,{0x6b6eu,0x7497u,0x5ffdu,0x79a7u,0x6badu}); // DINER
    word(30.f,{0x6ba4u,0x7497u,0x72a7u,0x72a7u,0x2bedu}); // PIZZA
}

inline void stopEntrances(MeshBuilder& m,const Placement& p) {
    m.surface={Material::Asphalt,{.76f,.74f,.72f}};
    for(int i:{0,2}) {
        const float a=town::kEntries[i],b=town::kEntries[i+1];
        const glm::vec3 u(a,.012f,22.94f),v(b,.012f,22.94f);
        const glm::vec3 q(a,p.joins[i],29.2f),r(b,p.joins[i+1],29.2f);
        m.quad(u,q,r,v,{0,0},{0,6},{10,6},{10,0});
        for(auto edge:{std::pair{u,q},std::pair{r,v}}) {
            auto [l,h]=edge;
            const glm::vec3 down(0,2,0);
            m.quad(l,l-down,h-down,h,{0,0},{0,2},{6,2},{6,0});
        }
    }
}
}
