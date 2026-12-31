#pragma once

#include "gen/tower_finish.hpp"

#include <cmath>

namespace gen::towers {

// Local wall coordinates keep the ornament attached to a floor regardless
// of its setback. Distant ribbons use a single front face.
struct Detail {
    MeshBuilder& mesh;
    const Frame& frame;
    int lod;

    void panel(Surface finish,float x,float y,float end,float top,float depth,float back=0.f) const {
        mesh.surface=finish;
        if (lod) mesh.face(frame,{{x,y},{end,top}},depth);
        else mesh.block(frame,{{x,y},{end,top}},back,depth,kNoBack);
    }

    void brace(Surface finish,float x,float y,float end,float top,float width,float depth) const {
        const auto a=frame.at(x,y,depth),b=frame.at(end,top,depth);
        const auto half=glm::normalize(glm::cross(frame.out,b-a))*(.5f*width);
        mesh.surface=finish;
        if (lod) mesh.quad((a+b)*.5f,(b-a)*.5f,half);
        else mesh.beam(a-half,b-half,2.f*half,-depth*frame.out);
    }
};

inline void embellish(MeshBuilder& m,const Wall& wall,Style s,const FacadeSpec& f,int lod,int face) {
    const auto palette=finish(s);
    const auto hi=palette.highlight,trim=palette.trim;
    const Detail d{m,wall.frame,lod};
    const float w=wall.width,h=facadeHeight(f),start=f.door ? f.groundHeight : .05f;
    if (h-start<.4f) return;
    const auto course=[&](int i) {return f.groundHeight+float(i-1)*f.floorHeight;};
    const auto bays=repeatAlong(w-2.f*f.corner,f.bay);
    const auto rib=[&](float x,float width,float depth,Surface paint) {
        d.panel(paint,x-width,start,x+width,h,depth);
    };
    switch(s) {
        case Style::Deco: {
            const int stride=lod==2 ? 3 : 2;
            for (int j=0;j<=bays.count;j+=stride) {
                const float x=f.corner+j*bays.step;
                rib(x,.235f,.35f,palette.wall);
                if (lod<2) {
                    d.panel(trim,x-.125f,start,x+.125f,h,.39f,.35f);
                    d.panel(hi,x-.043f,start,x+.043f,h,.43f,.39f);
                    if (lod) continue;
                    const float drop=std::min(.65f*(h-start),1.2f+.45f*(j%3));
                    for (int sign:{-1,1})
                        d.brace(hi,x,h-drop,x+sign*.49f,h-drop+.51f,.12f,.46f);
                }
            }
            d.panel(hi,.1f,h-.20f,w-.1f,h-.05f,.37f);
            break;
        }
        case Style::Sail: {
            const bool flip=face==1 || face==2;
            for (int j=1;j<bays.count;j+=lod==2 ? 4 : 2) {
                const auto x=f.corner+j*bays.step;
                const float flare=flip ? -.31f : .31f;
                const float rise=h-start;
                m.surface=trim;
                const auto& g=wall.frame;
                m.quad(g.at(x+flare*.5f,start+rise*.5f,.22f),
                       g.right*flare*.5f+g.out*.22f,g.up*rise*.5f);
                if (lod<2) d.panel(hi,x+flare-.046f,start,x+flare+.046f,h,.47f,.39f);
            }
            d.panel(hi,0,h-.23f,w,h,.41f);
            break;
        }
        case Style::Arcade: {
            const int stride=lod==2 ? 3 : 1;
            for (int i=0;i<=bays.count;i+=stride) {
                const float x=f.corner+i*bays.step;
                rib(x,.165f,.26f,trim);
                if (!lod) d.panel(trim,x-.32f,h-.46f,x+.32f,h-.14f,.38f);
            }
            for (int i=3;i<f.floors && lod<2;i+=3)
                d.panel(trim,0,course(i)-.19f,w,course(i)+.08f,.30f);
            d.panel(trim,0,h-.25f,w,h,.41f);
            if (lod<2) d.panel(hi,0,h-.12f,w,h-.04f,.445f,.40f);
            break;
        }
        case Style::Truss: {
            for (float x:{.36f,w-.36f}) rib(x,.30f,.39f,trim);
            const int count=std::max(1,int(std::round((h-start)/(.73f*w))));
            for (int j=0;j<count;++j) {
                const float low=glm::mix(start,h,float(j)/count),top=glm::mix(start,h,float(j+1)/count);
                d.brace(trim,.43f,low,w-.43f,top,.43f,.37f);
                d.brace(trim,w-.43f,low,.43f,top,.43f,.38f);
                d.panel(hi,.16f,top-.24f,w-.16f,top,.44f);
                if (lod<2) {
                    const auto mid=(top+low)*.5f;
                    d.panel(hi,w*.5f-.5f,mid-.5f,w*.5f+.5f,mid+.5f,.46f,.37f);
                }
            }
            break;
        }
        case Style::Pagoda: {
            const int step=lod==2 ? 4 : 2;
            for (int j=f.floors;j>0;j-=step) {
                const float y=course(j);
                d.panel(trim,0,y-.34f,w,y-.06f,.46f);
                if (lod<2) {
                    d.panel(hi,0,y-.41f,w,y-.34f,.33f);
                    for (int k=0;k<=bays.count;k+=2) {
                        const auto x=f.corner+bays.step*k;
                        d.panel(hi,x-.095f,y-.71f,x+.095f,y-.37f,.32f);
                    }
                }
            }
            for (float x:{.28f,w-.28f}) rib(x,.17f,.26f,hi);
            break;
        }
        case Style::Lantern: {
            for (float x:{.46f,w-.46f}) rib(x,.25f,.31f,trim);
            const int step=lod==2 ? 6 : 3;
            for (int j=step;j<bays.count;j+=step) {
                const auto x=f.corner+bays.step*j;
                rib(x,.084f,.41f,hi);
            }
            const float bottom=h-std::min(f.floorHeight*.76f,(h-start)*.65f);
            const int diamonds=std::max(2,int(w/4.5f));
            for (int j=0;j<diamonds && !lod;++j) {
                const float left=w*j/diamonds,right=w*(j+1)/diamonds;
                d.brace(hi,left,h-.08f,(left+right)*.5f,bottom,.15f,.44f);
                d.brace(hi,(left+right)*.5f,bottom,right,h-.08f,.15f,.44f);
            }
            d.panel(trim,0,h-.19f,w,h,.42f);
            break;
        }
        case Style::Twins:
            if (face%2==0) {
                d.panel(palette.wall,w*.44f,start,w*.56f,h,.24f);
                for (const float x:{w*.44f,w*.56f}) rib(x,.15f,.36f,hi);
            }
            for (int j=2;j<=f.floors && lod<2;j+=2) {
                const float y=course(j);
                d.panel(trim,0,y-.13f,w,y+.025f,.23f);
            }
            for (float x:{.18f,w-.18f}) rib(x,.15f,.46f,trim);
            break;
        default: break;
    }
}

inline void gallery(MeshBuilder& m,const Wing& wing,const FacadeSpec& storeys,Style s,int lod) {
    const auto palette=finish(s);
    const float x=wing.left,w=wing.right-x,h=wing.height,d=wing.depth;
    m.surface=palette.trim;
    m.block(wing.frame,{{x,.01f},{x+w,h}},.01f,d,kLeft|kRight|kTop);
    Frame front=wing.frame;
    front.origin=wing.frame.at(x,0,d);
    auto f=storeys;
    f.door=f.groundOwn=false;
    f.corner=std::min(w*.12f,.26f);
    f.detailFloors=std::min(4,storeys.detailFloors);
    f.seed=rng::hash(storeys.seed,wing.face,int(x*10.f));
    buildFacade(m,{front,w},f,wing.face,!lod && f.detailFloors ? 0 : 2);
    const Detail edge{m,front,lod};
    for (float u:{.095f,w-.095f})
        edge.panel(palette.highlight,u-.09f,0,u+.09f,h,.08f);
    if (!lod) {
        const auto step=s==Style::Twins || s==Style::Pagoda ? 1 : 3;
        for (int j=1;j<=f.floors;j+=step) {
            const float y=f.groundHeight+(j-1)*f.floorHeight;
            edge.panel(palette.trim,0,y-.17f,w,y,.064f);
        }
        if (s==Style::Deco || s==Style::Lantern)
            for (int j=1;j<4;++j) {
                const float u=w*j*.25f;
                edge.panel(palette.highlight,u-.053f,0,u+.053f,h,.12f);
            }
    }
}

}
