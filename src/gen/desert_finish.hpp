#pragma once

#include "gen/desert_house.hpp"

namespace gen::desert {

inline Surface glaze(const VillaParams& p) {
    constexpr glm::vec3 colours[]{{.032f,.368f,.407f},{.556f,.119f,.043f},{.225f,.407f,.321f},
                                  {.167f,.276f,.475f},{.653f,.304f,.077f}};
    return {Material::TrimPaint,colours[rng::hash(p.seed,0xF2B)%5]};
}

inline void star(MeshBuilder& m,const Frame& f,float x,float y,float depth,float r,Surface colour) {
    const auto at=f.at(x,y,depth);
    m.surface=colour;
    m.quad(at,f.right*r,f.up*r);
    m.quad(at+f.out*.006f,(f.right-f.up)*(.704f*r),(f.right+f.up)*(.704f*r));
    m.surface=lime;
    m.quad(at+f.out*.012f,(f.right-f.up)*(.407f*r),(f.right+f.up)*(.407f*r));
    m.surface=ochre;
    m.quad(at+f.out*.018f,f.right*(.313f*r),f.up*(.313f*r));
}

// Bands of painted limewash frame the base and roof. The lower course
// stops before the door reveal, even on the narrowest village plots.
inline void courses(MeshBuilder& m,const VillaParams& p,const Wall& wall,int face,int lod) {
    const auto& g=wall.frame;
    const auto& f=p.facade;
    const float top=facadeHeight(f),w=wall.width;
    const auto accent=glaze(p);
    const auto lower=[&](float a,float b) {
        if (b-a<.223f) return;
        m.surface=rng::hash(p.seed,0x81)%3 ? honey : accent;
        m.block(g,{{a,.018f},{b,.454f}},0,.088f,lod ? kFront : kNoBack);
        m.surface=accent;
        m.face(g,{{a,.482f},{b,.544f}},.038f);
    };
    if (face) lower(0,w);
    else {
        lower(0,w*.5f-1.071f);
        lower(w*.5f+1.071f,w);
    }
    m.surface=accent;
    m.face(g,{{0,top+.276f},{w,top+.369f}},.034f);
    if (lod) return;
    if (rng::hash(p.seed,0x20F)%4) {
        m.surface=honey;
        for (float x:{0.f,w-.272f}) {
            m.block(g,{{x,.456f},{x+.272f,top-.208f}},0,.107f,kFront|kLeft|kRight);
            m.block(g,{{x-.034f,top-.407f},{x+.306f,top-.218f}},0,.146f,kNoBack);
        }
    }
    if (face>=2 || rng::hash(p.seed,0xC4F)%2) return;
    const auto rep=repeatAlong(w,1.123f);
    for (int i=0;i<rep.count;++i) {
        const float x=rep.centre(i);
        m.surface=timber;
        m.block(g,{{x-.078f,top-.193f},{x+.078f,top-.076f}},.125f,.331f,kNoBack);
    }
}

inline void jar(MeshBuilder& m,glm::vec3 at,bool planted,Surface colour) {
    // Faceted terracotta slip, a rolled rim, and a contrasting glazed band.
    constexpr int n=10;
    const auto point=[&](int i,float y,float r) {
        const float t=6.283185307f*i/n;
        return at+glm::vec3(r*std::cos(t),y,-r*std::sin(t));
    };
    const auto band=[&](float h,float r,float top,float outer,Surface finish) {
        m.surface=finish;
        for (int i=0;i<n;++i)
            m.quad(point(i,h,r),point(i+1,h,r),point(i+1,top,outer),point(i,top,outer),
                   {0,h},{.15f,h},{.15f,top},{0,top});
    };
    constexpr Surface clay{Material::TrimPaint,{.737f,.339f,.172f}};
    band(.012f,.136f,.263f,.253f,clay);
    band(.263f,.253f,.343f,.237f,colour);
    const float mouth=planted ? .198f : .103f;
    band(.343f,.237f,.488f,mouth,clay);
    band(.488f,mouth,.536f,mouth+.021f,honey);
    band(.536f,mouth+.021f,.536f,mouth-.02f,clay);
    m.surface=recess;
    for (int i=0;i<n;++i)
        m.tri(point(i,.536f,mouth-.02f),point(i+1,.536f,mouth-.02f),at+glm::vec3(0,.477f,0),
              {0,0},{.071f,0},{.035f,.09f});
    if (!planted) return;
    for (int i=0;i<n;++i) {
        const auto tip=point(i,i%2 ? 1.152f : .854f,i%2 ? .16f : .336f);
        const auto a=point(i-1,.487f,.074f),b=point(i+1,.487f,.074f);
        const auto spine=point(i,.798f,i%2 ? .082f : .193f);
        const glm::vec3 green=i%2 ? glm::vec3(.195f,.391f,.247f) : glm::vec3(.318f,.47f,.265f);
        m.surface={Material::TrimPaint,green};
        m.tri(a,spine,tip,{0,0},{.043f,.3f},{.04f,.6f});
        m.tri(tip,spine,a,{.04f,.6f},{.043f,.3f},{0,0});
        m.surface.tint*=1.24f;
        m.tri(spine,b,tip,{.043f,.3f},{.08f,0},{.04f,.6f});
        m.tri(tip,b,spine,{.04f,.6f},{.08f,0},{.043f,.3f});
    }
}

// An open projecting lattice. The lower sill, flanks and shade project
// from the reveals. Slender battens leave the actual breakable glazing
// visible through the screen from both sides.
inline void screen(MeshBuilder& m,const Frame& g,float x,float y,float half,Surface accent,int lod) {
    m.surface=timber;
    for (float v:{.552f,2.822f})
        m.block(g,{{x-half-.057f,y+v},{x+half+.057f,y+v+.109f}},0,.463f,lod ? kFront|kBottom : kNoBack);
    for (float edge:{x-half,x+half-.082f})
        m.block(g,{{edge,y+.65f},{edge+.082f,y+2.826f}},0,.382f,kFront|kLeft|kRight);
    m.surface=accent;
    m.face(g,{{x-half,y+.568f},{x+half,y+.627f}},.475f);
    const int n=lod ? 5 : 10;
    m.surface=timber;
    for (int i=1;i<n;++i) {
        const float u=x-half+2*half*i/n;
        m.block(g,{{u-.021f,y+.659f},{u+.021f,y+2.825f}},.294f,.358f,lod ? kFront : kFront|kBack);
    }
    if (lod) return;
    for (float v:{1.037f,1.662f,2.238f})
        m.block(g,{{x-half,y+v},{x+half,y+v+.063f}},.351f,.411f,kFront|kBack|kTop|kBottom);
    for (float side:{-1.f,1.f}) {
        const float u=x+side*(half-.084f);
        m.beam(g.at(u-.047f,y+.282f,.01f),g.at(u-.047f,y+.563f,.371f),g.right*.094f,g.up*.082f);
    }
}

inline void bays(MeshBuilder& m,const VillaParams& p,const Wall& wall,int face,int lod) {
    const auto& g=wall.frame;
    const auto& f=p.facade;
    const float corner=std::min(wall.width*.25f,f.corner);
    const auto rep=repeatAlong(wall.width-2*corner,f.bay);
    const auto accent=glaze(p);
    for (int level=0;level<f.floors;++level) {
        const float y=level==0 ? 0 : f.groundHeight+(level-1)*f.floorHeight;
        for (int i=0;i<rep.count;++i) {
            const auto& spec=windowAt(f,level,i,rep.count,face==0);
            if (spec.door || spec.shutters) continue;
            const float x=corner+rep.centre(i);
            const auto style=rng::hash(p.seed,0xB759,i,face);
            if (level && rep.step>2.f && (style%5==1 || (!face && i==rep.count/2))) {
                screen(m,g,x,y,std::min(.929f,rep.step*.393f),accent,lod);
                continue;
            }
            if (lod || face>=2 || rep.step<1.88f) continue;
            const float half=.5f*spec.width;
            const float base=y+spec.sill, crown=base+spec.height;
            if (spec.arch) {
                // Inlaid stones echo the actual radius of the deep arched
                // opening instead of drawing a second window over it.
                const float spring=crown-half;
                const auto point=[&](int j,float r) {
                    const float t=3.14159265f*j/8;
                    return g.at(x+r*std::cos(t),spring+r*std::sin(t),.056f);
                };
                for (int j=0;j<8;++j) {
                    m.surface=j%2 ? lime : honey;
                    m.quad(point(j,half),point(j,half+.126f),point(j+1,half+.126f),point(j+1,half),
                           {0,0},{.126f,0},{.126f,.213f},{0,.213f});
                }
                m.surface=accent;
                m.face(g,{{x-.096f,crown-.027f},{x+.096f,crown+.157f}},.066f);
            } else if (style%2) {
                m.surface=timber;
                m.block(g,{{x-half-.133f,crown+.095f},{x+half+.133f,crown+.168f}},0,.293f,kNoBack);
                m.surface=accent;
                m.face(g,{{x-half-.061f,crown+.109f},{x+half+.061f,crown+.15f}},.305f);
            }
        }
    }
}

inline void portal(MeshBuilder& m,const VillaParams& p,const Wall& wall,int lod) {
    const auto& f=wall.frame;
    const float center=wall.width*.5f;
    const auto colour=glaze(p);
    m.surface=timber;
    m.block(f,{{center-1.126f,3.04f},{center+1.126f,3.16f}},0,.837f,kNoBack);
    m.surface=colour;
    m.face(f,{{center-1.071f,3.062f},{center+1.071f,3.134f}},.851f);
    m.surface=honey;
    m.block(f,{{center-1.077f,-.176f},{center+1.077f,.036f}},0,.727f,kNoBack);
    if (lod) return;
    m.surface=timber;
    for (int i=-2;i<=2;++i) {
        const float x=center+i*.47f;
        m.block(f,{{x-.058f,2.915f},{x+.058f,3.04f}},0,.908f,kNoBack);
    }
    for (float sign:{-1.f,1.f}) {
        const float x=center+sign*.892f;
        m.surface=honey;
        m.block(f,{{x-.123f,.037f},{x+.123f,2.86f}},0,.082f,kNoBack);
        for (int i=0;i<8;++i) {
            const float y=.22f+.34f*i;
            if (sign<0 && (i==4 || i==5)) continue; // Wall lamp.
            star(m,f,x,y,.094f,.074f,colour);
        }
    }
    if (wall.width>5.6f) {
        const float v=rng::hash(p.seed,0xD137)%2 ? 1.f : -1.f;
        for (float side:{-1.f,1.f}) {
            const float x=center+side*1.468f;
            m.surface=honey;
            m.block(f,{{x-.291f,-.243f},{x+.291f,.143f}},0,.653f,kNoBack);
            jar(m,f.at(x,.132f,.358f),side==v,colour);
        }
    }
}

} // namespace gen::desert
