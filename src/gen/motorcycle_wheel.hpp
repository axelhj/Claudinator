#pragma once

#include "gen/car.hpp"
#include "gen/sport_bike.hpp"

namespace gen::bike::detail {

using study::dark;
using study::gold;
using study::pi;
using study::steel;

constexpr Surface black{Material::Rubber,{.055f,.059f,.061f}};
constexpr Surface alloy{Material::Aluminum,{.38f,.405f,.433f}};
constexpr Surface bronze{Material::Aluminum,{.69f,.448f,.24f}};
constexpr Surface red{Material::TrimPaint,{.88f,.032f,.012f}};

// Revolve a shaft about its own axis. Short shafts double as the fasteners
// and collars on the fork, engine and brake carriers.
inline void shaft(Out& out, glm::vec3 a, glm::vec3 b, float radius, Surface finish, int sides=12) {
    const auto z=glm::normalize(b-a);
    const auto x=glm::normalize(glm::cross(std::abs(z.y)<.9f ? glm::vec3(0,1,0) : glm::vec3(0,0,1),z));
    const glm::mat3 frame(x,glm::cross(z,x),z);
    const auto start=out.size();
    tube(out,{{0,0,radius,radius},{glm::distance(a,b),0,radius,radius}},finish,sides);
    for (auto k=start;k<out.size();++k) {
        auto& v=out[k];
        v.pos=a+frame*v.pos;
        v.normal=frame*v.normal;
    }
}

inline glm::vec3 radial(float angle) { return {0,std::cos(angle),std::sin(angle)}; }

// A closed annular section, with the interior of the rim or rotor left open.
inline void annulus(Out& out, glm::vec3 hub, float radius, float inside, float half, Surface finish) {
    const glm::vec3 offset(half,0,0);
    for (int i=0;i<64;++i) {
        const auto a=radial(2*pi*i/64),b=radial(2*pi*(i+1)/64);
        const auto centre=hub+(radius+inside)*.25f*(a+b);
        const auto face=[&](glm::vec3 p,glm::vec3 q,glm::vec3 r,glm::vec3 s) {
            tri(out,p,q,r,centre,finish);
            tri(out,r,s,p,centre,finish);
        };
        for (auto r : {inside,radius})
            face(hub+a*r-offset,hub+b*r-offset,hub+b*r+offset,hub+a*r+offset);
        for (float sign : {-1.f,1.f}) {
            const auto o=hub+sign*offset;
            face(o+a*inside,o+b*inside,o+b*radius,o+a*radius);
        }
    }
}

inline void tyre(Out& out, glm::vec3 hub, float width) {
    // Rounded crown and vertical sidewalls on either side of the wheel.
    constexpr float height=.063f, r=.335f-height;
    constexpr int n=80,m=20;
    const auto point=[&](float a,float b,float depth) {
        const auto side=glm::vec3(std::sin(b),0,0);
        const auto up=radial(a)*std::cos(b);
        const auto normal=glm::normalize(side/width+up/height);
        return Vertex{hub+radial(a)*r+width*side+height*up+depth*normal,
                      normal,{a,b},study::tire.tint,std::uint32_t(Material::Rubber),0};
    };
    for (int i=0;i<n;++i) {
        const float a=2*pi*i/n, b=2*pi*(i+1)/n;
        for (int j=0;j<m;++j) {
            const float p=2*pi*j/m,q=2*pi*(j+1)/m;
            const auto v=point(a,p,0),w=point(b,p,0),x=point(b,q,0),y=point(a,q,0);
            out.insert(out.end(),{v,w,x,v,x,y});
        }
        // Diagonal tread cuts sweep outwards from a solid centre strip.
        if (i%2) continue;
        for (float side : {-1.f,1.f}) {
            const auto edge=[&](int k,float da) {
                const float t=k/5.f;
                return point(a+.12f*t*t+da,side*(.10f+1.12f*t),.0011f).pos;
            };
            for (int k=0;k<5;++k) {
                const auto p=edge(k,0),q=edge(k,.017f),r=edge(k+1,.017f),s=edge(k+1,0);
                const auto centre=hub+radial(a+.06f)*.27f;
                tri(out,p,q,r,centre,black);
                tri(out,r,s,p,centre,black);
            }
        }
    }
}

inline void disc(Out& out, glm::vec3 hub, float side, bool rear) {
    const float r=rear ? .125f : .152f;
    const glm::vec3 face(side*.0045f,0,0);
    annulus(out,hub,r,r-.044f,.004f,steel);
    for (int i=0;i<8;++i) {
        const float a=i*2*pi/8;
        rod(out,hub+.029f*radial(a),hub+(r-.03f)*radial(a+.25f),.012f,alloy);
        const auto pin=hub+(r-.035f)*radial(a+.25f);
        shaft(out,pin+.8f*face,pin+face*2.35f,.008f,bronze,8);
        for (int j=0;j<4;++j) {
            const auto hole=hub+(r-(j%2 ? .01f : .021f))*radial(a+.193f*j);
            shaft(out,hole+.8f*face,hole+face*1.1f,.004f,dark,6);
        }
    }
}

inline void wheel(Out& out, Model model, glm::vec3 hub, bool rear) {
    const bool super=model==Model::SuperBike,low=model==Model::CruiserBike;
    const float width=rear ? (super ? .095f : low ? .091f : .079f) : .064f;
    const float inner=.213f;
    tyre(out,hub,width);
    annulus(out,hub,.237f,inner,width*.68f,low ? steel : dark);
    study::axle(out,hub,.049f,.084f,alloy);
    study::axle(out,hub,.03f,.136f,steel);
    for (float side : {-1.f,1.f}) {
        const glm::vec3 x(side,0,0);
        annulus(out,hub+x*(width*.69f),.235f,.229f,.002f,super ? red : steel);
        shaft(out,hub+x*.128f,hub+x*.148f,.021f,alloy,6);
        const int n=super ? 7 : 20;
        for (int i=0;i<n;++i) {
            const float a=i*2*pi/n;
            if (super) {
                const auto knuckle=hub+radial(a)*.104f;
                if (side>0) rod(out,hub+radial(a)*.035f,knuckle,.018f,dark);
                rod(out,knuckle,hub+radial(a+side*.21f)*.222f+x*.019f,.012f,dark);
            } else {
                const auto end=hub+radial(a+side*.27f)*inner+x*.012f;
                shaft(out,hub+x*.037f+radial(a)*.04f,end,.0029f,steel,6);
                shaft(out,end-.011f*radial(a),end+.003f*radial(a),.005f,bronze,6);
            }
        }
        if (!rear || side>0) disc(out,hub+x*.074f,side,rear);
        else {
            annulus(out,hub+x*.079f,.119f,.088f,.007f,alloy);
            for (int i=0;i<36;++i) {
                const auto r=radial(i*2*pi/36);
                rod(out,hub+x*.079f+.113f*r,hub+x*.079f+.125f*r,.006f,bronze);
                if (i%6==0) rod(out,hub+x*.078f+.03f*r,hub+x*.078f+.1f*r,.013f,alloy);
            }
        }
    }
}

}
