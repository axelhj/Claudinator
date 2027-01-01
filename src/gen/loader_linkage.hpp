#pragma once

#include "gen/quarry_works.hpp"
#include "gen/wheel_loader.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace gen::loader::link {

using namespace quarry;
constexpr Surface paint{Material::CarPaint};
constexpr Surface cast{Material::TrimPaint,{.17f,.18f,.18f}};
constexpr Surface chrome{Material::Aluminum,{.82f,.85f,.88f}};
constexpr V pivot{0,1.87f,.82f},elbow{0,1.95f,1.84f},pin{0,1.04f,3.04f};
constexpr V pump{0,.97f,.61f},lug{0,1.56f,3.11f};

inline void axle(Works& a,Surface s,V at,float r,float width) {
    const auto begin=a.m.size();
    a.drum(s,{0,-width*.5f,0},r,width);
    for (auto k=begin;k<a.m.size();++k) {
        auto& v=a.m.vertices()[k];
        const auto axis=[](V p){return V(p.y,p.x,-p.z);};
        v.pos=axis(v.pos)+at;
        v.normal=axis(v.normal);
    }
}

// Extrude a plate across the machine. Profiles are drawn looking
// along the axle, in (forward, height) pairs.
inline void plate(Works& a,Surface s,float x,float half,std::initializer_list<glm::vec2> points) {
    a.m.surface=s;
    glm::vec2 mid(0);
    for (auto p:points) mid+=p;
    mid/=float(points.size());
    const auto at=[&](glm::vec2 p,float side){return V(x+half*side,p.y,p.x);};
    auto p=*(points.end()-1);
    for (auto q:points) {
        const auto u=p-mid,v=q-mid;
        auto l=p,r=q;
        if (u.x*v.y-u.y*v.x<0.f) std::swap(l,r);
        a.m.tri(at(mid,-1),at(l,-1),at(r,-1),mid,l,r);
        a.m.tri(at(mid,1),at(r,1),at(l,1),mid,r,l);
        const float d=glm::length(q-p);
        a.m.quad(at(l,1),at(r,1),at(r,-1),at(l,-1),{0,0},{d,0},{d,2*half},{0,2*half});
        p=q;
    }
}

inline void boom(Works& a) {
    axle(a,paint,elbow,.14f,1.46f);
    for (float sign:{-1.f,1.f}) {
        const float x=.692f*sign;
        plate(a,paint,x,.126f,{{.72f,1.95f},{.92f,2.035f},{1.81f,2.18f},{2.04f,2.11f},
              {3.15f,1.14f},{3.07f,.912f},{2.91f,.93f},{1.71f,1.74f},{.79f,1.72f}});
        if (!a.close()) continue;
        for (auto p:{pivot,elbow,pin}) {
            axle(a,paint,p+V(x,0,0),.161f,.31f);
            axle(a,gunmetal,p+V(x,0,0),.117f,.35f);
            axle(a,steel,p+V(x,0,0),.074f,.39f);
        }
        // External wear plates and pairs of clipped hydraulic lines.
        plate(a,paint,x+sign*.13f,.012f,{{2.01f,2.03f},{2.85f,1.30f},{2.85f,1.1f},{1.89f,1.82f}});
        for (float offset:{-.034f,.034f}) {
            const V top(x+offset,2.205f,1.81f);
            a.bar(belt,{x+offset,2.056f,.94f},top,.014f,.014f);
            a.bar(belt,top,{x+offset,2.086f,2.11f},.014f,.014f);
            a.bar(belt,{x+offset,2.086f,2.11f},{x+offset,1.27f,3.04f},.014f,.014f);
        }
        for (float t:{.24f,.68f})
            a.box(steel,{x,2.091f+.149f*t,1.f+.87f*t},{.062f,.024f,.018f});
    }
}

inline void scoop(Works& a) {
    // Roll a sheet around the heel of the bucket. The inside remains
    // open, with separate cheek plates, a wear strip and forged teeth.
    V prev(0,1.66f,3.19f);
    const auto sheet=[&](V end) {
        a.bar(cast,prev,end,1.746f,.044f);
        prev=end;
    };
    sheet({0,1.01f,3.19f});
    constexpr float quarter=std::numbers::pi_v<float>*.5f;
    const int steps=a.close() ? 9 : 3;
    for (int i=1;i<=steps;++i) {
        const float t=quarter*i/steps;
        sheet({0,1.01f-.396f*std::sin(t),3.586f-.396f*std::cos(t)});
    }
    sheet({0,.614f,4.32f});
    a.box(gunmetal,{0,1.71f,3.2f},{1.81f,.069f,.139f});
    a.box(steel,{0,.607f,4.275f},{1.8f,.065f,.081f});
    for (float s:{-1.f,1.f}) {
        const float x=1.746f*s;
        plate(a,gunmetal,x,.053f,{{3.135f,1.73f},{3.42f,1.73f},{4.14f,1.031f},{4.32f,.588f},
            {3.53f,.568f},{3.299f,.666f},{3.14f,.904f}});
        if (!a.close()) continue;
        a.bar(steel,{x,1.73f,3.421f},{x,1.04f,4.14f},.062f,.021f);
        for (float offset:{.68f,.097f})
            plate(a,gunmetal,s*offset,.05f,{{2.915f,1.041f},{3.04f,1.629f},{3.17f,1.67f},
                                           {3.19f,.819f},{3.002f,.879f}});
        for (float z:{3.38f,3.62f,3.88f,4.08f})
            axle(a,steel,{1.802f*s,.809f,z},.038f,.032f);
    }
    if (a.close()) for (int i=-4;i<=4;++i) {
        plate(a,gunmetal,.39f*i,.095f,{{4.122f,.542f},{4.134f,.687f},{4.317f,.69f},
                                        {4.569f,.563f},{4.569f,.527f}});
        a.drum(steel,{.39f*i,.681f,4.224f},.038f,.022f);
    }
}

inline void cylinder(Works& barrel,Works& rod,float x,float length) {
    barrel.drum(paint,{x,0,0},.106f,length);
    barrel.drum(gunmetal,{x,length-.077f,0},.122f,.089f);
    rod.drum(chrome,{x,-length+.068f,0},.064f,length-.068f);
    axle(rod,gunmetal,{x,0,0},.105f,.186f);
    if (!barrel.close()) return;
    axle(barrel,gunmetal,{x,0,0},.14f,.249f);
    barrel.drum(steel,{x,length+.012f,0},.087f,.024f);
    barrel.drum(belt,{x,.06f,0},.116f,.057f);
    barrel.drum(gunmetal,{x,.032f,.125f},.018f,length-.13f);
    for (float y:{.051f,length-.109f})
        barrel.bar(steel,{x,y,.083f},{x,y,.147f},.026f,.027f);
    axle(rod,steel,{x,0,0},.059f,.218f);
}

}
