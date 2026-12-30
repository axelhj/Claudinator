#pragma once

#include "gen/historic_frontage.hpp"

namespace gen::stone::historic {

inline void spray(MeshBuilder& m,const Frame& f,glm::vec3 centre,float radius,Rng& r,bool flowers) {
    const auto u=(f.right+f.out*r.uniform(-.48f,.48f))*radius;
    const auto v=(f.up+f.right*r.uniform(-.45f,.45f)+f.out*r.uniform(-.37f,.37f))*radius;
    const auto saved=m.windowId;
    constexpr glm::vec3 blooms[]={{1.f,.079f,.052f},{.968f,.652f,.426f},{.967f,.928f,.834f}};
    m.surface={Material::Leaves,flowers ? r.pick(blooms) : glm::vec3(.943f,1.127f,.716f)*r.uniform(.85f,1.13f)};
    m.windowId=(flowers ? plant::kFlowers : plant::kSmallLeaves)|(r.below(16)<<8);
    m.quad(centre-u-v,centre+u-v,centre+u+v,centre-u+v,{0,0},{1,0},{1,1},{0,1});
    m.windowId=saved;
}

// Slightly flared ceramic cachepot on a corbel. Use a wall mounting so
// nothing floats off the kerb on a hill or lands in the approach steps.
inline void pot(MeshBuilder& m,const Frame& f,float x,Surface clay,Surface stone,int lod) {
    const auto c=f.at(x,0,.379f);
    m.surface=stone;
    m.block(f,{{x-.236f,-.044f},{x+.236f,.039f}},0,.601f);
    if (lod) {
        m.surface=clay;
        m.block(f,{{x-.158f,.039f},{x+.158f,.443f}},.211f,.536f,kFront|kLeft|kRight);
        return;
    }
    m.block(f,{{x-.136f,-.187f},{x+.136f,-.044f}},0,.401f,kNoBack&~kTop);
    constexpr int n=7;
    const auto ray=[&](int i) {
        const float t=6.283185307f*float(i%n)/float(n);
        return std::cos(t)*f.right-std::sin(t)*f.out;
    };
    for (int i=0;i<n;++i) {
        const auto a=ray(i),b=ray(i+1);
        const auto ring=[&](float lo,float r0,float hi,float r1) {
            const auto low=c+lo*f.up,high=c+hi*f.up;
            m.quad(low+a*r0,low+b*r0,high+b*r1,high+a*r1,{0,0},{.164f,0},{.164f,.35f},{0,.35f});
        };
        m.surface=clay;
        ring(.039f,.117f,.383f,.191f);
        m.surface.tint*=1.143f;
        ring(.383f,.191f,.44f,.212f);
        ring(.44f,.212f,.44f,.159f);
        m.surface={Material::TrimPaint,{.081f,.049f,.035f}};
        const auto top=c+.44f*f.up;
        m.tri(top,top+.159f*a,top+.159f*b,{0,0},{.15f,0},{0,.15f});
    }
}

inline void laurel(MeshBuilder& m,const Frame& f,float x,float height,Rng& r,int lod) {
    m.surface={Material::Bark,{.654f,.55f,.461f}};
    m.block(f,{{x-.024f,.418f},{x+.024f,.83f}},.352f,.404f,kLeft|kRight|kFront|kBack);
    const auto c=f.at(x,.654f+height,.378f);
    m.surface={Material::Hedge,{.872f,1.171f,.733f}};
    const int n=lod ? 4 : 8;
    const auto radial=[&](int i) {
        const float t=6.283185307f*float(i%n)/float(n);
        return .235f*(std::cos(t)*f.right-std::sin(t)*f.out);
    };
    for (int i=0;i<n;++i) {
        const auto a=radial(i),b=radial(i+1);
        const auto up=height*f.up,edge=(lod ? .476f : .335f)*up;
        m.quad(c+a-edge,c+b-edge,c+b+edge,c+a+edge,{0,0},{.234f,0},{.234f,.253f},{0,.253f});
        const float taper=lod ? 1.f : .651f;
        const auto cap=lod ? edge : .769f*up;
        const auto u=taper*a,v=taper*b;
        if (!lod) {
            m.quad(c+a+edge,c+b+edge,c+v+cap,c+u+cap,{0,0},{.191f,0},{.182f,.165f},{0,.165f});
            m.quad(c+u-cap,c+v-cap,c+b-edge,c+a-edge,{0,0},{.182f,0},{.191f,.165f},{0,.165f});
        }
        m.tri(c+u+cap,c+v+cap,c+up,{0,0},{.142f,0},{.076f,.14f});
        m.tri(c+v-cap,c+u-cap,c-up,{0,0},{.142f,0},{.076f,.14f});
    }
    if (lod) return;
    for (int i=0;i<n;++i) {
        const auto stem=radial(i);
        const auto y=f.up*height*r.uniform(.14f,.412f);
        spray(m,f,c+stem+y,r.uniform(.096f,.128f),r,false);
        spray(m,f,c+stem-y,r.uniform(.086f,.121f),r,false);
        if (i%2==0) spray(m,f,c+stem*.548f+f.up*(height*.815f),.097f,r,false);
    }
}

inline void vine(MeshBuilder& m,const Frame& f,const FacadeSpec& s,float x,Rng& r,bool bloom) {
    const float h=s.groundHeight-.54f;
    const int count=std::max(3,int(h/.18f));
    auto previous=f.at(x,.441f,.371f);
    for (int i=1;i<=count;++i) {
        const float t=float(i)/count;
        const float y=std::lerp(.44f,h,t);
        const auto next=f.at(x-.084f*std::sin(12.f*t),y,.202f+.146f*std::max(0.f,1.f-4.f*t));
        m.surface={Material::Bark,{.43f,.435f,.273f}};
        m.quad((previous+next)*.5f,f.right*.017f,(next-previous)*.5f);
        previous=next;
        const auto offset=f.right*(i%2 ? -.098f : .082f);
        spray(m,f,next+offset,.216f,r,false);
        spray(m,f,next-offset*.62f+f.out*.054f,.169f,r,false);
        if (bloom && i%3==0) spray(m,f,next+f.out*.113f,.127f,r,true);
    }
}

inline void threshold(MeshBuilder& m,const OfficeParams& p,const Wall& wall,int lod) {
    const auto& [f,w]=wall;
    const auto& s=p.facade;
    const auto bays=repeatAlong(w-2.f*s.corner,s.bay);
    const float entry=s.corner+bays.centre(bays.count/2);
    const bool alive=buildingCondition(BuildingType::Loft,p.seed)!=Condition::Neglected;
    Rng r(rng::hash(p.seed,0xF107));
    const auto stone=s.a.trimSurface;
    const bool climber=r.chance(alive ? .218f : .552f);
    const Surface clay=r.chance(.62f) ? Surface{Material::TrimPaint,{.494f,.164f,.082f}} :
        Surface{Material::TrimPaint,{.181f,.26f,.247f}};
    if (climber && w-entry>1.71f) {
        const float x=w-.316f;
        pot(m,f,x,clay,stone,lod);
        if (!lod) vine(m,f,s,x,r,alive);
    }
    if (!alive || bays.step<2.23f) return;
    Rng pair(rng::hash(p.seed,0xB075));
    const auto sites=pair.below(5);
    const float height=pair.chance(.66f) ? .265f : .416f;
    for (int sign:{-1,1}) {
        if (sites==0 || (sites==1 && sign<0) || (sites==2 && sign>0)) continue;
        const float x=entry+sign*std::clamp(.5f*bays.step,1.153f,1.272f);
        if (x<.58f || x>w-(climber ? .987f : .414f)) continue;
        pot(m,f,x,clay,stone,lod);
        laurel(m,f,x,height,pair,lod);
    }
}

} // namespace gen::stone::historic
