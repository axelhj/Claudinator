#pragma once

#include "gen/exterior_detail.hpp"
#include "gen/tower_facade.hpp"

namespace gen::towers {

// Centre the canopy on the actual entrance bay. In an even bay count
// this can be several metres away from the building centreline.
inline void portico(MeshBuilder& m,const Wall& wall,const FacadeSpec& s,Style style) {
    const auto door=entrance(wall,s);
    const auto palette=finish(style);
    const float x=door.centre().x;
    const auto y=std::min(3.35f,s.groundHeight-.42f);
    const float h=s.groundHeight-y-.2f;
    const float span=std::min({door.w()*.5f+.92f,x-.12f,wall.width-x-.12f});
    if (h<1.f || span<.95f) return;
    auto frame=wall.frame;
    frame.origin=frame.at(x,y);
    const Detail d{m,frame,0};
    const auto a=palette.trim,b=palette.highlight;
    const Surface light{Material::Lamp,{1.f,.84f,.54f}};
    const Surface dark{Material::Aluminum,{.12f,.16f,.19f}};
    d.panel(a,-span,-.03f,span,.17f,1.08f);
    d.panel(light,-span+.14f,-.062f,span-.14f,-.03f,.94f,.7f);
    for (float sign:{-1.f,1.f}) {
        const float u=sign*(door.w()*.5f+.16f);
        d.panel(a,u-.085f,-y+.035f,u+.085f,-.03f,.19f);
        d.panel(b,u-.029f,-y+.075f,u+.029f,-.04f,.213f,.19f);
    }
    switch(style) {
        case Style::Deco: {
            const float size=std::min(span*.95f,h*.77f);
            d.panel(dark,-size,.17f,size,.27f+size,.13f);
            for (int k=-5;k<=5;++k) {
                const float t=k*.276f;
                d.brace(b,.19f*std::sin(t),.2f+.19f*std::cos(t),size*std::sin(t),
                        .2f+size*std::cos(t),.082f,.22f);
            }
            d.panel(b,-span,.03f,span,.09f,1.12f,1.08f);
            break;
        }
        case Style::Sail:
            for (int k=-3;k<=3;++k) {
                const float u=span*k*.29f;
                const auto p=frame.at(u,.19f,.99f);
                const auto q=frame.at(u+.24f,.31f+h*(.31f+.086f*k),.04f);
                m.surface=a;
                m.beam(p,q,.064f*frame.right,.056f*frame.up);
            }
            d.panel(b,-span,.10f,span,.22f,1.19f,1.06f);
            break;
        case Style::Arcade: {
            const float rise=std::min(h-.27f,span*.8f);
            for (int i=0;i<16;++i) {
                const float t=.19634954f*i,z=t+.19634954f;
                d.brace(a,.95f*span*std::cos(t),.18f+rise*std::sin(t),
                          .95f*span*std::cos(z),.18f+rise*std::sin(z),.24f,.29f);
            }
            d.panel(a,-.16f,rise-.11f,.16f,rise+.26f,.37f);
            break;
        }
        case Style::Truss:
            for (int i=0;i<6;++i) {
                const float u=span*(float(i)/3.f-1.f),v=u+span/3.f;
                const float top=std::min(1.13f,h);
                d.brace(a,u,.2f,v,top,.09f,.48f);
                d.brace(a,v,.2f,u,top,.09f,.48f);
                d.panel(b,u-.046f,.16f,u+.046f,top,.51f);
            }
            d.panel(b,-span,.09f,span,.2f,1.12f,1.08f);
            break;
        case Style::Pagoda:
            for (int i=0;i<3;++i) {
                const float width=span*(1.f-i*.21f);
                const float base=.20f+.285f*i;
                d.panel(b,-width*.88f,base-.07f,width*.88f,base+.09f,.89f-i*.17f);
                d.panel(a,-width,base+.09f,width,base+.19f,1.22f-i*.21f);
                for (float sign:{-1.f,1.f})
                    d.brace(a,sign*width,base+.14f,sign*(width+.27f),base+.29f,.095f,1.22f-i*.21f);
            }
            break;
        case Style::Lantern: {
            const float rise=std::min(h,2.1f);
            const float mid=.5f*(rise+.18f);
            d.panel(light,-.14f,.39f,.14f,rise-.19f,.27f);
            for (float sign:{-1.f,1.f}) {
                d.brace(b,0,.18f,sign*.59f,mid,.096f,.39f);
                d.brace(b,0,rise,sign*.59f,mid,.096f,.39f);
                for (int i=1;i<5;++i) {
                    const float u=span*.2f*i*sign;
                    d.panel(b,u-.044f,-.02f,u+.044f,.19f,1.15f,1.08f);
                }
            }
            break;
        }
        case Style::Twins:
            for (int i=0;i<4;++i) {
                const float base=.2f+.22f*i;
                d.panel(b,-span,base,-.16f,base+.09f,1.16f-.19f*i);
                d.panel(a,.16f,base,span,base+.09f,1.16f-.19f*i);
            }
            d.panel(light,-.052f,.2f,.052f,.96f,.56f);
            break;
        default: break;
    }
}

}
