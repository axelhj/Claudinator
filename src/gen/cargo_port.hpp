#pragma once

#include "gen/boat.hpp"
#include "mesh.hpp"
#include "rng.hpp"

namespace gen::cargo {

constexpr Surface steel{Material::TrimPaint,{.14f,.22f,.26f}};
constexpr Surface ivory{Material::TrimPaint,{.86f,.86f,.78f}};
constexpr Surface warning{Material::TrimPaint,{1.f,.63f,.08f}};
constexpr Surface rubber{Material::Rubber,{.12f,.13f,.15f}};
constexpr Surface glass{Material::Glass,{.20f,.38f,.46f}};
constexpr Surface road{Material::Asphalt,{.60f,.61f,.63f}};
constexpr glm::vec3 colours[]={{.57f,.12f,.07f},{.80f,.29f,.08f},{.16f,.31f,.45f},{.15f,.34f,.29f},
                                {.65f,.54f,.31f},{.74f,.74f,.67f},{.15f,.43f,.50f},{.33f,.21f,.19f}};

inline void girder(MeshBuilder& m,glm::vec3 a,glm::vec3 b,float width) {
    const auto axis=glm::normalize(b-a);
    const auto up=std::abs(axis.y)>.9f ? glm::vec3(1,0,0) : glm::vec3(0,1,0);
    const auto u=width*glm::normalize(glm::cross(axis,up)), v=glm::cross(axis,u);
    m.beam(a-.5f*(u+v),b-.5f*(u+v),u,v);
}

// A rail-mounted portal straddles the truck lanes. The waterside stays
// carry the cantilever over the vessel, clear of the bridge and funnel.
inline void gantry(const auto& s,float x,float y,Surface paint,bool lifting) {
    const float z= lifting ? 68.f : 17.f;
    for (float side : {-1.f,1.f}) {
        for (float rail : {5.f,42.f}) {
            const float foot=x+11.f*side;
            s.box({foot,y+1.f,rail},{3.55f,1.f,1.42f},steel);
            s.box({foot,y+15.f,rail},{1.05f,14.f,1.17f},paint);
            if (s.lod<2) s.box({foot,y+3.f,rail},{1.11f,1.2f,1.23f},warning,false);
        }
        s.box({x+11.f*side,y+12.f,23.5f},{.8f,.9f,18.5f},paint);
        s.box({x+5.f*side,y+37.f,36.f},{.84f,1.35f,65.f},paint);
    }
    for (float rail : {5.f,42.f}) s.box({x,y+29.f,rail},{12.25f,1.35f,1.28f},paint);
    s.box({x,y+40.5f,-17.f},{6.7f,3.3f,8.f},{Material::CorrugatedSteel,ivory.tint});
    s.box({x,y+38.5f,z},{6.f,1.42f,3.4f},steel);
    s.box({x+4.4f,y+34.4f,z},{1.56f,1.72f,2.1f},glass);
    s.box({x+4.4f,y+32.7f,z},{1.71f,.22f,2.26f},warning);
    const float lift=lifting ? 21.f : 28.f;
    s.box({x,y+lift,z},{6.2f,.47f,1.55f},warning);
    if (lifting) s.box({x,y+lift-1.77f,z},{6.04f,1.29f,1.22f},
                       {Material::CorrugatedSteel,{.64f,.19f,.065f}});
    s.part({x,y,18.f},[&](MeshBuilder& m) {
        for (float side : {-1.f,1.f}) {
            const auto peak=glm::vec3(x+5.f*side,y+64.f,36.f);
            m.surface=paint;
            for (float rail : {5.f,42.f}) {
                const auto shoulder=glm::vec3(x+5.f*side,y+37.f,rail);
                girder(m,{x+11.f*side,y+28.f,rail},shoulder,1.72f);
                girder(m,shoulder,peak,1.23f);
                girder(m,{x+11.f*side,y+3.f,rail},{x+11.f*side,y+12.f,23.5f},.58f);
            }
            m.surface=steel;
            for (float end : {-26.f,69.f,99.f})
                girder(m,peak,{x+5.f*side,y+38.f,end},.31f);
            for (float i : {-1.f,1.f}) {
                const float u=x+side*4.77f;
                girder(m,{u,y+lift,z+i},{u,y+37.f,z+i*2.f},.11f);
            }
            if (s.lod<2) {
                m.surface=ivory;
                girder(m,{x+side*6.06f,y+38.65f,-28.f},{x+side*6.06f,y+38.65f,100.f},.25f);
                for (int j=0;j<20;++j) {
                    const float u=x+side*6.f;
                    m.box({u,y+39.2f,-27.f+6.6f*j},{.085f,.53f,.085f});
                }
                m.box({x+side*6.f,y+39.75f,36.f},{.085f,.085f,64.f});
            }
        }
        m.surface=paint;
        m.box({x,y+63.f,36.f},{5.67f,.83f,.85f});
        for (int i=0;i<11;++i) {
            const float a=-29.f+i*11.8f;
            m.box({x,y+37.f,a},{5.f,.65f,.45f});
            if (s.lod<2) girder(m,{x-5.f,y+37.f,a},{x+5.f,y+37.f,a+11.8f},.29f);
        }
    });
}

inline void stacks(const auto& s,float x,float y,float z,std::uint64_t seed) {
    Rng r(seed);
    for (int row=0;row<8;++row) for (int col=0;col<8;++col) {
        const float u=x+(col-3.5f)*12.7f;
        const float v=z+(row-3.5f)*3.1f+(row<4 ? -8.f : 8.f);
        if (!r.chance(.88f)) continue;
        const int tiers=r.range(1,5);
        const auto key=rng::hash(seed,col,row);
        const auto at=glm::vec3(u,y+1.295f*tiers,v);
        if (!s.owns(at)) continue;
        if (s.collision) s.collision->boxes.push_back({s.point(at),{6.05f,1.295f*tiers,1.22f},glm::vec2(s.harbour.sea)});
        s.part(at,[&](MeshBuilder& m) {
            Rng paint(key);
            for (int i=0;i<tiers;++i) {
                const auto tone=colours[paint.below(std::size(colours))];
                const auto c=glm::vec3(u,y+1.295f+2.59f*i,v);
                m.surface={Material::CorrugatedSteel,tone};
                m.box(c,{6.05f,1.29f,1.22f},kNoBottom);
                if (s.lod==0) {
                    m.surface={Material::TrimPaint,.62f*tone};
                    m.box(c+glm::vec3(0,1.21f,0),{6.07f,.075f,1.245f});
                    for (float dz : {-.79f,-.2f,.2f,.79f}) {
                        m.surface=ivory;
                        m.box(c+glm::vec3(6.08f,0,dz),{.027f,1.16f,.032f});
                    }
                    m.surface=steel;
                    m.box(c+glm::vec3(6.075f,0,0),{.025f,1.22f,.028f});
                }
            }
        });
    }
}

// Bunded storage, with individual tanks solid all the way to their lids.
inline void tankFarm(const auto& s,float x,float y) {
    for (float dx : {-54.f,54.f}) s.box({x+dx,y+.58f,-234.f},{.24f,.58f,28.f},steel);
    for (float z : {-206.f,-262.f}) s.box({x,y+.58f,z},{54.f,.58f,.24f},steel);
    for (int i=0;i<4;++i) for (int j=0;j<2;++j) {
        const float h=(i==j ? 15.5f : 12.5f);
        const auto base=glm::vec3(x+(i-1.5f)*26.f,y,-247.f+j*26.f);
        if (s.collision && s.owns(base)) s.collision->posts.push_back({s.point(base),10.75f,h});
        s.part(base,[&](MeshBuilder& m) {
            const int n=s.lod<2 ? 28 : 16;
            m.surface=ivory;
            m.cylinder(base,10.8f,h,n);
            m.surface=steel;
            m.cylinder(base+glm::vec3(0,h,0),10.99f,.4f,n);
            m.cylinder(base+glm::vec3(0,h-2.2f,0),10.84f,.72f,n,false);
            m.surface=warning;
            m.cylinder(base+glm::vec3(0,h+.4f,0),1.1f,.42f,10);
            if (s.lod<2) {
                for (float a : {-.49f,.49f}) m.box(base+glm::vec3(a,h*.5f,11.02f),{.044f,h*.5f+.7f,.06f});
                for (float v=1;v<h+.55f;v+=.48f) m.box(base+glm::vec3(0,v,11.02f),{.5f,.035f,.055f});
            }
        });
    }
}

inline void entrance(const auto& s,float y) {
    s.box({0,y+.016f,-141},{8.f,.016f,125.9f},road,false);
    for (float sign : {-1.f,1.f}) {
        s.box({sign*8.46f,y+3.66f,-249.f},{.68f,3.66f,.78f},steel);
        s.box({sign*12.f,y+1.7f,-249.f},{3.5f,1.7f,4.4f},ivory);
        s.box({sign*12.f,y+2.26f,-249.f},{3.53f,.69f,4.48f},glass,false);
        s.box({sign*12.f,y+3.58f,-249.f},{4.f,.2f,4.8f},steel,false);
        s.box({sign*7.42f,y+.048f,-141},{.11f,.014f,125.f},ivory,false);
    }
    s.box({0,y+7.61f,-249.f},{17.f,.66f,5.1f},steel);
    s.box({0,y+6.88f,-254.f},{8.f,.16f,.23f},warning,false);
    for (int j=0;j<25;++j) s.box({0,y+.05f,-260.f+j*10.f},{.09f,.016f,2.72f},warning,false);
    for (float z : {-193.f,-114.f,-32.f}) for (int i=-5;i<5;++i) {
        const auto c=glm::vec3(84.f*i+42.f,y+.016f,z);
        const float shift=i==0 ? 4.f : i==-1 ? -4.f : 0.f;
        s.box(c+glm::vec3(shift,0,0),{42.f-std::abs(shift),.016f,6.f},road,false);
        for (int j=1;j<=6;++j) {
            const float x=84.f*i+j*12.f;
            if (std::abs(x)>10) s.box({x,y+.048f,z},{3.f,.014f,.11f},ivory,false);
        }
    }
}

} // namespace gen::cargo
