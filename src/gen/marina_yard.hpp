#pragma once

#include "gen/boat.hpp"
#include "gen/marina_pier.hpp"
#include "gen/quay_markings.hpp"

namespace gen::pontoon {

inline void pennants(MeshBuilder& m,const Frame& f,float w,float y) {
    constexpr Surface flags[]{cream,blue,quay::amber,red};
    const int n=std::max(5,int(w/.47f));
    const auto at=[&](float i) {
        const float u=2.f*i/n-1.f;
        return f.at(w*u,y-.334f*(1.f-u*u),.579f+.274f*(1.f-u*u));
    };
    for (int i=0;i<n;++i) {
        const auto a=at(i), b=at(i+1.f);
        m.surface=rope;
        m.quad((a+b)*.5f,(b-a)*.5f,f.up*.018f);
        const auto c=(a+b)*.5f-f.up*.577f+f.out*(i%2 ? .184f : -.143f);
        m.surface={Material::Cloth,flags[(i+i/5)%4].tint};
        m.tri(a,c,b,{0,0},{.5f,1},{1,0});
        m.tri(a,b,c,{0,0},{1,0},{.5f,1});
    }
}

inline void office(const auto& s,float u,float y,float v,float w,float d,float h,bool marine) {
    using namespace quay;
    const auto base=glm::vec3{u,y,v};
    const Frame f{{u,y,v+d}};
    const auto trim=marine ? blue : red;
    const Surface wall{Material::Clapboard,marine ? glm::vec3(.785f,.871f,.876f) : glm::vec3(.899f,.733f,.488f)};
    s.box(base+glm::vec3{0,h*.5f,0},{w,h*.5f,d},wall);
    s.box(f.at(0,3.319f,.941f),{w-.613f,.132f,.971f},trim);
    s.part(base,[&](MeshBuilder& m) {
        m.surface={Material::StandingSeam,marine ? glm::vec3(.218f,.323f,.354f):glm::vec3(.624f,.264f,.149f)};
        if (s.lod<2) m.roofTrim=cream;
        m.hipRoof({u-w,v-d},{u+w,v+d},y+h,1.861f,.531f);
        m.surface=trim;
        m.block(f,{{-3.675f,h-.568f},{3.675f,h+.592f}},0,.719f,kAllFaces);
        m.surface=lamp;
        lettering::text(m,f,0,h,.769f,marine ? "MARINA" : "OFFICE",.794f,false);
        m.surface=glass;
        m.face(f,{{-w+.983f,1.034f},{w-.983f,2.973f}},.022f);
        m.surface=trim;
        m.block(f,{{-1.189f,.039f},{1.189f,3.126f}},0,.123f);
        if (s.lod>=2) return;
        for (float end:{-1.f,1.f}) {
            const float p=end*.56f;
            m.surface=glass;
            m.face(f,{{p-.498f,.664f},{p+.498f,2.919f}},.148f);
            m.surface=cream;
            m.block(f,{{p-.079f,1.158f},{p+.079f,1.344f}},.133f,.217f);
            const Frame side{base,-end*f.out,f.up,end*f.right};
            m.surface=trim;
            m.block(side,{{-d,.018f},{d,.881f}},w,w+.042f);
            for (float x:{-.59f,-.21f,.21f,.59f}) {
                m.surface=cream;
                m.block(side,{{x*d-.931f,1.317f},{x*d+.931f,2.993f}},w,w+.089f);
                m.surface=glass;
                m.face(side,{{x*d-.831f,1.417f},{x*d+.831f,2.893f}},w+.116f);
            }
            m.surface=trim;
            const float x=end*(w-.214f);
            m.block(f,{{x-.107f,.029f},{x+.107f,h}},0,.121f);
            const float pitch=(w-2.16f)/4.f;
            for (int i=0;i<5;++i) {
                const float a=end*(1.17f+pitch*i);
                m.block(f,{{a-.074f,.951f},{a+.074f,3.07f}},0,.121f);
            }
            m.surface=cream;
            m.block(f,{{x-.385f,h-.513f},{x+.385f,h-.061f}},.073f,.232f);
        }
        m.surface=trim;
        m.block(f,{{-w+.769f,.897f},{w-.769f,1.071f}},.017f,.193f);
        m.surface=lamp;
        m.quad(f.at(0,3.169f,1.402f),f.right*1.551f,f.out*.09f);
        if (s.lod) return;
        const int n=int(w*1.7f);
        const float step=(2*w-1.366f)/n;
        for (int i=0;i<n;++i) {
            const float a=-w+.683f+i*step;
            m.surface=i%2==0 ? cream : trim;
            m.beam(f.at(a,3.351f,1.899f),f.at(a,2.895f,2.661f),f.right*step,f.up*.091f);
            m.block(f,{{a,2.702f},{a+step,2.941f}},2.637f,2.717f,kFront|kBottom|kBack);
        }
    });
}

inline void boatYard(const auto& s,float y) {
    using namespace quay;
    const Frame f{{-54.f,y,-32.f}};
    const Surface wall{Material::Clapboard,{.351f,.553f,.59f}};
    s.box(f.at(0,3.25f,-12.f),{18,3.25f,12},wall);
    s.part(f.at(0,0,-12.f),[&](MeshBuilder& m) {
        m.surface={Material::StandingSeam,{.245f,.329f,.36f}};
        if (s.lod<2) m.roofTrim=cream;
        m.gableRoof({-72.f,-56.f},{-36.f,-32.f},y+6.5f,3.884f,false,.471f,&wall);
        m.surface=blue;
        m.block(f,{{-5.602f,7.043f},{5.602f,8.819f}},.003f,.191f);
        m.surface=cream;
        lettering::text(m,f,0,7.917f,.228f,"BOAT YARD",1.226f,false);
        for (int i=0;i<4;++i)
            loadingBay(m,f,(i-1.5f)*8.295f,i+1,blue,s.lod);
        if (s.lod>=2) return;
        m.surface=cream;
        m.block(f,{{-18.f,6.195f},{18.f,6.523f}},0,.211f);
        for (float end:{-1.f,1.f}) {
            const Frame side{f.at(end*18.f,0,-12.f),-end*f.out,f.up,end*f.right};
            m.surface=cream;
            m.block(side,{{-12,3.139f},{12,5.651f}},0,.112f);
            for (int i=-4;i<=4;++i) {
                const float x=i*2.568f;
                m.surface=glass;
                m.face(side,{{x-1.177f,3.358f},{x+1.177f,5.448f}},.14f);
            }
            m.surface=cream;
            const float x=end*17.794f;
            m.block(f,{{x-.181f,.031f},{x+.181f,6.243f}},0,.172f);
            m.block(f,{{x-.052f,6.195f},{x+.052f,6.267f}},.139f,.644f,kAllFaces);
        }
        if (!s.lod) pennants(m,f,17.796f,6.244f);
    });
}

inline void quayLamp(const auto& s,float x,float y) {
    using namespace quay;
    s.box({x,y+.224f,-3.75f},{.276f,.224f,.276f},concrete);
    s.box({x,y+2.768f,-3.75f},{.073f,2.33f,.073f},blue);
    s.part({x,y,-3.75f},[&](MeshBuilder& m) {
        m.surface=steel;
        m.beam({x-.064f,y+4.519f,-3.77f},{x-.064f,y+5.774f,-2.636f},{.128f,0,0},{0,.136f,0});
        m.surface=blue;
        m.box({x,y+5.821f,-2.453f},{.346f,.085f,.393f});
        m.surface=lamp;
        m.box({x,y+5.668f,-2.453f},{.289f,.085f,.339f},kAllFaces&~kTop);
    });
}

inline void yard(const auto& s,float y,std::uint64_t seed) {
    using namespace quay;
    boatYard(s,y);
    office(s,-19,y,-37,9.5f,7.1f,4.2f,true);
    office(s,52,y,-25,8.3f,6.5f,4.8f,false);
    for (int i=0;i<4;++i) {
        const float u=16.f+9.5f*i;
        for (float z:{-46.f,-40.f}) for (float side:{-1.f,1.f}) {
            const glm::vec3 at{u+side*1.201f,y,z};
            s.box(at+glm::vec3{0,.486f,0},{.111f,.486f,.183f},red);
            s.part(at,[&](MeshBuilder& m) {
                m.surface=blue;
                m.beam(at+glm::vec3{-.053f,.819f,-.143f},at+glm::vec3{-.584f*side,1.953f,-.143f},
                       {.184f,0,0},{0,0,.286f});
            });
        }
        s.boat({u,y+2.25f,-43.f},BoatKind::Sail,false,rng::hash(seed,0xA6D,i));
    }
    for (float x:{-72.f,-35.f,-9.f,9.f,35.f,72.f}) quayLamp(s,x,y);
    if (s.lod>=2) return;
    for (float x:{-4.763f,4.763f}) strip(s,{x,y+.024f,-36.95f},.104f,26.296f,cream);
    for (int i=-4;i<=4;++i) strip(s,{-19.f+i*2.784f,y+.023f,-22.54f},.061f,2.781f,cream);
    for (int i=-5;i<=5;++i) strip(s,{52.f+i*2.751f,y+.023f,-11.019f},.061f,2.781f,cream);
}

} // namespace gen::pontoon
