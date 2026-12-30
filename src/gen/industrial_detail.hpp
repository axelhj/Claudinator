#pragma once

#include "gen/exterior_detail.hpp"
#include "gen/service_letters.hpp"

#include <algorithm>

namespace gen::works {

constexpr Surface iron{Material::Aluminum,{.131f,.169f,.193f}};
constexpr Surface alloy{Material::Aluminum,{.695f,.722f,.747f}};
constexpr Surface rubber{Material::Rubber,{.113f,.124f,.126f}};
constexpr Surface yellow{Material::TrimPaint,{1.027f,.665f,.061f}};
constexpr Surface white{Material::TrimPaint,{.93f,.921f,.871f}};
constexpr Surface lamp{Material::Lamp,{1.171f,1.091f,.897f}};

inline Surface livery(std::uint64_t seed) {
    constexpr glm::vec3 tint[]{{1.f,.46f,.075f},{.025f,.5f,.64f},{.82f,.12f,.064f},{.12f,.27f,.63f}};
    return {Material::TrimPaint,tint[seed%4]};
}

inline void vent(MeshBuilder& m,const Frame& f,float x,float y,float half,int lod) {
    m.surface=iron;
    m.block(f,{{x-half,y-.471f},{x+half,y+.471f}},0,.085f,lod ? kFront : kNoBack);
    if (lod) return;
    m.surface=alloy;
    for (int j=-2;j<=2;++j) {
        const float h=y+.169f*j;
        m.block(f,{{x-half+.074f,h-.029f},{x+half-.074f,h+.043f}},.074f,.154f,kFront|kTop);
    }
}

// Trim ends at the office wing. No ribs or ducts cross the internal
// opening between a workshop and its public entrance.
inline void cladding(MeshBuilder& m,const Wall& wall,float from,float to,float height,
                     std::uint64_t seed,bool loading,int lod) {
    const auto& f=wall.frame;
    const auto profile=rng::hash(seed,0xF5C2);
    const auto stripe=livery(seed);
    const float w=to-from;
    if (w<1.6f) return;
    m.surface=stripe;
    m.face(f,{{from,height-1.42f},{to,height-.72f}},.038f);
    if (lod>=2) return;
    m.surface=iron;
    m.block(f,{{from,height-.173f},{to,height+.014f}},0,.227f,lod ? kFront : kNoBack);
    m.face(f,{{from,height-1.56f},{to,height-1.465f}},.045f);
    const float foot=loading ? 4.614f : .087f;
    const int count=std::clamp(int(w/(profile%2 ? 5.471f : 7.112f)),1,8);
    const float step=(w-.627f)/count;
    for (int i=0;i<=count;++i) {
        const float x=from+.314f+step*i;
        const bool edge=!i || i==count;
        if (edge || !loading) {
            m.surface=profile%3 ? alloy : iron;
            m.block(f,{{x-.087f,foot},{x+.087f,height-.164f}},.016f,.169f,
                    lod ? kFront : kFront|kLeft|kRight);
        }
        if (i==count) continue;
        if ((!loading || height>=8.33f) && step>=2.12f && (profile+i)%3!=0)
            vent(m,f,x+.5f*step,height-2.332f,std::min(1.316f,step*.359f),lod);
        if (lod || loading) continue;
        m.surface=iron;
        if (step>2.31f)
            m.face(f,{{x+.087f,.938f},{x+step-.087f,1.042f}},.073f);
    }
    if (lod || loading || w<4.2f) return;
    // Small service cabinet with a recessed latch and fluted cover.
    const float x=from+.614f+.176f*step;
    m.surface=iron;
    m.block(f,{{x-.374f,.72f},{x+.374f,1.967f}},0,.183f);
    m.surface=alloy;
    m.face(f,{{x-.346f,.75f},{x+.346f,1.929f}},.197f);
    m.surface=iron;
    m.face(f,{{x+.224f,1.162f},{x+.278f,1.347f}},.206f);
    for (int i=0;i<4;++i) {
        const float h=1.583f+.071f*i;
        m.face(f,{{x-.269f,h},{x+.269f,h+.036f}},.206f);
    }
    for (float end:{-.174f,.174f})
        m.block(f,{{x+end-.027f,1.964f},{x+end+.027f,height-2.938f}},0,.092f,kFront|kLeft|kRight);
}

inline void title(MeshBuilder& m,const Frame& f,float x,float width,float height,
                  std::uint64_t seed,bool workshop,int lod) {
    if (lod>=2 || width<5.f) return;
    constexpr std::string_view stores[]{"FREIGHT","DISTRIBUTION","DEPOT","STORES"};
    constexpr std::string_view shops[]{"WORKSHOP","SERVICE","REPAIRS","WORKS"};
    const unsigned i=rng::hash(seed,0x5C19)%4;
    const auto name=workshop ? shops[i] : stores[i];
    const float half=std::min(width*.402f,.477f*float(name.size())+1.822f);
    const float h=std::min(.868f,(2*half-1.817f)/(.7029f*float(name.size())));
    const float y=height-1.008f;
    m.surface=iron;
    m.block(f,{{x-half,y-.719f},{x+half,y+.719f}},0,.273f,lod ? kFront : kNoBack);
    m.surface=livery(seed);
    for (int j=0;j<3;++j) {
        const float u=x-half+.361f+.301f*j;
        m.quad(f.at(u,y,.297f),f.right*.097f,f.up*.476f+f.right*.189f);
    }
    m.surface=lamp;
    lettering::text(m,f,x+.686f,y,.298f,name,h,false);
}

// Match the rolling steel door panel at each distance. View ports here
// are sealed inserts, outside the office's breakable room glazing.
inline void roller(MeshBuilder& m,const Frame& f,float x,float width,float bottom,float top,
                   Surface stripe,bool pedestrian,int lod) {
    if (lod>=2 || width<1.3f) return;
    const float depth=lod ? .049f : -.149f;
    const float y=top-.966f, half=width*.5f-.143f;
    m.surface=stripe;
    m.face(f,{{x-half,y-.344f},{x+half,y+.333f}},depth);
    if (lod) return;
    m.surface=iron;
    for (int i=1;i<=7;++i) {
        const float h=glm::mix(bottom,top,float(i)/8);
        if (std::abs(h-y)<.384f) continue;
        if (pedestrian && h<2.407f) {
            m.face(f,{{x-half,h-.013f},{x-.763f,h+.012f}},depth);
            m.face(f,{{x+.763f,h-.013f},{x+half,h+.012f}},depth);
        } else m.face(f,{{x-half,h-.013f},{x+half,h+.012f}},depth);
    }
    for (int j=-1;j<=1;++j) {
        const float u=x+j*.642f*half;
        m.surface=rubber;
        m.face(f,{{u-.253f,y-.147f},{u+.253f,y+.147f}},depth+.01f);
        m.surface={Material::TrimPaint,{.189f,.314f,.362f}};
        m.face(f,{{u-.212f,y-.103f},{u+.212f,y+.104f}},depth+.019f);
    }
    // A compact wall switch and a green indicator at each winding drum.
    const float u=x+width*.5f+.393f;
    m.surface=iron;
    m.block(f,{{u-.078f,1.452f},{u+.078f,1.853f}},0,.142f);
    m.surface=yellow;
    m.face(f,{{u-.064f,1.489f},{u+.064f,1.818f}},.154f);
    m.surface={Material::Lamp,{.113f,1.163f,.453f}};
    m.face(f,{{u-.03f,1.701f},{u+.03f,1.787f}},.166f);
    m.surface=rubber;
    m.face(f,{{u-.04f,1.549f},{u+.04f,1.629f}},.166f);
}

inline void canopy(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,std::uint64_t seed,int lod) {
    if (lod>=2 || wall.width<4.f || !s.door) return;
    const auto door=entrance(wall,s);
    const auto& f=wall.frame;
    const float x=door.centre().x;
    const float half=std::min({x-.144f,wall.width-x-.144f,std::clamp(door.w()*.5f+.887f,1.63f,2.77f)});
    if (half<=.967f) return;
    const float base=door.max.y+.092f;
    m.surface=iron;
    m.block(f,{{x-half,base},{x+half,base+.568f}},0,1.811f);
    m.surface=livery(seed);
    m.block(f,{{x-half-.012f,base},{x+half+.012f,base+.117f}},0,1.838f,kFront|kLeft|kRight);
    m.face(f,{{0,s.groundHeight-.123f},{wall.width,s.groundHeight+.055f}},.114f);
    if (lod) return;
    m.surface=lamp;
    lettering::text(m,f,x,base+.34f,1.833f,"OFFICE",.33f,false);
    m.quad(f.at(x,base-.009f,.894f),f.right*(half-.426f),f.out*.054f);
    for (float side:{-1.f,1.f}) {
        const float u=x+(door.w()*.5f+.104f)*side;
        m.surface=iron;
        m.block(f,{{u-.084f,.032f},{u+.084f,base}},0,.202f);
        m.surface=livery(seed);
        m.face(f,{{u-.044f,.122f},{u+.044f,base-.089f}},.214f);
        m.surface=alloy;
        m.block(f,{{u-.093f,.028f},{u+.093f,.316f}},0,.237f);
    }
}

inline void loadingShade(MeshBuilder& m,const Frame& f,float left,float right,float width,
                         float wallHeight,Surface stripe,int lod) {
    if (lod>=2) return;
    const float l=std::max(.058f,left-2.201f), r=std::min(width-.058f,right+2.201f);
    m.surface=iron;
    m.block(f,{{l,5.1f},{r,5.3f}},0,2.f);
    m.surface=stripe;
    m.face(f,{{l,5.184f},{r,5.269f}},2.014f);
    if (lod) return;
    m.surface=alloy;
    for (float x:{l+.194f,r-.194f}) {
        m.beam(f.at(x-.053f,5.27f,1.824f),f.at(x-.053f,wallHeight-.443f,.059f),
               f.right*.106f,f.up*.094f);
    }
    m.surface=lamp;
    for (float u:{l+.847f,r-.847f})
        m.quad(f.at(u,5.087f,1.547f),f.right*.572f,f.out*.073f);
}

} // namespace gen::works
