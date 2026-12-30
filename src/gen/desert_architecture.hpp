#pragma once

#include "gen/desert_finish.hpp"
#include "gen/desert_roof.hpp"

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

inline void gateLight(MeshBuilder& m,const Frame& f,float x,bool lit) {
    constexpr Surface bronze{Material::Aluminum,{.38f,.233f,.111f}};
    m.surface=bronze;
    m.block(f,{{x-.091f,2.51f},{x+.091f,2.992f}},0,.122f,kNoBack);
    m.block(f,{{x-.046f,2.806f},{x+.046f,2.883f}},.074f,.486f);
    m.block(f,{{x-.028f,2.547f},{x+.028f,2.826f}},.39f,.456f);
    for (float h:{2.024f,2.485f})
        m.block(f,{{x-.172f,h},{x+.172f,h+.078f}},.247f,.579f);
    for (float u:{x-.13f,x+.106f})
        m.block(f,{{u,2.098f},{u+.024f,2.49f}},.277f,.55f,kFront|kLeft|kRight);
    m.surface={lit ? Material::Lamp : Material::TrimPaint,
               lit ? glm::vec3(1.158f,.709f,.253f) : timber.tint};
    m.block(f,{{x-.109f,2.102f},{x+.109f,2.485f}},.28f,.527f,kFront|kLeft|kRight|kBack);
}

inline void gate(MeshBuilder& m,const LocalBox& box,Surface accent,int lod,bool lit) {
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
        const float u=sign*(gateHalf+.117f);
        m.surface=accent;
        m.face(front,{{u-.058f,.21f},{u+.058f,2.243f}},.069f);
        if (!lod) {
            star(m,front,sign*1.418f,4.031f,.072f,.219f,accent);
            gateLight(m,front,sign*(gateHalf+.689f),lit);
        }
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

inline void tower(MeshBuilder& m,LocalBox b,bool vent,Surface accent,int lod) {
    const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
    const float top=b.max.y;
    m.surface=vent ? lime : honey;
    m.box(c,r,kNoBottom);
    m.surface=lime;
    m.box({c.x,top-.176f,c.z},{r.x+.145f,.154f,r.z+.145f});
    if (!vent) {
        m.surface=honey;
        m.box({c.x,.447f,c.z},{r.x+.184f,.447f,r.z+.184f},kRight|kLeft|kFront|kBack);
        m.surface=lime;
        m.box({c.x,.93f,c.z},{r.x+.248f,.091f,r.z+.248f},kNoBottom);
    }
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
            m.surface=accent;
            m.face(f,{{0,-2.636f},{w.width,-2.485f}},.025f);
            if (!lod) {
                m.surface=lime;
                m.block(f,{{-.048f,-2.797f},{w.width+.048f,-2.649f}},0,.163f,kNoBack);
                m.surface=timber;
                for (int i=0;i<4;++i) {
                    const float y=-1.944f+.392f*i;
                    m.face(f,{{.166f,y},{w.width-.166f,y+.077f}},.032f);
                }
                for (float x:{.29f,w.width-.29f})
                    for (float y:{-2.32f,-.405f})
                        m.block(f,{{x-.047f,y-.047f},{x+.047f,y+.047f}},0,.24f);
            }
        } else {
            merlons(m,w,1.12f,lod);
            m.surface=lime;
            m.block(f,{{0,-2.62f},{w.width,-2.44f}},0,.067f);
            m.surface=accent;
            m.face(f,{{0,-2.843f},{w.width,-2.717f}},.04f);
            if (!lod) {
                m.surface=lime;
                for (float x:{.149f,w.width-.149f})
                    m.block(f,{{x-.149f,1.013f-top},{x+.149f,-2.612f}},0,.132f,kFront|kLeft|kRight);
                const float y=-4.257f;
                const float x=w.width*.5f;
                m.quad(f.at(x,y,.027f),(f.right-f.up)*.488f,(f.right+f.up)*.488f);
                star(m,f,x,y,.048f,.421f,accent);
                for (float h:{-3.136f,-5.389f}) {
                    m.surface=lime;
                    m.face(f,{{x-.723f,h},{x+.723f,h+.095f}},.027f);
                }
            }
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
        if (kind==Part::Vent || kind==Part::Tower) return tower(m,b,kind==Part::Vent,glaze(p),lod);
        if (kind==Part::Gate) return gate(m,b,glaze(p),lod,!roofGone);
        const auto c=(b.max+b.min)*.5f,r=(b.max-b.min)*.5f;
        m.surface=lime;
        m.box(c,r,kNoBottom);
        if (lod>=2) return;
        const bool front=r.z>.36f && r.z<.5f;
        m.surface=honey;
        m.box({c.x,b.max.y-.15f,c.z},{r.x+.04f,.107f,r.z+.04f});
        const auto walls=footprintWalls({b.min.x,b.min.z},{b.max.x,b.max.z},b.max.y);
        if (front) {
            const auto& w=walls.front();
            merlons(m,w,1.24f,lod);
            m.surface=glaze(p);
            m.face(w.frame,{{0,-.619f},{w.width,-.458f}},.041f);
            if (!lod) {
                const auto rep=repeatAlong(w.width,1.24f);
                for (int i=0;i<rep.count;++i)
                    star(m,w.frame,rep.centre(i),-.538f,.055f,.104f,lime);
            }
        } else if (!lod) {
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
    terrace(m,p,lod);
    courtyard(m,p,lod);
    if (lod>=2) return;
    m.surface=p.fortified() ? honey : lime;
    m.trimBand(b.min,b.max,top-.21f,top-.061f,.13f);
    const auto walls=footprintWalls(b.min,b.max,0);
    for (int face=0;face<4;++face) {
        courses(m,p,walls[face],face,lod);
        if (face<2 || !lod) bays(m,p,walls[face],face,lod);
    }
    portal(m,p,walls.front(),lod);
}
} // namespace gen::desert
