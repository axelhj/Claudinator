#pragma once

#include "gen/shapes.hpp"
#include "mesh.hpp"
#include "weapons.hpp"

namespace gen::chute {
constexpr int kCells=9;
constexpr float kSpan=8.45f;
constexpr Surface dark{Material::Cloth,{.026f,.052f,.076f}};
constexpr Surface red{Material::Cloth,{.98f,.15f,.024f}};
constexpr Surface ivory{Material::Cloth,{.95f,.91f,.79f}};
constexpr Surface blue{Material::Cloth,{.026f,.41f,.49f}};

// A ram-air wing. The lower skin rises towards the trailing edge,
// with scalloped cells between the load-bearing ribs.
inline glm::vec3 point(float rib,float chord,float billow=0.f,bool top=false) {
    const float u=2.f*rib/kCells-1.f, tip=u*u;
    const float arch=1.48f*tip+.24f*tip*tip;
    const float profile=std::sin(chord*3.14159265f);
    const float lower=.22f*chord-.055f*profile-.084f*billow;
    const float upper=.355f-.10f*chord+.237f*profile+.124f*billow;
    return {.5f*kSpan*u,(top ? upper : lower)-arch,(chord-.5f)*(3.02f-.54f*tip)+.19f*tip};
}

inline void wing(std::vector<Vertex>& out) {
    MeshBuilder m(out);
    const auto patch=[&](glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d,Surface colour) {
        m.surface=colour;
        m.quad(a,b,c,d,{0,0},{0,1},{1,1},{1,0});
    };
    constexpr int cuts=8, strips=5;
    for (int i=0;i<kCells;++i) {
        const int fromEdge=std::min(i,kCells-i-1);
        const auto fabric=fromEdge==0 ? dark : fromEdge==1 ? blue : fromEdge==2 ? ivory : red;
        const auto skin=[&](int x,int z,bool upper) {
            const float s=float(x)/strips;
            return point(i+s,float(z)/cuts,std::sin(3.14159265f*s)*(1.f-.8f*z/cuts),upper);
        };
        for (int x=0;x<strips;++x) {
            for (int z=0;z<cuts;++z) {
                const auto paint=z==cuts-1 && fromEdge==1 ? dark : fabric;
                patch(skin(x,z,true),skin(x,z+1,true),skin(x+1,z+1,true),skin(x+1,z,true),paint);
                patch(skin(x,z,false),skin(x+1,z,false),skin(x+1,z+1,false),skin(x,z+1,false),paint);
            }
            patch(skin(x,cuts,false),skin(x+1,cuts,false),skin(x+1,cuts,true),skin(x,cuts,true),fabric);
            // Recessed mouth with a light leading lip.
            patch(skin(x,1,false),skin(x,1,true),skin(x+1,1,true),skin(x+1,1,false),dark);
            rod(out,skin(x,0,true),skin(x+1,0,true),.022f,ivory);
        }
        for (int z=0;z<cuts;++z) {
            for (int x:{0,strips}) {
                const auto a=skin(x,z,false), b=skin(x,z+1,false), c=skin(x,z+1,true), d=skin(x,z,true);
                if (x==0) patch(a,b,c,d,fabric);
                else patch(d,c,b,a,fabric);
            }
            if (i==0) rod(out,skin(0,z,false),skin(0,z+1,false),.012f,dark);
            rod(out,skin(strips,z,false),skin(strips,z+1,false),.012f,dark);
        }
        rod(out,skin(0,cuts,false),skin(strips,cuts,false),.014f,dark);
    }
}

inline void pack(std::vector<Vertex>& out) {
    MeshBuilder m(out);
    m.surface=dark;
    m.box({0,0,.19f},{.175f,.258f,.084f});
    m.surface={Material::Cloth,{.107f,.14f,.16f}};
    m.box({0,.028f,.271f},{.154f,.185f,.034f});
    m.surface=red;
    m.box({0,.105f,.308f},{.15f,.018f,.006f});
    for (float side:{-1.f,1.f}) {
        const float x=side*.128f;
        rod(out,{x,-.21f,.31f},{x,.236f,.31f},.018f,dark);
        rod(out,{x,.201f,.23f},{x,.265f,-.062f},.027f,dark);
        rod(out,{x,.265f,-.062f},{x,-.14f,-.17f},.024f,dark);
        rod(out,{x,-.14f,-.17f},{x,-.21f,.19f},.026f,dark);
        m.surface={Material::Aluminum,{.69f,.70f,.68f}};
        m.box({x,-.102f,.333f},{.026f,.03f,.006f});
    }
}
}
