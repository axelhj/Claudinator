#pragma once

#include "mesh.hpp"
#include "rng.hpp"

namespace gen::port {

constexpr Surface granite{Material::Concrete,{.63f,.65f,.66f}};
constexpr Surface limestone{Material::Concrete,{.88f,.86f,.79f}};
constexpr Surface mortar{Material::Concrete,{.42f,.44f,.43f}};
constexpr Surface oak{Material::FloorBoards,{.42f,.30f,.19f}};
constexpr Surface iron{Material::TrimPaint,{.17f,.19f,.18f}};
constexpr Surface lantern{Material::Lamp,{1.44f,1.08f,.50f}};
constexpr std::uint32_t ashlar=0x53480000u;

inline void quayWall(const auto& s,float y) {
    for (int i=0;i<8;++i) {
        const float x=-79.f+(i+.5f)*19.75f;
        const glm::vec3 at{x,y,3.f};
        s.part(at,[&](MeshBuilder& m) {
            m.windowId=ashlar;
            m.surface=granite;
            m.box({x,.5f*(y-3.42f),3.f},{9.875f,.5f*(y+2.58f),5.4f});
            m.surface=mortar;
            m.box({x,-.4f,8.35f},{9.875f,.67f,.12f});
            m.surface=limestone;
            m.box({x,y-.21f,3.f},{9.875f,.21f,5.4f});
            if (s.lod>1) return;
            m.windowId=0;
            for (int j=0;j<10;++j) {
                m.surface=j%3 ? limestone : granite;
                m.box({x+(j-4.5f)*1.975f,y-.196f,8.18f},{.977f,.213f,.319f});
            }
        });
        s.volume({x,.5f*(y-3.f),3.f},{9.875f,.5f*(y+3.f),5.4f});
    }
}

// One local frame for both the arcade and its collision boxes. Side
// halls rotate by a quarter turn within the harbour footprint.
inline void block(const auto& s,const Frame& f,glm::vec3 at,glm::vec3 half,Surface finish,bool solid=true) {
    const auto owner=f.at(at);
    s.part(owner,[&](MeshBuilder& m) {
        if (finish.material==Material::Concrete) m.windowId=ashlar;
        m.surface=finish;
        m.block(f,{{at.x-half.x,at.y-half.y},{at.x+half.x,at.y+half.y}},at.z-half.z,at.z+half.z,kAllFaces);
    });
    if (solid) s.volume(owner,f.right.x==0.f ? glm::vec3(half.z,half.y,half.x) : half);
}

inline void arch(const auto& s,const Frame& f,float x,float z,float spring,float radius,float thickness) {
    const int steps=s.lod==0 ? 14 : s.lod==1 ? 8 : 4;
    s.part(f.at(x,spring,z),[&](MeshBuilder& m) {
        for (int i=0;i<steps;++i) {
            const auto spoke=[&](int k) {
                const float a=3.14159265f*k/steps;
                return glm::vec2(std::cos(a),std::sin(a));
            };
            const auto a=spoke(i),b=spoke(i+1);
            const auto p=[&](glm::vec2 dir,float r,float t) {
                return f.at(x+dir.x*r,spring+dir.y*r,z+t);
            };
            const float edge=radius+.43f, h=thickness*.5f;
            m.surface=i%3==0 ? granite : limestone;
            for (float side:{-1.f,1.f}) {
                const auto l=side>0 ? a : b,r=side>0 ? b : a;
                const float face=side*(h+.085f);
                m.quad(p(l,radius,face),p(l,edge,face),p(r,edge,face),p(r,radius,face),
                       {0,0},{.43f,0},{.43f,.6f},{0,.6f});
                m.quad(p(l,edge,face),p(l,edge,side*h),p(r,edge,side*h),p(r,edge,face),
                       {0,0},{.085f,0},{.085f,.6f},{0,.6f});
                m.surface=granite;
                m.windowId=ashlar;
                const auto top=[&](glm::vec2 dir){return f.at(x+dir.x*edge,spring+edge+.08f,z+side*h);};
                m.quad(p(l,edge,side*h),top(l),top(r),p(r,edge,side*h),
                       l*edge,{l.x*edge,edge+.08f},{r.x*edge,edge+.08f},r*edge);
                m.windowId=0;
                m.surface=i%3==0 ? granite : limestone;
            }
            m.quad(p(a,radius,-h-.085f),p(a,radius,h+.085f),p(b,radius,h+.085f),p(b,radius,-h-.085f),
                   {0,0},{thickness,0},{thickness,.6f},{0,.6f});
        }
    });
    const auto half=[&](float u,float v) { return f.right.x==0.f ? glm::vec3(thickness*.5f,v,u) : glm::vec3(u,v,thickness*.5f); };
    for (int k=-3;k<3;++k) {
        const float u=(k+.5f)/3.f;
        const float rise=radius*std::sqrt(1.f-u*u),h=.5f*(radius+.51f-rise);
        s.volume(f.at(x+u*radius,spring+rise+h,z),half(radius/6.f,h));
    }
}

inline void hall(const auto& s,const Frame& f,int bays,float depth,float height,std::uint64_t seed) {
    const float w=3.f*bays,d=depth*.5f;
    const bool great=bays>5;
    const float spring=great ? 4.65f : 3.55f;
    constexpr float r=2.15f;
    const auto wall=[&](glm::vec3 p,glm::vec3 h,Surface surface=granite,bool solid=true) {
        block(s,f,p,h,surface,solid);
    };
    for (float sign:{-1.f,1.f})
        wall({sign*(w-.47f),height*.5f,0},{.47f,height*.5f,d-.5f});
    const float head=spring+r+.51f;
    wall({0,(head+height)*.5f,d-.5f},{w,(height-head)*.5f,.5f});
    wall({0,head+.13f,d},{w+.09f,.13f,.19f},limestone,false);
    wall({0,height-.53f,d},{w+.14f,.094f,.25f},mortar,false);
    for (int i=0;i<bays;++i) {
        const float x=-w+i*6.f+3.f;
        arch(s,f,x,d-.5f,spring,r,1.f);
        if (s.lod<2) {
            wall({x,head-.44f,d+.08f},{.21f,.31f,.13f},limestone,false);
            if (great) {
                for (float dx:{-.53f,0.f,.53f}) {
                    wall({x+dx,head+1.86f,d+.04f},{.14f,.71f,.07f},mortar,false);
                    wall({x+dx,head+1.86f,d+.116f},{.064f,.61f,.03f},iron,false);
                }
                wall({x,head+1.08f,d+.11f},{.94f,.09f,.18f},limestone,false);
            }
        }
        // Tall recessed windows admit sunlight from behind the colonnade.
        for (float side:{-1.f,1.f})
            wall({x+side*1.94f,height*.5f,.5f-d},{1.06f,height*.5f,.5f});
        wall({x,.8f,.5f-d},{.88f,.8f,.5f});
        const float sill=height-1.6f;
        wall({x,height-.8f,.5f-d},{.88f,.8f,.5f});
        wall({x,1.58f,1.f-d},{1.05f,.093f,.18f},limestone,false);
        if (s.lod<2) {
            wall({x,(1.6f+sill)*.5f,.5f-d},{.062f,(sill-1.6f)*.5f,.07f},iron,false);
            wall({x,sill-1.61f,.5f-d},{.88f,.071f,.08f},iron,false);
        }
        if (s.lod<2 && i%2==0) {
            wall({x,height-1.62f,0},{.046f,1.62f,.046f},iron,false);
            wall({x,height-3.24f,0},{.38f,.085f,.38f},iron,false);
            wall({x,height-3.67f,0},{.257f,.36f,.257f},lantern,false);
            wall({x,height-4.06f,0},{.32f,.048f,.32f},iron,false);
            if (!s.lod) for (float a:{-.25f,.25f}) for (float b:{-.25f,.25f})
                wall({x+a,height-3.67f,b},{.032f,.37f,.032f},iron,false);
        }
    }
    for (int i=0;i<=bays;++i) {
        const float x=-w+6.f*i;
        const float u=x+(i==0 ? .425f : i==bays ? -.425f : 0.f);
        const float hw=i==0 || i==bays ? .425f : .85f;
        wall({u,spring*.5f,d-.5f},{hw,spring*.5f,.5f});
        const float upper=x+(i==0 ? .21f : i==bays ? -.21f : 0.f);
        wall({upper,spring+.5f*(head-spring),d-.5f},{hw<.5f ? .21f : .42f,.5f*(head-spring),.5f});
        for (float y:{.28f,spring-.18f})
            wall({u,y,d-.5f},{hw+.24f,.18f,.73f},limestone,y<1.f);
        if (i==0 || i==bays || s.lod>=2) continue;
        wall({x,height-.37f,0},{.20f,.30f,d-.75f},oak,false);
        for (float sign:{-1.f,1.f}) {
            const float z=sign*(d-3.35f);
            wall({x,(height-.65f)*.5f,z},{.41f,(height-.65f)*.5f,.41f});
            wall({x,.33f,z},{.61f,.33f,.61f},limestone);
            wall({x,height-1.f,z},{.68f,.36f,.68f},limestone,false);
            if (s.lod==0) s.part(f.at(x,0,z),[&](MeshBuilder& m) {
                m.surface=oak;
                for(float a:{-1.f,1.f})
                    m.beam(f.at(x-.13f,height-2.52f,z),f.at(x-.13f,height-.68f,z+2.f*a),
                           f.right*.26f,f.up*.33f);
            });
        }
    }
    wall({0,height-.16f,0},{w+.31f,.16f,d+.42f},oak,false);
    if (s.lod<2) for (int j=-3;j<=3;++j)
        wall({0,height-.36f,j*d*.22f},{w-.84f,.12f,.10f},oak,false);
    const auto half=glm::abs(f.right)*w+glm::abs(f.out)*d;
    const auto top=f.at(0,height,0);
    s.volume(top,{half.x,.16f,half.z});
    s.part(top,[&](MeshBuilder& m) {
        const glm::vec2 c(top.x,top.z),extent(half.x,half.z);
        m.surface={Material::Shingles,seed%3 ? glm::vec3(.39f,.39f,.37f) : glm::vec3(.49f,.31f,.21f)};
        m.roofTrim=oak;
        m.gableRoof(c-extent,c+extent,top.y,great ? 4.75f : 3.45f,f.right.x!=0.f,.53f,&granite);
    });
}

inline void belfry(const auto& s,glm::vec3 base) {
    const Frame f{base};
    block(s,f,{0,2.85f,0},{3.62f,2.85f,3.62f},granite);
    for (float y:{5.46f,11.06f}) block(s,f,{0,y,0},{3.96f,.24f,3.96f},limestone);
    for (float x:{-2.91f,2.91f}) for (float z:{-2.91f,2.91f}) {
        block(s,f,{x,8.25f,z},{.71f,2.59f,.71f},granite);
        block(s,f,{x,8.18f,z},{.83f,.14f,.83f},limestone,false);
    }
    for (float side:{-1.f,1.f}) {
        const Frame end{base,side*f.right,f.up,side*f.out};
        const Frame flank{base,-side*f.out,f.up,side*f.right};
        for (auto face:{end,flank}) arch(s,face,0,2.91f,8.32f,1.77f,1.42f);
    }
    s.part(base,[&](MeshBuilder& m) {
        const glm::vec2 c(base.x,base.z);
        m.surface={Material::Shingles,{.57f,.23f,.13f}};
        m.hipRoof(c-3.96f,c+3.96f,base.y+11.3f,3.52f,.28f);
        if (s.lod==2) return;
        m.surface=iron;
        m.box(f.at(0,10.12f),{.13f,.76f,.13f});
        m.surface={Material::StandingSeam,{.43f,.34f,.18f}};
        for (int k=0;k<12;++k) {
            const auto p=[&](int i,float y,float r) {
                return f.at(r*std::cos(i*.52359878f),y,r*std::sin(i*.52359878f));
            };
            for (int j=0;j<2;++j) {
                const float h[]={7.97f,8.42f,9.52f},r[]={1.26f,.89f,.52f};
                m.quad(p(k,h[j],r[j]),p(k,h[j+1],r[j+1]),p(k+1,h[j+1],r[j+1]),p(k+1,h[j],r[j]),
                       {0,0},{0,1},{.5f,1},{.5f,0});
            }
        }
        m.surface=iron;
        m.box(f.at(0,7.99f),{.16f,.31f,.16f});
    });
}

inline void court(const auto& s,float y,std::uint64_t seed) {
    const auto key=rng::hash(seed,0xC047,int(s.harbour.shore.x),int(s.harbour.shore.y));
    const glm::vec3 centre(42,y,-148);
    s.volume(centre-glm::vec3(0,.15f,0),{34,.15f,39});
    s.part(centre,[&](MeshBuilder& m) {
        m.surface=granite;
        m.box(centre-glm::vec3(0,.155f,0),{34,.15f,39},kAllFaces&~kTop);
        m.surface={Material::Paving};
        m.windowId=0x53510002u;
        m.quad({8,y,-187},{8,y,-109},{76,y,-109},{76,y,-187},
               {-34,-39},{-34,39},{34,39},{34,-39});
    });
    hall(s,{{42,y,-175}},9,18,11.4f,key);
    belfry(s,{key%2 ? 17.f : 67.f,y+8.5f,-156.f});
    for (float sign:{-1.f,1.f}) {
        const Frame f{{42+sign*25.f,y,-148},{0,0,sign},{0,1,0},{-sign,0,0}};
        hall(s,f,5,14,8.5f,key+(sign>0 ? 1 : 2));
        for (float z:{-158.f,-138.f}) {
            const auto x=42.f+sign*13.f;
            s.box({x,y+.27f,z},{.61f,.27f,2.4f},granite);
            s.box({x,y+.58f,z},{.74f,.081f,2.55f},limestone,false);
        }
    }
}
}
