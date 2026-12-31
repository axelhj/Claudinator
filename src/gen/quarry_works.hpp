#pragma once

#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen::quarry {

using V=glm::vec3;
inline constexpr V up(0,1,0);
inline constexpr std::uint32_t kFeed=0x514d0001u,kDrop=0x514d0002u;
inline constexpr Surface steel{Material::Aluminum,{.38f,.43f,.47f}};
inline constexpr Surface gunmetal{Material::TrimPaint,{.088f,.101f,.116f}};
inline constexpr Surface ochre{Material::TrimPaint,{.96f,.53f,.045f}};
inline constexpr Surface oxide{Material::TrimPaint,{.58f,.12f,.044f}};
inline constexpr Surface ivory{Material::TrimPaint,{.86f,.83f,.73f}};
inline constexpr Surface belt{Material::Rubber,{.1f,.1f,.096f}};
inline constexpr Surface footing{Material::Concrete,{.66f,.64f,.59f}};
inline constexpr Surface smoked{Material::Glass,{.20f,.30f,.39f}};

// Build the rigid equipment from the same dimensions for both the
// visible mesh and collision. Decorative guards and pipework stay light.
struct Works {
    MeshBuilder m;
    int lod;
    bool collision;

    bool detail() const { return lod<2 && !collision; }
    bool close() const { return lod==0 && !collision; }
    int sides() const { return close() ? 24 : detail() ? 16 : 10; }

    void box(Surface s,V centre,V half) {
        m.surface=s;
        m.box(centre,half);
    }
    void drum(Surface s,V at,float radius,float height) {
        m.surface=s;
        m.cylinder(at,radius,height,sides());
    }
    void bar(Surface s,V a,V b,float width,float height) {
        const auto axis=glm::normalize(b-a);
        const auto right=std::abs(axis.y)>.999f ? V(1,0,0) : glm::normalize(glm::cross(up,axis));
        const auto u=width*right,v=height*glm::normalize(glm::cross(axis,right));
        m.surface=s;
        m.beam(a-u-v,b-u-v,2.f*u,2.f*v);
    }
    void handrail(V a,V b) {
        if (!detail()) return;
        for (float h:{.56f,1.08f}) bar(ochre,a+up*h,b+up*h,.036f,.036f);
        const int n=std::max(1,int(std::ceil(glm::distance(a,b)/2.5f)));
        for (int i=0;i<=n;++i) {
            const auto post=glm::mix(a,b,float(i)/n);
            box(ochre,post+up*.54f,{.038f,.54f,.038f});
        }
    }
    void ladder(V foot,float height) {
        if (!detail()) return;
        for (float x:{-.34f,.34f}) box(steel,foot+V(x,.5f*height,0),{.042f,.5f*height,.055f});
        if (close()) for (float h=.25f;h<height;h+=.34f)
            box(steel,foot+V(0,h,0),{.34f,.025f,.03f});
    }

    void pile(V at,float radius,float height,bool sand,std::uint64_t seed);
    void loader(V at);
    void conveyor(V a,V b,int supports);
    void flow(V a,V b,bool sand,float pileHeight);
    void hopper(V centre,float lower,float upper,float height);
    void screen(Surface colour);
    void silo(V foot);
    void gate();
    void delineator() {
        box(ochre,{0,.29f,0},{.17f,.86f,.17f});
        if (!detail()) return;
        for (float h:{.41f,.84f}) box(gunmetal,{0,h,0},{.18f,.12f,.18f});
        box(ivory,{0,1.08f,0},{.18f,.08f,.18f});
        box(footing,{0,-.12f,0},{.32f,.26f,.32f});
    }
    void plant(std::uint64_t seed);
    void stock(std::uint64_t seed);
};

