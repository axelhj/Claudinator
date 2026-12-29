#pragma once
#include "gen/car_fascia.hpp"
#include "gen/shapes.hpp"

namespace gen::car_detail {

// Low two-seater with a long bonnet. The virtual roof profile locates
// the seat and eye, only the windscreen occupies the upper hull.
inline Shape roadsterShape() {
    Shape s{4.19f,1.73f,.325f,2.44f,.24f,.77f,.895f,.818f,.69f,.375f,-.79f,-.91f,1.39f};
    s.openTop=true;
    s.rearGlass=false;
    s.endRound=.384f;
    return s;
}

// A rolled rim with two crossed sets of wire spokes and a central spinner.
inline void roadsterWheel(MeshBuilder& m,glm::vec3 c,float side) {
    constexpr int n=28;
    const auto at=[&](float i,float radius,float depth) {
        const float angle=side*i*2.f*std::numbers::pi_v<float>/n;
        return c+glm::vec3(side*depth,radius*std::cos(angle),radius*std::sin(angle));
    };
    m.surface=kMetal;
    for (int i=0;i<n;++i) {
        const auto annulus=[&](float r0,float d0,float r1,float d1) {
            m.quad(at(i,r0,d0),at(i,r1,d1),at(i+1,r1,d1),at(i+1,r0,d0),{0,0},{1,0},{1,1},{0,1});
        };
        annulus(.177f,.002f,.191f,.008f);
        annulus(.191f,.008f,.208f,0.f);
        annulus(.036f,.013f,.057f,.003f);
        m.tri(c+glm::vec3(.024f*side,0,0),at(i,.036f,.013f),at(i+1,.036f,.013f),{.5f,.5f},{0,0},{1,0});
        for (float j:{-1.f,1.f}) {
            float a=i-.9f*j,b=i+.68f*j;
            const float hub=.007f+j*.002f, rim=.004f+j*.002f;
            m.quad(at(a-.24f,.05f,hub),at(b-.076f,.18f,rim),
                   at(b+.076f,.18f,rim),at(a+.24f,.05f,hub),{0,0},{1,0},{1,1},{0,1});
        }
    }
}

inline void roadsterTrim(MeshBuilder& m,const Shape& s,int lod,const DoorSplit* doors,bool interior) {
    constexpr Surface ivory{Material::Lamp,{1.14f,1.04f,.78f}}, ruby{Material::Lamp,{1.2f,.018f,.006f}};
    constexpr Surface amber{Material::Lamp,{1.15f,.34f,.018f}}, leather{Material::TrimPaint,{.24f,.088f,.032f}};
    auto& out=m.vertices();
    const float half=.5f*s.width;
    const auto span=doorSpan(s);
    // A lightly bowed chrome-framed screen, complete with the lower rubber seal.
    const int count=lod ? 4 : 12;
    const auto edge=[&](int i,bool top) {
        const float u=2.f*i/count-1.f;
        return glm::vec3((top ? .63f : .72f)*u,top ? s.roof-.014f-.025f*u*u : s.belt,
                         (top ? s.roofFront : s.wsBase)+.073f*(1.f-u*u));
    };
    for (int i=0;i<count;++i) {
        const auto a=edge(i,false),b=edge(i+1,false),c=edge(i+1,true),d=edge(i,true);
        m.surface=interior ? kClearGlass : kGlass;
        m.windowId=interior ? 1u : 0u;
        m.quad(a,b,c,d,{0,0},{1,0},{1,1},{0,1});
        m.windowId=0;
        rod(out,d,c,.025f,kMetal);
        // Each rubber seal section ends at the next screen vertex.
        const glm::vec3 y(0,.032f,0),z(0,0,.032f);
        hexa(out,{a-y-z,a+y-z,a+y+z,a-y+z,b-y-z,b+y-z,b+y+z,b-y+z},kRubber);
    }
    for (int i:{0,count}) rod(out,edge(i,false),edge(i,true),.038f,kMetal);
    m.surface=kRubber;
    m.box({0,s.belt-.014f,s.blBase+.031f},{half-.096f,.026f,.049f});
    if (lod) {
        // Leave the cockpit open even on the cheap silhouette.
        m.box({0,s.belt-.13f,(s.wsBase+s.blBase)*.5f},{half-.064f,.12f,(s.wsBase-s.blBase)*.5f});
    }
    for (float side:{-1.f,1.f}) {
        const Fascia nose{m,s,1,side},tail{m,s,-1,side};
        nose.strip(kMetal,0,.427f,.554f,.562f,.122f,.082f,.025f,5,.052f);
        nose.strip(kRubber,0,.411f,.554f,.562f,.106f,.067f,.032f,5);
        nose.lens(kMetal,.606f,.619f,.128f,.042f);
        nose.lens(ivory,.606f,.619f,.109f,.052f);
        tail.lens(kMetal,.619f,.624f,.094f,.045f);
        tail.lens(ruby,.619f,.624f,.08f,.055f);
        for (const auto& face:{nose,tail})
            face.strip(kMetal,0,.793f,.397f,.437f,.039f,.028f,.073f,9,.096f);
        if (lod) continue;
        nose.lens(amber,.616f,.474f,.031f,.058f);
        tail.lens(amber,.469f,.624f,.045f,.055f);
        for (int i=-2;i<=2;++i)
            nose.strip(kMetal,0,.408f,.554f+.033f*i,.562f+.021f*i,.005f,.005f,.04f,4);
        for (int i=0;i<7;++i) {
            const float z=.89f+.049f*i;
            m.surface=kRubber;
            m.box({side*.343f,sectionAt(s,z).top+.002f,z},{.108f,.005f,.009f});
        }
        // Split the padded cockpit rail with the hinged door.
        const auto rail=[&](auto& dst,float from,float to) {
            if (to<=from) return;
            rod(dst,{side*(half-.125f),s.belt,from},{side*(half-.125f),s.belt,to},.051f,leather);
        };
        rail(out,s.blBase,span.from);
        rail(doors ? *doors->out[side>0 ? 0 : 1] : out,span.from,span.to);
        rail(out,span.to,s.wsBase);
        rod(out,{side*.71f,s.belt,.72f},{side*.825f,1.008f,.72f},.018f,kMetal);
        tube(out,{{.678f,1.01f,.064f,.061f,side*.825f},{.72f,1.01f,.065f,.062f,side*.825f},
                  {.766f,1.01f,.018f,.018f,side*.825f}},kMetal,12);
        tail.lens(kRubber,.543f,.298f,.053f,.071f);
    }
}
}
