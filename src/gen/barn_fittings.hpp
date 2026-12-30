#pragma once

#include "gen/exterior_detail.hpp"
#include "gen/service_letters.hpp"

namespace gen::farm {

constexpr Surface iron{Material::Aluminum,{.141f,.162f,.163f}};
constexpr Surface lead{Material::Aluminum,{.46f,.49f,.495f}};
constexpr Surface dark{Material::TrimPaint,{.087f,.076f,.064f}};
constexpr Surface copper{Material::Aluminum,{.611f,.353f,.116f}};

inline void louvres(MeshBuilder& m,const Frame& f,float x,float y,float width,
                    float height,Surface trim,int lod) {
    const glm::vec2 c(x,y),r(width*.5f,height*.5f);
    m.surface=trim;
    m.block(f,{c-r-.079f,c+r+.079f},0,.084f,lod ? kFront : kNoBack);
    m.surface=dark;
    m.face(f,{c-r,c+r},.097f);
    if (lod) return;
    m.surface=trim;
    const auto rep=repeatAlong(height,.157f);
    for (int j=0;j<rep.count;++j) {
        const float h=y-r.y+rep.centre(j);
        m.block(f,{{x-r.x,h-.026f},{x+r.x,h+.024f}},.088f,.149f,kFront|kTop);
    }
}

inline void vane(MeshBuilder& m,glm::vec3 at,const Frame& facade) {
    m.surface=iron;
    m.box(at+glm::vec3(0,.348f,0),{.034f,.648f,.034f});
    m.surface=copper;
    const Frame f{at,facade.right,facade.up,facade.out};
    m.block(f,{{-.81f,.591f},{.61f,.65f}},-.033f,.033f);
    for (float sign:{-1.f,1.f}) {
        const float z=sign*.036f;
        m.tri(f.at(.561f,.624f-.169f*sign,z),f.at(.953f,.624f,z),
              f.at(.561f,.624f+.169f*sign,z),{0,0},{.392f,.169f},{0,.338f});
        m.quad(f.at(-.710f,.624f,z),f.right*(sign*.159f),f.up*.156f-f.right*.082f);
        const Frame face{at,facade.right*sign,facade.up,facade.out*sign};
        m.face(face,{{-.065f,.879f},{.065f,.993f}},.062f);
    }
}

inline void pulley(MeshBuilder& m,const Frame& f,float x,float y) {
    // Suspended from the beam under the loft hood. The iron pin runs
    // through both cheeks, with a loop of rope below.
    m.surface={Material::TrimPaint,{.317f,.207f,.109f}};
    m.block(f,{{x-.091f,y-.151f},{x+.091f,y}},0,1.255f,kNoBack);
    m.surface=iron;
    m.block(f,{{x-.062f,y-.356f},{x+.062f,y-.124f}},.981f,1.117f);
    m.surface=lead;
    m.block(f,{{x-.153f,y-.355f},{x+.153f,y-.247f}},.997f,1.109f);
    m.surface={Material::TrimPaint,{.588f,.423f,.232f}};
    for (float offset:{-.105f,.105f})
        m.block(f,{{x+offset-.018f,y-.923f},{x+offset+.018f,y-.301f}},1.038f,1.078f);
    m.surface=iron;
    m.block(f,{{x-.137f,y-.981f},{x+.137f,y-.851f}},.993f,1.123f);
    m.block(f,{{x-.027f,y-1.144f},{x+.034f,y-.957f}},1.011f,1.069f);
    m.block(f,{{x-.027f,y-1.185f},{x+.112f,y-1.135f}},1.012f,1.071f);
}

inline void doorGear(MeshBuilder& m,const Frame& f,const BarnParams& p,
                     float mid,float width,float height,bool steel,int lod) {
    const float top=height+.62f;
    m.surface=iron;
    m.block(f,{{mid-.064f,top-.128f},{mid+.064f,top}},0,.564f,kNoBack);
    m.block(f,{{mid-.244f,top-.19f},{mid+.244f,top-.121f}},.326f,.67f);
    m.surface={Material::Lamp,{1.221f,.951f,.606f}};
    m.block(f,{{mid-.167f,top-.242f},{mid+.167f,top-.187f}},.39f,.609f,kAllFaces&~kTop);
    if (lod) return;
    m.surface=lead;
    for (float side:{-1.f,1.f}) for (float k:{.083f,.422f}) {
        const float x=mid+side*width*k;
        m.block(f,{{x-.058f,height-.117f},{x+.058f,height+.221f}},.007f,.241f,kNoBack);
        m.surface=iron;
        m.block(f,{{x-.114f,height+.061f},{x+.114f,height+.175f}},.234f,.283f,kNoBack);
        m.surface=lead;
    }
    for (float side:{-1.f,1.f}) {
        m.surface=iron;
        const float x=mid+side*(width*.5f+.203f);
        m.block(f,{{x-.08f,.098f},{x+.08f,height}},0,.148f,kNoBack);
        if (steel) {
            m.surface={Material::TrimPaint,{.977f,.696f,.103f}};
            for (float h:{.483f,.79f,1.089f})
                m.quad(f.at(x,h,.161f),f.right*.079f+f.up*(side*.059f),f.up*.067f);
            continue;
        }
        m.surface=iron;
        const float u=mid+side*.182f;
        m.block(f,{{u-.039f,1.216f},{u+.039f,1.584f}},.078f,.189f,kNoBack);
        m.block(f,{{u-.049f,1.291f},{u+.049f,1.512f}},.168f,.217f,kNoBack);
        for (float y:{.438f,height-.469f}) {
            const float edge=mid+side*(width*.5f-.256f);
            m.block(f,{{edge-.293f,y},{edge+.293f,y+.077f}},.078f,.137f,kNoBack);
            m.surface=lead;
            for (float dx:{-.178f,.178f})
                m.face(f,{{edge+dx-.018f,y+.019f},{edge+dx+.018f,y+.059f}},.144f);
            m.surface=iron;
        }
    }
    if (!steel) return;
    // Small machinery bay identifier, avoiding farm or company names.
    const auto number=rng::hash(p.seed,0xC349);
    const char id[]{char('A'+number%5),char('1'+(number/5)%9)};
    const float x=mid+width*.5f+.993f;
    m.surface=iron;
    m.block(f,{{x-.43f,2.025f},{x+.43f,2.753f}},0,.112f,kNoBack);
    m.surface={Material::TrimPaint,{.951f,.937f,.877f}};
    lettering::text(m,f,x,2.394f,.126f,{id,2},.396f,false);
}

inline void louvresAndPosts(MeshBuilder& m,const BarnParams& p,const Wall& w,bool steel,int lod) {
    const auto& f=w.frame;
    const int bays=p.sideWindows;
    const float step=w.width/bays;
    // Place uprights on the joins, never down the middle of a window.
    if (!lod) for (int j=1;j<bays;++j) {
        const float x=step*j;
        m.surface=p.trim;
        m.block(f,{{x-.072f,steel ? .92f : .308f},{x+.072f,p.eave-.144f}},0,.104f,kFront|kLeft|kRight);
    }
    if (steel && !lod) {
        for (int j=0;j<bays;++j) {
            const float x=step*(j+.5f);
            louvres(m,f,x,p.eave-.657f,std::min(2.4f,step*.657f),.484f,p.trim,lod);
        }
    } else if (!steel && !lod && step>2.379f) {
        // Upper wall sill and knee braces below the eaves.
        m.surface=p.trim;
        m.block(f,{{0,p.eave-.198f},{w.width,p.eave-.059f}},0,.147f,kFront|kBottom);
        for (int j=0;j<bays;++j) for (float side:{-1.f,1.f}) {
            const float x=step*(j+.5f+side*.443f);
            m.beam(f.at(x,p.eave-.843f,.028f),f.at(x-.621f*side,p.eave-.198f,.028f),
                   f.up*.105f,f.out*.067f);
        }
    }
}

} // namespace gen::farm