inline void Works::pile(V at,float radius,float height,bool sand,std::uint64_t seed) {
    // Radial ridges and a low skirt continue the slope below ground.
    // Equal seeds share the same toes and summit on all detail levels.
    constexpr float tau=2.f*std::numbers::pi_v<float>;
    Rng variation(seed);
    const V shift{variation.uniform(-.12f,.12f),0,variation.uniform(-.09f,.09f)};
    const auto point=[&](float t,int i,int count) {
        const float a=tau*float(i%count)/count;
        const float ridge=1.f+.077f*std::sin(5.f*a)+.038f*std::cos(7.f*a+.8f*t);
        const V radial=V(std::cos(a),0,-std::sin(a))*ridge;
        return at+radius*((1.f-t)*(1.f-.09f*t)*radial+t*shift)+up*glm::mix(-.58f,height,t);
    };
    const auto uv=[](V p){return glm::vec2(p.x,p.z);};
    const int count=collision || lod<2 ? 28 : 14;
    const V top=point(1.f,0,count);
    for (int i=0;i<count;++i) {
        const float hue=variation.uniform(.88f,1.12f);
        m.surface=sand ? Surface{Material::Sand,V(1.34f,1.15f,.84f)*hue}
                       : Surface{Material::Rock,V(.47f,.49f,.52f)*hue};
        const auto a=point(0.f,i,count),b=point(0.f,i+1,count);
        const auto c=point(.55f,i+1,count),d=point(.55f,i,count);
        m.quad(a,b,c,d,uv(a),uv(b),uv(c),uv(d));
        m.tri(d,c,top,uv(d),uv(c),uv(top));
    }
    if (close() && !sand) for (int i=0;i<42;++i) {
        const auto t=variation.uniform(.09f,.72f);
        const auto p=point(t,variation.range(0,75),76);
        const float r=variation.uniform(.19f,.56f);
        m.surface={Material::Rock,V(.53f,.54f,.55f)*variation.uniform(.63f,1.1f)};
        m.cone(p-up*(.51f*r),r,r,5);
    }
}

inline void Works::loader(V at) {
    box(ochre,at+V(0,1.17f,-.2f),{1.32f,.48f,2.38f});
    box(gunmetal,at+V(0,1.78f,-1.62f),{1.22f,.33f,.92f});
    box(smoked,at+V(0,2.47f,.07f),{.94f,.87f,.82f});
    box(ochre,at+V(0,3.39f,.07f),{1.07f,.11f,.99f});
    for (float side:{-1.f,1.f}) {
        for (float z:{-1.6f,1.48f}) {
            const auto centre=at+V(1.28f*side,.88f,z);
            const auto start=m.size();
            drum(belt,{0,-.37f,0},.92f,.74f);
            if (detail()) drum(ochre,{0,-.4f,0},.51f,.80f);
            for (auto k=start;k<m.size();++k) {
                auto& v=m.vertices()[k];
                const auto axis=[](V p){return V(p.y,p.x,-p.z);};
                v.pos=axis(v.pos)+centre;
                v.normal=axis(v.normal);
            }
        }
        const V root=at+V(.76f*side,1.79f,.84f);
        bar(ochre,root,root+V(0,-1.08f,2.55f),.135f,.26f);
        if (!detail()) continue;
        bar(steel,root+V(0,-.6f,.2f),root+V(0,-.7f,1.97f),.067f,.067f);
        for (float z:{-.76f,.9f}) box(ochre,at+V(.94f*side,2.49f,z),{.064f,.84f,.064f});
        box(ivory,at+V(.85f*side,3.24f,.916f),{.15f,.08f,.04f});
        box(gunmetal,at+V(1.74f*side,.44f,3.67f),{.075f,.4f,.64f});
        box(oxide,at+V(side,1.35f,-2.61f),{.18f,.095f,.07f});
        box(steel,at+V(1.35f*side,.68f,.08f),{.22f,.054f,.52f});
        if (!close()) continue;
        for (float z:{-1.6f,1.48f}) {
            const auto hub=at+V(1.28f*side,.88f,z);
            for (int i=0;i<16;++i) {
                const auto a=i*std::numbers::pi_v<float>/8.f;
                const V radial(0,std::cos(a),std::sin(a));
                const auto p=hub+.91f*radial;
                bar(belt,p-V(.35f,0,0),p+V(.35f,0,0),.058f,.047f);
            }
            box(steel,hub+V(.43f*side,0,0),{.074f,.17f,.17f});
        }
    }
    box(gunmetal,at+V(0,.66f,3.12f),{1.8f,.59f,.145f});
    box(steel,at+V(0,.12f,3.69f),{1.8f,.075f,.72f});
    if (detail()) {
        for (int i=0;i<5;++i)
            box(steel,at+V(0,1.58f+.102f*i,-2.55f),{.92f,.017f,.03f});
        drum(gunmetal,at+V(.85f,2.1f,-1.25f),.143f,1.11f);
        drum(oxide,at+V(0,3.5f,0),.13f,.19f);
        for (int i=-4;i<=4;++i) box(gunmetal,at+V(.38f*i,.09f,4.41f),{.086f,.068f,.19f});
    }
}

