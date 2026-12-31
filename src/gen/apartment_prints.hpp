#pragma once

#include "gen/interior.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen::apartments {

// A small relief print, hung only on the corridor wall. Faces in the
// frame carry the artwork without adding dozens of collision boxes.
inline void landscape(MeshBuilder& m,const Frame& f,std::uint64_t seed) {
    struct Palette { glm::vec3 sky,sun,hills,water,shore; };
    constexpr Palette colors[]{
        {{.97f,.61f,.41f},{1,.89f,.52f},{.42f,.31f,.42f},{.18f,.42f,.523f},{.06f,.18f,.27f}},
        {{.52f,.768f,.83f},{1,.876f,.61f},{.225f,.468f,.461f},{.296f,.57f,.62f},{.051f,.232f,.215f}},
        {{.303f,.353f,.576f},{.937f,.911f,.83f},{.222f,.225f,.393f},{.313f,.36f,.51f},{.11f,.142f,.249f}}
    };
    Rng r(seed);
    const auto& c=r.pick(colors);
    const auto ink=[&](glm::vec3 tint) { m.surface={Material::TrimPaint,tint}; };
    const auto tri=[&](glm::vec2 a,glm::vec2 b,glm::vec2 d,float z) {
        m.tri(f.at(a.x,a.y,z),f.at(b.x,b.y,z),f.at(d.x,d.y,z),a,b,d);
    };
    ink(r.chance(.5f) ? glm::vec3(.195f,.108f,.067f) : glm::vec3(.068f,.088f,.101f));
    m.block(f,{{-.5f,-.336f},{.5f,.336f}},.057f,.096f,kNoBack);
    ink({.961f,.934f,.844f});
    m.face(f,{{-.471f,-.307f},{.471f,.307f}},.101f);
    ink(c.sky);
    m.face(f,{{-.426f,-.263f},{.426f,.263f}},.106f);
    const glm::vec2 light{r.uniform(-.255f,.267f),r.uniform(.064f,.162f)};
    ink(c.sun);
    const auto rim=[&](int i) {
        const float a=i*.392699082f;
        return light+glm::vec2(std::cos(a),std::sin(a))*.079f;
    };
    for (int i=0;i<16;++i) tri(light,rim(i),rim(i+1),.111f);
    ink(c.hills);
    tri({-.426f,-.089f},{.286f,-.089f},{-.426f,r.uniform(.026f,.16f)},.116f);
    tri({-.361f,-.089f},{.426f,-.089f},{.426f,r.uniform(.073f,.14f)},.117f);
    ink(c.water);
    m.face(f,{{-.426f,-.263f},{.426f,-.037f}},.122f);
    ink(c.sun);
    for (int j=0;j<5;++j) {
        const float u=light.x+r.uniform(-.032f,.032f),v=-.058f-.031f*j;
        const float width=r.uniform(.037f,.086f);
        m.face(f,{{u-width,v},{u+width,v+.012f}},.127f);
    }
    ink(c.shore);
    tri({-.426f,-.263f},{.224f,-.263f},{-.426f,-.153f},.132f);
    tri({-.048f,-.263f},{.426f,-.263f},{.426f,-.203f},.133f);
    const float u=light.x>0 ? -.152f : .152f;
    tri({u-.083f,-.097f},{u,-.132f},{u+.065f,-.097f},.135f);
    ink({.991f,.97f,.905f});
    tri({u-.068f,-.084f},{u,-.084f},{u,.059f},.137f);
}

// Try the longer section of wall first. A cupboard, mirror or high
// bookcase reserves its whole frontage, even if it is not solid.
inline int prints(MeshBuilder& m,const InteriorLayout& layout,float base,std::uint64_t seed) {
    int count=0;
    for (const auto& room:layout.rooms) {
        if (!room.unit || room.use!=RoomUse::Living) continue;
        const auto& u=layout.units[room.unit-1];
        const float sign=u.bounds.centre().x<u.entry.x ? -1.f : 1.f;
        const auto x=u.entry.x;
        const auto end=room.bounds.max.y-u.entry.y;
        const auto start=u.entry.y-room.bounds.min.y;
        for (const float dir:{end>start ? 1.f : -1.f,end>start ? -1.f : 1.f}) {
            const float available=(dir>0 ? end : start)-.91f;
            if (available<.816f) continue;
            const float width=std::min(1.48f,available);
            const float z=u.entry.y+dir*(.748f+available*.5f);
            const float half=.507f*width;
            const auto occupied=[&](const auto& part) {
                if (part.hi.y<base+1.302f || part.lo.y>base+2.356f) return false;
                if (part.lo.z>z+half || part.hi.z<z-half) return false;
                const float a=(part.lo.x-x)*sign,b=(part.hi.x-x)*sign;
                return std::max(a,b)>.107f && std::min(a,b)<.16f;
            };
            if (std::any_of(layout.parts.begin(),layout.parts.end(),occupied)) continue;
            const Frame f{{x,base+1.831f,z},{0,0,-sign*width},{0,width,0},{sign,0,0}};
            landscape(m,f,rng::hash(seed,room.unit));
            ++count;
            break;
        }
    }
    return count;
}

}
