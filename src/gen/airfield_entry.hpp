#pragma once

#include "gen/airfield_letters.hpp"
#include "gen/terminal.hpp"

namespace gen::airside {

constexpr Surface khaki{Material::TrimPaint,{.19f,.237f,.176f}};
constexpr Surface navy{Material::TrimPaint,{.037f,.132f,.243f}};
constexpr Surface orange{Material::TrimPaint,{.87f,.227f,.037f}};
constexpr Surface redLamp{Material::Lamp,{1.44f,.083f,.028f}};
constexpr Surface amberLamp{Material::Lamp,{1.34f,.66f,.135f}};
constexpr Surface limeLamp{Material::Lamp,{.41f,1.27f,.613f}};

// Gate panels are separate from the breakable chain-link fence. Both the
// mesh and collision world assign each monument by its own centre.
template<class Visit>
inline void pylons(const town::Airfield& a,Visit visit) {
    if (!a.military && !town::largeAirport(a)) return;
    for (float end:{-1.f,1.f})
        visit(glm::vec3{float(town::kGateU)+end*10.74f,2.155f,float(a.apronTo())+11.79f},
              glm::vec3{1.462f,2.18f,.367f});
}

inline void gateSign(MeshBuilder& m,const town::Airfield& a,glm::vec3 at,glm::vec3 half,int lod) {
    using namespace terminal;
    const auto trim=a.military ? khaki : navy;
    const auto mark=a.military ? orange : yellow;
    const bool mirror=air_sign::reversed(a);
    const auto base=at-glm::vec3{0,half.y,0};
    m.surface=concrete;
    m.box(base+glm::vec3{0,.272f,0},{half.x,.272f,half.z},kNoBottom);
    m.surface=trim;
    m.box(base+glm::vec3{0,2.451f,0},{1.395f,1.912f,.299f},kNoBottom);
    m.surface=mark;
    m.box(base+glm::vec3{0,4.234f,0},{half.x,.093f,.357f});
    if (lod>=2) return;
    for (float side:{-1.f,1.f}) {
        const Frame f{base,{side,0,0},{0,1,0},{0,0,side}};
        m.surface=steel;
        m.face(f,{{-1.397f,.549f},{1.397f,1.483f}},.311f);
        m.surface=light;
        if (side<0) {
            lettering::text(m,f,0,2.196f,.319f,"EXIT",.616f,mirror);
            m.surface=amberLamp;
        } else {
            lettering::text(m,f,0,2.196f,.319f,a.military ? "AIR BASE" : "AIRPORT",.411f,mirror);
            m.surface=limeLamp;
        }
        m.face(f,{{-1.317f,1.513f},{1.317f,1.597f}},.32f);
        m.surface=light;
        if (a.military) {
            for (float sign:{-1.f,1.f}) for (int i=0;i<3;++i) {
                const float y=2.741f+.311f*i;
                const auto left=f.at(0,y,.32f),right=f.at(sign*(.69f+.18f*i),y+.235f,.32f);
                const auto u=(right-left)*(.5f*sign);
                m.quad((left+right)*.5f,u,{0,.079f,0});
            }
        } else air_sign::plane(m,f,0,3.257f,.32f,1.397f);
        if (lod) continue;
        // The terminal is always in the negative local runway direction.
        // Mirroring its lettering must not reverse the physical arrow.
        m.surface=mark;
        if (side>0 && !a.military) {
            lettering::text(m,f,.331f,.989f,.324f,"TERMINAL",.295f,mirror);
            m.face(f,{{-.978f,.958f},{-.644f,1.04f}},.336f);
            m.tri(f.at(-1.215f,.997f,.336f),f.at(-.954f,.783f,.336f),f.at(-.954f,1.219f,.336f),
                  {0,0},{.26f,-.21f},{.26f,.21f});
        } else {
            lettering::text(m,f,0,.996f,.324f,side>0 ? "ENTRY" : "ROAD",.387f,mirror);
        }
        m.surface=silver;
        for (float x:{-1.377f,1.377f})
            m.block(f,{{x-.033f,.553f},{x+.033f,4.138f}},.259f,.341f);
        m.surface=steel;
        m.block(f,{{-1.153f,4.049f},{1.153f,4.162f}},.275f,.484f);
        m.surface=light;
        m.quad(f.at(0,4.038f,.406f),f.right*1.011f,f.out*.059f);
        m.surface=mark;
        for (int i=-4;i<=4;++i)
            m.quad(f.at(.295f*i,.247f,.379f),f.right*.067f,f.right*.092f+f.up*.188f);
    }
}

// Painted lines are clipped by the same cells as the apron. Keep the
// crossings west of the control tower and the car bays east of the carts.
template<class Ctx>
inline void markings(const Ctx& c) {
    const auto& a=c.a;
    const double back=a.apronTo();
    if (town::largeAirport(a)) {
        for (auto span:{glm::dvec2(-54.,-22.),glm::dvec2(-14.,19.)}) {
            c.paint(span.x,span.y,back-12.,back-11.771,terminal::yellow);
            for (double x=span.x;x+2.6<span.y;x+=5.)
                c.paint(x,x+2.6,back-5.67,back-5.49);
        }
        for (int i=0;i<9;++i) {
            const double x=-21.7+.85*i;
            c.paint(x,x+.538,back-11.94,back-2.013);
        }
    }
    if (!town::largeAirport(a) && !a.military) return;
    c.paint(64.,76.,back-10.14,back-9.78);
    for (int i=0;i<7;++i) {
        const double z=back-15.56-i*5.2;
        c.paint(69.898,70.102,z,z+2.6);
        for (double x:{63.78,76.22}) c.paint(x-.071,x+.071,z,z+4.72,terminal::yellow);
    }
    for (double z:{back-7.72,back-21.54}) {
        c.paint(82.,109.36,z,z+.146);
        for (int i=0;i<10;++i) {
            const double x=82.+3.024*i;
            c.paint(x,x+.144,z+.146,z+5.614);
        }
    }
}

} // namespace gen::airside