inline void Works::conveyor(V a,V b,int supports) {
    const auto dir=glm::normalize(b-a);
    const auto across=glm::normalize(glm::cross(up,dir));
    bar(gunmetal,a,b,.89f,.45f);
    if (!collision) {
        bar(belt,a+up*.55f,b+up*.55f,.71f,.083f);
        for (float side:{-1.f,1.f}) {
            const auto left=side*across;
            for (float h:{-.48f,.42f})
                bar(ochre,a+left+up*h,b+left+up*h,.095f,.11f);
            if (!detail()) continue;
            const int n=std::max(1,int(glm::length(b-a)*.64f));
            for (int i=0;i<n;++i) {
                const auto p=glm::mix(a,b,float(i)/n),q=glm::mix(a,b,float(i+1)/n);
                const auto h=up*(i%2 ? .46f : -.46f);
                bar(steel,p+left+h,q+left-h,.068f,.068f);
                if (close()) bar(steel,p+left+up*.35f,p+left-up*.39f,.044f,.054f);
            }
        }
    }
    for (int i=0;i<supports;++i) {
        const auto mid=glm::mix(a,b,float(i+1)/(supports+1));
        for (float side:{-1.f,1.f}) {
            const auto head=mid+.86f*side*across;
            const auto base=V(head.x,0.f,head.z)+.68f*side*across;
            bar(steel,base,head,.18f,.18f);
            box(footing,base,{.6f,.57f,.6f});
            if (detail()) bar(steel,base+up*.62f,head-side*1.72f*across-up*.65f,.083f,.083f);
        }
    }
    box(oxide,b,{1.14f,.88f,1.12f});
    box(steel,b-up*1.05f,{.63f,.79f,.65f});
}

// Loose material rides along the trough, then drops through the
// outlet. The flowing surfaces have no collision or distant proxy.
inline void Works::flow(V a,V b,bool sand,float pileHeight) {
    if (!detail()) return;
    m.surface=sand ? Surface{Material::Sand,{1.44f,1.23f,.84f}}
                   : Surface{Material::Rock,{.56f,.58f,.64f}};
    m.windowId=kFeed;
    const auto side=glm::normalize(glm::cross(up,b-a));
    const auto across=[&](V at,float x){return at+side*x+up*(.83f-.42f*std::abs(x));};
    const auto length=glm::length(b-a);
    for (float x:{-.51f,0.f}) {
        const float y=x+.51f;
        m.quad(across(a,x),across(b,x),across(b,y),across(a,y),
               {x,0},{x,length},{y,length},{y,0});
    }
    if (pileHeight>0.f) {
        m.windowId=kDrop;
        const float drop=b.y-pileHeight+.32f;
        const auto top=b-up*1.6f;
        const auto radial=[](int i) {
            const auto angle=std::numbers::pi_v<float>*float(i%10)/5.f;
            return V(std::cos(angle),0,-std::sin(angle));
        };
        for (int i=0;i<10;++i) {
            const V p=radial(i),q=radial(i+1);
            const float s=i*.2f;
            m.quad(top+.15f*p-up*drop,top+.15f*q-up*drop,top+.29f*q,top+.29f*p,
                   {s,drop},{s+.2f,drop},{s+.2f,0},{s,0});
        }
    }
    m.windowId=0;
}

inline void Works::hopper(V centre,float lower,float upper,float height) {
    const auto p=[&](int i,float radius,float h) {
        return centre+V((i==0 || i==3 ? -1.f : 1.f)*radius,h,(i<2 ? 1.f : -1.f)*.72f*radius);
    };
    m.surface=oxide;
    for (int i=0;i<4;++i) {
        const int j=(i+1)%4;
        m.quad(p(i,lower,0),p(j,lower,0),p(j,upper,height),p(i,upper,height),
               {0,0},{lower*2,0},{upper*2,height},{0,height});
    }
    box(gunmetal,centre+up*height,{upper,.1f,upper*.72f});
    if (detail()) for (int i=0;i<4;++i) {
        const auto corner=p(i,upper,height);
        bar(ochre,corner,p((i+1)%4,upper,height),.13f,.12f);
        bar(steel,corner,p(i,lower,0),.12f,.12f);
    }
}

inline void Works::screen(Surface colour) {
    box(footing,{-2,.014f,2},{6.25f,.19f,5.25f});
    for (float x:{-6.f,2.f}) for (float z:{-1.5f,5.5f}) {
        box(steel,{x,5,z},{.31f,5,.31f});
        if (detail()) bar(steel,{x,.6f,z},{-4.f-x,8.35f,z},.145f,.14f);
    }
    hopper({-2,3.4f,2},1.95f,4.25f,4.83f);
    box(gunmetal,{-2,8.45f,2},{5.45f,.34f,4.76f});
    box({Material::CorrugatedSteel,colour.tint},{-2,12.65f,2},{4.25f,3.94f,3.5f});
    box(steel,{-2,16.75f,2},{4.72f,.24f,3.87f});
    box(ivory,{-2,14.7f,2},{4.31f,.49f,3.57f});
    if (!detail()) return;
    for (float z:{-2.67f,6.67f}) {
        handrail({-7.3f,8.8f,z},{3.3f,8.8f,z});
        for (int i=0;i<5;++i) {
            const auto panel=V(-5.1f+1.55f*i,12.87f,z<0.f ? -1.6f : 5.6f);
            box(ivory,panel,{.69f,.75f,.081f});
            box(smoked,panel,{.62f,.66f,.093f});
        }
    }
    ladder({-5.8f,.22f,-2.89f},9.5f);
    for (float x:{-4.f,.2f}) {
        drum(steel,{x,16.89f,2},.51f,2.76f);
        drum(gunmetal,{x,19.65f,2},.63f,.22f);
    }
}

