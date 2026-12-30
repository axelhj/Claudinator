#pragma once

#include "gen/intermodal.hpp"
#include "gen/service_letters.hpp"
#include "rng.hpp"

namespace gen::quay {

constexpr Surface concrete{Material::Concrete,{.583f,.566f,.516f}};
constexpr Surface charcoal{Material::TrimPaint,{.059f,.097f,.125f}};
constexpr Surface steel{Material::Aluminum,{.652f,.679f,.667f}};
constexpr Surface amber{Material::TrimPaint,{.999f,.618f,.047f}};
constexpr Surface glass{Material::Glass,{.166f,.317f,.361f}};
constexpr Surface rubber{Material::Rubber,{.109f,.112f,.118f}};
constexpr Surface lamp{Material::Lamp,{1.27f,1.121f,.864f}};

// Stationary chassis. The wheels sit below the container in the same
// single collision envelope as the loading legs and underframe.
inline void wheel(MeshBuilder& m,glm::vec3 centre,int lod) {
    const auto first=m.size();
    m.surface=rubber;
    m.cylinder({0,-.157f,0},.486f,.314f,lod ? 6 : 9);
    if (!lod) {
        m.surface=steel;
        m.cylinder({0,-.176f,0},.221f,.352f,8);
    }
    const auto tilt=[](glm::vec3 p){return glm::vec3(p.y,-p.x,p.z);};
    for (auto k=first;k<m.size();++k) {
        auto& v=m.vertices()[k];
        v.pos=centre+tilt(v.pos);
        v.normal=tilt(v.normal);
    }
}

inline void trailer(const auto& s,glm::vec3 base,std::uint64_t id) {
    if (!s.owns(base)) return;
    if (s.collision) s.collision->boxes.push_back({s.point(base+glm::vec3{0,1.885f,0}),
                                                   {1.237f,1.885f,6.148f},glm::vec2(s.harbour.sea)});
    s.part(base,[&](MeshBuilder& m) {
        const Frame f{base+glm::vec3{0,2.473f,0},{0,0,1},{0,1,0},{-1,0,0}};
        const auto tone=intermodal::colours[id%std::size(intermodal::colours)];
        intermodal::container(m,f,1.295f,1.22f,tone,kFront|kBack|kTop|kRight,id,s.lod);
        m.surface=charcoal;
        m.box(base+glm::vec3{0,1.062f,0},{1.233f,.114f,6.113f});
        if (s.lod>=2) {
            m.box(base+glm::vec3{0,.491f,-4.f},{1.094f,.49f,1.57f},kNoBottom);
            return;
        }
        m.surface=steel;
        m.box(base+glm::vec3{0,.867f,3.669f},{1.129f,.126f,.107f});
        for (float end:{-1.f,1.f}) {
            const float x=end*.858f;
            m.surface=charcoal;
            m.box(base+glm::vec3{x,.493f,3.669f},{.104f,.487f,.097f},kNoBottom);
            m.surface=steel;
            m.box(base+glm::vec3{x,.048f,3.669f},{.179f,.048f,.147f},kNoBottom);
            for (float z:{-5.032f,-3.874f,-2.716f})
                wheel(m,base+glm::vec3{end*.991f,.493f,z},s.lod);
        }
    });
}

inline void loadingBay(MeshBuilder& m,const Frame& f,float u,int n,Surface stripe,int lod) {
    m.surface=charcoal;
    m.block(f,{{u-2.352f,.064f},{u+2.352f,5.51f}},.016f,.221f,kNoBack);
    m.surface=steel;
    m.face(f,{{u-2.188f,.761f},{u+2.188f,5.344f}},.247f);
    if (lod>=2) return;
    m.surface=stripe;
    m.face(f,{{u-2.181f,2.471f},{u+2.181f,3.419f}},.259f);
    m.surface=glass;
    for (int j=-1;j<=1;++j) {
        const float x=u+j*1.243f;
        m.face(f,{{x-.399f,2.652f},{x+.399f,3.238f}},.271f);
    }
    m.surface=amber;
    for (float end:{-1.f,1.f}) {
        const float x=u+end*2.319f;
        m.block(f,{{x-.107f,.029f},{x+.107f,1.487f}},.053f,.292f,kNoBack);
        m.quad(f.at(x,.026f,6.709f),f.right*.059f,-f.out*6.367f);
    }
    if (lod) return;
    m.surface=charcoal;
    for (int j=0;j<7;++j) {
        const float y=.908f+j*.717f;
        if (y>2.471f && y<3.419f) continue;
        m.face(f,{{u-2.182f,y},{u+2.182f,y+.041f}},.267f);
    }
    m.surface=lamp;
    m.block(f,{{u-.79f,5.687f},{u+.79f,5.834f}},0,.225f);
    const char digits[]{char('0'+n/10),char('0'+n%10)};
    m.surface=charcoal;
    m.face(f,{{u+2.513f,4.379f},{u+3.872f,5.38f}},.036f);
    m.surface=intermodal::light;
    lettering::text(m,f,u+3.193f,4.876f,.057f,{digits,2},.697f,false);
    m.surface=rubber;
    for (float end:{-1.f,1.f}) {
        const float x=u+end*1.582f;
        m.block(f,{{x-.341f,.117f},{x+.341f,.801f}},.209f,.336f);
    }
}

// Rows of raised roof lights make the distribution sheds distinct from
// the workshops. Their placement and dimensions are independent of LOD.
inline void roofLight(const auto& s,glm::vec3 at,float half) {
    s.box(at,{half,.723f,2.749f},glass);
    s.part(at,[&](MeshBuilder& m) {
        m.surface=steel;
        m.box(at+glm::vec3{0,.859f,0},{half+.251f,.14f,3.007f});
        if (s.lod>=2) return;
        m.surface=charcoal;
        const auto n=repeatAlong(half*2,4.253f);
        for (int i=0;i<n.count;++i)
            m.box(at+glm::vec3{n.centre(i)-half,0,0},{.097f,.729f,2.803f},kFront|kBack);
    });
}

inline void distribution(const auto& s,float u,float v,float y,float halfW,float halfD,
                         float height,std::uint64_t key) {
    const Frame f{{u,y,v+halfD}};
    const auto bays=repeatAlong(halfW*2-4.f,8.314f);
    const auto stripe=u<0 ? Surface{Material::TrimPaint,{.135f,.318f,.431f}}
                          : Surface{Material::TrimPaint,{.667f,.18f,.077f}};
    const float top=height-.468f;
    s.box(f.at(0,6.42f,1.97f),{halfW-.667f,.237f,1.997f},stripe);
    for (int row=-1;row<=1;++row)
        roofLight(s,{u,y+height+1.059f,v+row*halfD*.621f},halfW-4.162f);
    s.part(f.at(0,0,-halfD),[&](MeshBuilder& m) {
        m.surface=concrete;
        m.face(f,{{-halfW,.012f},{halfW,1.266f}},.019f);
        m.surface=stripe;
        m.face(f,{{-halfW,top-2.556f},{halfW,top}},.041f);
        const char number=char('1'+(u>0 ? 2 : 0)+(std::abs(u)>150 ? 1:0));
        m.surface=intermodal::light;
        lettering::text(m,f,0,top-1.228f,.082f,"CARGO",1.872f,false);
        for (float end:{-1.f,1.f}) {
            const Frame flank{f.at(end*halfW,0,-halfD),-end*f.out,f.up,end*f.right};
            m.surface=stripe;
            m.face(flank,{{-halfD,top-2.556f},{halfD,top}},.043f);
            m.block(flank,{{-3.71f,2.239f},{3.71f,top}},.021f,.211f);
            m.surface=intermodal::light;
            lettering::text(m,flank,0,top*.5f+1.f,.26f,{&number,1},top*.59f,false);
            lettering::text(m,f,end*(halfW-2.617f),top-1.228f,.082f,{&number,1},1.87f,false);
            if (s.lod>=2) continue;
            m.surface=charcoal;
            for (int i=1;i<=5;++i) {
                const float x=halfD*i*.18f*end;
                m.block(flank,{{x-.134f,.055f},{x+.134f,top+.41f}},0,.241f);
            }
        }
        for (int i=0;i<bays.count;++i) {
            const float x=bays.centre(i)-halfW+2.f;
            loadingBay(m,f,x,i+1,stripe,s.lod);
            if (s.lod>=2) continue;
            m.surface=glass;
            m.face(f,{{x-3.073f,6.974f},{x+3.073f,top-2.754f}},.027f);
            if (s.lod) continue;
            m.surface=steel;
            for (float side:{-1.f,1.f})
                m.beam(f.at(x+2.469f*side,top-2.418f,.152f),f.at(x+2.469f*side,6.621f,3.572f),
                       {.097f,0,0},{0,.092f,.057f});
        }
    });
    if (!s.harbour.cargo()) return;
    for (int i=0;i<bays.count;++i) {
        const auto id=rng::hash(key,i);
        if (id%4!=0 && i!=1) continue;
        const float x=bays.centre(i)-halfW+2.f;
        trailer(s,f.at(x,0,6.546f),id);
    }
}

} // namespace gen::quay
