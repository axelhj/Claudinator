#pragma once

#include "gen/public_space.hpp"

namespace gen::plaza {
inline constexpr Surface bronze{Material::Aluminum,{.18f,.24f,.21f}};
inline constexpr Surface gilt{Material::Aluminum,{.91f,.64f,.28f}};
inline constexpr Surface stone{Material::Concrete,{1.03f,.91f,.76f}};
inline constexpr Surface edge{Material::Concrete,{.58f,.52f,.45f}};
inline constexpr Surface rim{Material::Concrete,{1.13f,1.08f,.96f}};
inline constexpr float tau=6.28318530718f;

// A turned stone or metal profile. The ledges have their own upward facing
// surfaces. Nothing has to sit on top of a coincident cylinder cap.
inline void profile(MeshBuilder& m,glm::vec3 centre,int n,Surface s,
                    std::initializer_list<glm::vec2> rings) {
    m.surface=s;
    const auto at=[&](glm::vec2 p,glm::vec2 d) {
        return centre+glm::vec3(p.x*d.x,p.y,p.x*d.y);
    };
    glm::vec2 a(1,0);
    for(int i=1;i<=n;++i) {
        const float u=tau*i/n;
        const auto b=i==n ? glm::vec2(1,0) : glm::vec2(std::cos(u),std::sin(u));
        float w=0;
        for(auto it=rings.begin()+1;it!=rings.end();++it) {
            const auto v=it[-1],t=*it;
            const float length=glm::length(t-v),arc=tau*(v.x+t.x)*.5f/n;
            m.quad(at(v,a),at(t,a),at(t,b),at(v,b),{0,w},{0,w+length},{arc,w+length},{arc,w});
            w+=length;
        }
        a=b;
    }
}

inline void lamp(MeshBuilder& m,glm::vec3 p,int lod,bool collision) {
    const auto stem=[&](Surface s,float y,float radius,float height,int sides) {
        m.surface=s;
        m.cylinder(p+glm::vec3(0,y,0),radius,height,sides);
    };
    if(collision) { stem(bronze,-.26f,.13f,3.98f,6); return; }
    stem(bronze,-.25f,.062f,3.23f,lod ? 5 : 8);
    if(!lod) {
        profile(m,p,8,bronze,{{.21f,-.2f},{.21f,.09f},{.155f,.13f},{.143f,.43f},{.095f,.56f},{.06f,.61f}});
        profile(m,p,8,gilt,{{.103f,.5f},{.12f,.56f},{.08f,.59f}});
        stem(gilt,2.88f,.1f,.07f,8);
    }
    const auto top=p+glm::vec3(0,3.55f,0);
    profile(m,p,6,bronze,{{.055f,2.945f},{.19f,3.05f},{.19f,3.11f},{.145f,3.11f}});
    profile(m,p,6,{Material::Lamp,{1.f,.82f,.51f}},{{.145f,3.11f},{.218f,3.55f}});
    if(!lod) for(int i=0;i<6;++i) {
        const auto d=glm::vec3(std::cos(tau*i/6),0,std::sin(tau*i/6));
        m.surface=bronze;
        m.beam(p+d*.155f+glm::vec3(0,3.09f,0),top+d*.227f,
               d*.023f,glm::vec3(-d.z,0,d.x)*.021f);
    }
    m.surface=bronze;
    m.cone(top,.291f,.226f,6);
    if(!lod) stem(gilt,3.744f,.034f,.093f,6);
}

inline void treeWell(MeshBuilder& m,glm::vec3 p,int lod,bool collision,std::uint64_t seed) {
    const int sides=lod || collision ? 8 : 16;
    if (collision) {
        m.surface=stone;
        m.cylinder(p-glm::vec3(0,.35f,0),1.53f,.84f,sides);
        return;
    }
    profile(m,p,sides,stone,{{1.45f,-.42f},{1.45f,.37f},{1.54f,.39f}});
    profile(m,p,sides,rim,{{1.54f,.39f},{1.54f,.51f},{1.32f,.51f},{1.32f,.41f}});
    m.surface={Material::TrimPaint,{.12f,.235f,.073f}};
    m.cylinder(p+glm::vec3(0,.401f,0),1.328f,.096f,sides);
    if(lod) return;
    profile(m,p,sides,edge,{{1.451f,.071f},{1.467f,.09f},{1.467f,.145f},{1.451f,.15f}});
    Rng r(rng::hash(seed,0xC104));
    const auto bloom=seed%2 ? glm::vec3(.99f,.29f,.19f) : glm::vec3(.98f,.7f,.17f);
    for(int i=0;i<32;++i) {
        const float a=tau*i/32;
        const glm::vec3 radial(std::cos(a),0,std::sin(a)),along(-radial.z,0,radial.x);
        const auto centre=p+radial*r.uniform(.88f,1.19f);
        const float h=r.uniform(.16f,.32f);
        const auto crown=centre+glm::vec3(0,.47f+h,0);
        const float radius=r.uniform(.16f,.24f);
        m.surface={Material::TrimPaint,glm::vec3(.14f,.38f,.085f)*r.uniform(.7f,1.35f)};
        for(int k=0;k<5;++k) {
            const auto at=[&](int side) {
                const float t=side*(tau/5.f);
                return centre+glm::vec3(0,.479f,0)+(radial*std::cos(t)+along*std::sin(t))*radius;
            };
            m.tri(at(k+1),at(k),crown,{.2f,0},{0,0},{.1f,.3f});
        }
        if(i%3==0) continue;
        m.surface={Material::TrimPaint,i%5 ? bloom : glm::vec3(1,.95f,.77f)};
        m.quad(crown+glm::vec3(0,.013f,0),along*.062f,radial*.06f+glm::vec3(0,.035f,0));
        m.quad(crown,along*.07f,radial*.036f-glm::vec3(0,.05f,0));
    }
}

inline void fountain(MeshBuilder& m,glm::vec3 p,int lod,bool collision) {
    const int n=lod || collision ? 12 : 32;
    if (collision) {
        m.surface=stone;
        m.cylinder(p-glm::vec3(0,.42f,0),2.79f,.96f,n);
        m.cylinder(p+glm::vec3(0,.54f,0),.63f,1.3f,8);
        return;
    }
    profile(m,p,n,edge,{{2.83f,-.6f},{2.83f,.11f},{2.67f,.14f}});
    profile(m,p,n,stone,{{2.67f,.14f},{2.67f,.44f},{2.76f,.47f}});
    profile(m,p,n,rim,{{2.76f,.47f},{2.76f,.57f},{2.43f,.57f},{2.43f,.33f}});
    m.surface={Material::LakeWater};
    m.windowId=2;
    m.cylinder(p+glm::vec3(0,.405f,0),2.44f,.039f,n);
    m.windowId=0;
    profile(m,p,n,stone,{{.64f,.4f},{.64f,.61f},{.37f,.72f},{.29f,1.16f},{.43f,1.31f}});
    profile(m,p,n,bronze,{{.43f,1.31f},{.95f,1.51f},{1.04f,1.65f},{1.04f,1.72f},{.15f,1.72f}});
    m.surface=gilt;
    m.cone(p+glm::vec3(0,1.67f,0),.22f,.33f,8);
    if (lod<2) profile(m,p,n,{Material::Lamp,{.39f,.79f,.84f}},{{.633f,.62f},{.523f,.666f}});
    if (lod) return;
    profile(m,p,n,gilt,{{1.04f,1.655f},{1.06f,1.69f},{1.04f,1.708f}});
    m.surface={Material::TrimPaint,{.71f,.91f,.98f}};
    for(int i=0;i<12;++i) {
        const auto d=glm::vec3(std::cos(tau*i/12),0,std::sin(tau*i/12));
        const auto jet=[&](float t) {
            return p+d*(.98f+t*(i%2 ? .72f : 1.03f))+glm::vec3(0,1.717f+t*(.38f-1.68f*t),0);
        };
        for(int j=0;j<6;++j) m.beam(jet(j/6.f),jet((j+1)/6.f),
            glm::vec3(-d.z,0,d.x)*.059f,(d+glm::vec3(0,1,0))*.033f);
    }
}

// Turn the stand and the counters toward the central avenue, even in towns
// whose streets run diagonally. Use the same axis for their collision boxes.
inline void pitch(MeshBuilder& m,glm::vec3 p,glm::vec2 front,bool cafe,int colour,int lod,bool collision) {
    const auto start=m.size();
    if (collision && !cafe) {
        m.surface=stone;
        m.box({0,.34f,0},{1.71f,.64f,.65f});
        m.box({0,2.37f,0},{2.12f,.26f,1.46f});
    } else if (cafe) outdoorCafe(m,0,0,0,collision ? 1 : lod);
    else marketStall(m,0,0,0,colour,lod);
    const auto rotate=[&](glm::vec3 a) {
        return glm::vec3(front.y*a.x+front.x*a.z,a.y,front.y*a.z-front.x*a.x);
    };
    for(auto i=start;i<m.size();++i) {
        auto& v=m.vertices()[i];
        v.pos=p+rotate(v.pos);
        v.normal=rotate(v.normal);
    }
}
}