inline void Works::silo(V foot) {
    for (float side:{-1.f,1.f}) for (float z:{-1.f,1.f})
        box(steel,foot+V(1.65f*side,2.15f,1.65f*z),{.24f,2.55f,.24f});
    hopper(foot+up*1.9f,.83f,2.52f,2.74f);
    drum(ivory,foot+up*4.49f,2.92f,11.9f);
    drum(oxide,foot+up*12.7f,2.98f,1.13f);
    m.surface=steel;
    m.cone(foot+up*16.36f,3.04f,1.44f,sides());
    if (!detail()) return;
    for (float h:{4.55f,7.53f,10.48f,13.89f,16.35f}) drum(steel,foot+up*h,2.98f,.15f);
    ladder(foot+V(0,0,-3.04f),17.68f);
    drum(steel,foot+V(2.84f,1.f,-1.48f),.19f,15.92f);
}

inline void Works::gate() {
    box(footing,{-49,.18f,-14},{4.45f,.45f,3.34f});
    box(ivory,{-49,1.97f,-14},{4.f,1.4f,2.74f});
    box(oxide,{-49,3.5f,-14},{4.3f,.16f,3.05f});
    box(smoked,{-49,2.41f,-14},{4.04f,.59f,2.79f});
    if (!detail()) return;
    for (float x:{-52.86f,-50.35f,-47.65f,-45.14f})
        box(oxide,{x,2.47f,-14},{.082f,.91f,2.82f});
    box(gunmetal,{-53.12f,1.68f,-12.49f},{.16f,1.11f,.63f});
    for (int i=0;i<3;++i) box(footing,{-53.25f-.32f*i,.09f*(3-i),-12.49f},{.21f,.09f*(3-i),.79f});
    for (float x:{-55.4f,-51.7f}) box(steel,{x,1.36f,-20.4f},{.12f,1.63f,.12f});
    box(ochre,{-53.55f,2.36f,-20.4f},{2.25f,.64f,.13f});
    for (int i=0;i<5;++i) {
        const V a(-55.34f+.77f*i,1.83f,-20.56f);
        bar(gunmetal,a,a+V(.44f,1.03f,0),.14f,.065f);
    }
}

inline void Works::plant(std::uint64_t seed) {
    gate();
    pile({-28.f,0,-9.6f},7.4f,5.1f,false,seed);
    hopper({-27.f,2.87f,3.8f},1.85f,4.32f,3.59f);
    for (float x:{-29.f,-25.f}) for (float z:{2.f,5.6f}) box(steel,{x,1.9f,z},{.23f,2.38f,.23f});
    const auto run=[&](V a,V b,int legs,bool sand,float height) {
        conveyor(a,b,legs);
        flow(a,b,sand,height);
    };
    run({-26,3.56f,3.8f},{-6.38f,11.17f,2.f},2,false,0.f);
    screen((seed&1) ? oxide : Surface{Material::TrimPaint,{.13f,.38f,.41f}});
    run({1.3f,4.55f,3.1f},{29.4f,11.92f,8.3f},1,true,8.55f);
    run({1.1f,4.65f,.91f},{23.41f,9.3f,-11.2f},1,false,5.7f);
    pile({29.4f,0,8.3f},12.4f,8.55f,true,seed+1);
    pile({23.41f,0,-11.2f},8.9f,5.7f,false,seed+2);
    silo({49,0,10});
    silo({57,0,10});
    box(steel,{53,16.7f,7.24f},{4.54f,.12f,.67f});
    handrail({48.55f,16.8f,6.57f},{57.45f,16.8f,6.57f});
    loader({43.f,0,-11.f});
}

inline void Works::stock(std::uint64_t seed) {
    pile({13.f,0,11.f},11.4f,7.f,false,seed+3);
    pile({-2.f,0,21.f},8.25f,4.77f,true,seed+4);
    loader({-13.f,0,9.f});
}

}
