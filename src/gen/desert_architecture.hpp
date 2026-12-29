#pragma once

#include "gen/desert_house.hpp"

namespace gen::desert {

inline void arch(MeshBuilder& m,const Frame& f,float x,float spring,float radius,int segments) {
    // Alternating voussoirs follow the opening and project past its reveal.
    const auto at=[&](float a,float r) {
        return f.at(x+std::cos(a)*r,spring+std::sin(a)*r,.042f);
    };
    for (int i=0;i<segments;++i) {
        const float a=3.14159265f*i/segments,b=3.14159265f*(i+1)/segments;
        m.surface=i%2 ? honey : lime;
        const float outer=radius+(i==segments/2 ? .33f : .226f);
        m.quad(at(a,radius),at(a,outer),at(b,outer),at(b,radius),{0,0},{.22f,0},{.22f,.34f},{0,.34f});
    }
}

inline void gate(MeshBuilder& m,const LocalBox& box,int lod) {
    // The clearest span is 3.44 metres wide. The jambs are the adjacent
    // curtain walls themselves and the road surface continues underneath.
    const int n=lod ? 9 : 17;
    const float top=box.max.y;
    const Rect outer{{-gateHalf,2.38f},{gateHalf,top}};
    const Rect hole{{-gateHalf,2.38f},{gateHalf,2.38f+gateHalf}};
    const Frame front{{0,0,box.max.z}},back{{0,0,box.min.z},{-1,0,0},{0,1,0},{0,0,-1}};
    m.surface=lime;
    m.archedInset(front,outer,hole,0,n);
    m.archedInset(back,outer,hole,0,n);
    const auto outline=MeshBuilder::archOutline(hole,n);
    for (int i=0;i<n;++i) {
        const auto a=outline[i+2],b=outline[i+3];
        m.quad(front.at(a.x,a.y),front.at(b.x,b.y),back.at(-b.x,b.y),back.at(-a.x,a.y),
               a,b,b+glm::vec2(.82f,0),a+glm::vec2(.82f,0));
    }
    const auto c=(box.min+box.max)*.5f;
    m.box({0,top+.085f,c.z},{gateHalf+.36f,.085f,.49f},kNoBottom);
    if (lod>=2) return;
    arch(m,front,0,2.38f,gateHalf,n);
    for (float sign:{-1.f,1.f}) {
        m.surface=honey;
        m.box({sign*(gateHalf+.122f),1.19f,c.z},{.122f,1.19f,.46f},kNoBottom);
        m.surface=lime;
        m.box({sign*(gateHalf+.16f),2.34f,c.z},{.16f,.093f,.5f});
    }
    m.surface=timber;
    m.box({0,top-.078f,c.z+.46f},{gateHalf+.22f,.075f,.125f});
}

inline void merlons(MeshBuilder& m,const Wall& wall,float pitch,int lod) {
    const auto rep=repeatAlong(wall.width,pitch);
    m.surface=lime;
    for (int i=0;i<rep.count;++i) {
        const float x=rep.centre(i),r=.28f*rep.step;
        m.block(wall.frame,{{x-r,0},{x+r,.57f}},-.36f,-.027f,kNoBottom);
        if (!lod)
            m.block(wall.frame,{{x-r-.042f,.57f},{x+r+.042f,.647f}},-.392f,.012f,kNoBottom);
    }
}

inline void tower(MeshBuilder& m,LocalBox b,bool vent,int lod) {
    const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
    const float top=b.max.y;
    m.surface=vent ? lime : honey;
    m.box(c,r,kNoBottom);
    m.surface=lime;
    m.box({c.x,top-.176f,c.z},{r.x+.145f,.154f,r.z+.145f});
    if (lod>=2) return;
    const auto walls=footprintWalls({b.min.x,b.min.z},{b.max.x,b.max.z},top);
    for (const auto& w:walls) {
        const auto& f=w.frame;
        if (vent) {
            // Timber ties and the dark vertical channels of a windcatcher.
            m.surface=recess;
            m.face(f,{{.16f,-2.14f},{w.width-.16f,-.48f}},.012f);
            m.surface=honey;
            for (int i=1;i<4;++i) {
                const float x=w.width*i*.25f;
                m.block(f,{{x-.055f,-2.15f},{x+.055f,-.47f}},.01f,.16f);
            }
            if (!lod) {
                m.surface=timber;
                for (float x:{.29f,w.width-.29f})
                    for (float y:{-2.32f,-.405f})
                        m.block(f,{{x-.047f,y-.047f},{x+.047f,y+.047f}},0,.24f);
            }
        } else {
            merlons(m,w,1.12f,lod);
            m.surface=lime;
            m.block(f,{{0,-2.62f},{w.width,-2.44f}},0,.067f);
            for (float x:{.76f,1.71f,2.66f}) {
                m.surface=recess;
                m.face(f,{{x-.103f,-2.05f},{x+.103f,-.86f}},.021f);
                if (lod) continue;
                m.surface=lime;
                m.block(f,{{x-.192f,-2.1f},{x+.192f,-2.01f}},0,.13f);
                m.surface=timber;
                m.block(f,{{x-.075f,-.64f},{x+.075f,-.48f}},0,.34f);
            }
        }
    }
}

inline void courtyard(MeshBuilder& m,const VillaParams& p,int lod,bool roofGone=false) {
    pieces(p,[&](Part kind,LocalBox b) {
        if (kind==Part::Parapet || (roofGone && kind==Part::Vent)) return;
        if (kind==Part::Vent || kind==Part::Tower) return tower(m,b,kind==Part::Vent,lod);
        if (kind==Part::Gate) return gate(m,b,lod);
        const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
        m.surface=lime;
        m.box(c,r,kNoBottom);
        if (lod>=2) return;
        const bool front=r.z>.36f && r.z<.5f;
        m.surface=honey;
        m.box({c.x,b.max.y-.15f,c.z},{r.x+.04f,.107f,r.z+.04f});
        const auto walls=footprintWalls({b.min.x,b.min.z},{b.max.x,b.max.z},b.max.y);
        if (front) merlons(m,walls.front(),1.24f,lod);
        else if (!lod) {
            for (const auto& w:walls) {
                if (w.width<4.f) continue;
                const auto rep=repeatAlong(w.width,4.6f);
                for (int i=0;i<rep.count;++i) {
                    const float x=rep.centre(i);
                    m.block(w.frame,{{x-.17f, -b.max.y},{x+.17f,-.22f}},0,.16f);
                }
            }
        }
    });
}

inline void draw(MeshBuilder& m,const VillaParams& p,int lod) {
    const auto& f=p.facade;
    const auto& b=p.box;
    const float top=facadeHeight(f);
    facadeAround(m,b,f,0,lod);
    flatRoof(m,b,top,parapet,lime,lod);
    courtyard(m,p,lod);
    if (lod>=2) return;
    m.surface=p.fortified() ? honey : lime;
    m.trimBand(b.min,b.max,top-.21f,top-.061f,.13f);
    for (const auto& w:footprintWalls(b.min,b.max,0)) {
        const auto& frame=w.frame;
        if (frame.out.z<.99f) continue;
        const float centre=w.width*.5f;
        // Cedar lintel with a deep shade over the front door.
        m.surface=timber;
        m.block(frame,{{centre-1.11f,3.04f},{centre+1.11f,3.16f}},0,.84f);
        if (lod) continue;
        for (int i=-2;i<=2;++i) {
            const float x=centre+i*.47f;
            m.block(frame,{{x-.058f,2.915f},{x+.058f,3.04f}},0,.92f);
        }
        // Raised coloured tiles around the portal.
        for (float sign:{-1.f,1.f}) {
            const float x=centre+sign*.892f;
            m.surface=honey;
            m.block(frame,{{x-.087f,0},{x+.087f,2.86f}},0,.066f);
            for (int i=0;i<8;++i) {
                m.surface=i%2 ? ochre : f.doorSpec.frameSurface;
                const float y=.22f+.34f*i;
                m.quad(frame.at(x,y,.069f),{.069f,-.084f,0},{.069f,.084f,0});
            }
        }
        // Light wooden privacy screens over a few upper-storey bays.
        const auto rep=repeatAlong(w.width-2*f.corner,f.bay);
        for (int level=1;level<f.floors;++level) {
            const float y=f.groundHeight+(level-1)*f.floorHeight;
            for (int i=0;i<rep.count;++i) {
                if (rng::hash(p.seed,0xB759,i,level)%4 || f.a.shutters) continue;
                const float x=f.corner+rep.centre(i);
                m.surface=timber;
                for (float v:{.596f,2.85f})
                    m.block(frame,{{x-.835f,y+v},{x+.835f,y+v+.09f}},0,.36f);
                for (int k=-5;k<=5;++k) {
                    const float u=x+.15f*k;
                    m.block(frame,{{u-.022f,y+.68f},{u+.022f,y+2.85f}},.27f,.32f,kAllFaces);
                }
                for (float v:{1.23f,1.85f,2.45f})
                    m.block(frame,{{x-.815f,y+v},{x+.815f,y+v+.052f}},.319f,.34f,kAllFaces);
            }
        }
    }
}
}
