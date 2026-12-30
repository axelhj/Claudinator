#pragma once

#include "gen/interior.hpp"
#include "gen/facility_finish.hpp"

namespace gen::facility {

// These are close-up finishes on the room furniture. No independent
// bodies, layout or details are emitted for wrecked floors or previews.
inline void notes(MeshBuilder& m,const Frame& f) {
    m.surface=enamel;
    m.block(f,{{-.122f,-.161f},{.122f,.161f}},0,.027f);
    m.surface=navy;
    for (int i=0;i<5;++i) {
        const float y=.103f-i*.031f;
        m.face(f,{{-.094f,y},{.091f-(i%3)*.033f,y+.014f}},.033f);
    }
    m.surface=red;
    m.face(f,{{.013f,-.104f},{.089f,-.064f}},.034f);
}

inline void chart(MeshBuilder& m,const Frame& f,float depth) {
    m.surface={Material::TrimPaint,{.732f,.806f,.697f}};
    m.face(f,{{-.29f,-.329f},{.29f,.329f}},depth);
    m.surface=olive;
    m.polygon(f,{{-.276f,-.202f},{-.131f,-.137f},{.024f,.267f},{-.202f,.163f}},depth+.005f);
    m.polygon(f,{{.137f,-.269f},{.258f,-.076f},{.08f,.041f}},depth+.005f);
    m.surface={Material::TrimPaint,{.032f,.368f,.687f}};
    m.polygon(f,{{-.147f,-.319f},{-.092f,-.319f},{.13f,.321f},{.027f,.321f}},depth+.011f);
    m.surface=red;
    m.polygon(f,{{-.277f,.032f},{.238f,-.149f},{.232f,-.119f},{-.273f,.054f}},depth+.017f);
    for (auto v:{glm::vec2(-.158f,.012f),glm::vec2(.127f,-.087f)})
        m.face(f,{v-.035f,v+.035f},depth+.023f);
}

inline void quarters(MeshBuilder& m,float side,float y,int index) {
    for (int i=0;i<6;++i) {
        const Frame door{{side*7.323f,y+1.336f,(i-2.5f)*.71f},{0,0,side},{0,1,0},{-side,0,0}};
        m.surface=iron;
        m.block(door,{{-.164f,-.098f},{.164f,.098f}},-.019f,.012f);
        m.surface=enamel;
        const char number[]{char('1'+index),char('1'+i)};
        lettering::text(m,door,0,0,.022f,{number,2},.121f,false);
    }
    if (!index) {
        chart(m,{{side*4.09f,y+1.575f,-2.496f}},0);
        const Frame table{{side*3.431f,y+.814f,.296f},{1,0,0},{0,0,-1},{0,1,0}};
        chart(m,table,.007f);
        for (float end:{-1.f,1.f})
            notes(m,{table.at(.273f*end,1.023f*end,0),table.right,table.up,table.out});
        return;
    }
    for (float mid:{-2.04f,3.26f}) for (float z:{-2.15f,0.f,2.15f}) {
        const Frame bed{{mid*side,y,z}};
        m.surface=iron;
        m.box(bed.at(0,.154f,0),{.553f,.117f,.384f},kNoBottom);
        for (float end:{-1.f,1.f}) {
            m.surface=zinc;
            m.box(bed.at(.34f*end,.157f,.391f),{.047f,.066f,.019f},kNoBack);
            // A small guard rail on the top bunk, shorter than the full
            // bed to keep the ladder end open.
            m.surface=iron;
            const float edge=.466f*end;
            m.box(bed.at(-side*.288f,1.889f,edge),{.723f,.021f,.02f});
            for (float x:{-.24f,.408f})
                m.box(bed.at(x*side,1.663f,edge),{.021f,.22f,.021f});
        }
        m.surface={Material::Cloth,{.616f,.605f,.509f}};
        for (float h:{.559f,1.659f}) for (float x:{.391f,.459f})
            m.quad(bed.at(side*x,h,0),{.016f,0,0},{0,0,-.453f});
    }
}

inline void camera(MeshBuilder& m,const Frame& f,char number) {
    // The operator's monitor looks towards the rear, the cue hood and
    // lens towards the desk. Use the existing rolling pedestal footprint.
    m.surface=iron;
    m.block(f,{{-.281f,1.367f},{.281f,1.678f}},-.556f,-.406f,kAllFaces);
    m.block(f,{{-.213f,1.386f},{.213f,1.626f}},.383f,.461f);
    m.surface=navy;
    m.face(f,{{-.193f,1.407f},{.193f,1.602f}},.471f);
    m.surface=enamel;
    for (int i=-2;i<=2;++i) {
        const float x=i*.061f;
        m.face(f,{{x-.02f,1.435f},{x+.019f,1.503f+(i%2)*.028f}},.478f);
    }
    m.surface=beacon;
    m.face(f,{{-.164f,1.42f},{.168f,1.437f}},.486f);
    m.block(f,{{-.045f,1.704f},{.045f,1.754f}},-.049f,.052f,kNoBottom);
    for (float side:{-1.f,1.f}) {
        const Frame edge{f.at(.243f*side,1.525f,0),-side*f.out,f.up,side*f.right};
        m.surface=enamel;
        lettering::text(m,edge,0,0,.009f,{&number,1},.197f,false);
        m.surface=zinc;
        m.beam(f.at(side*.254f,1.468f,.257f),f.at(side*.267f,1.245f,.627f),
               f.right*.026f,f.up*.032f);
    }
    const Frame lens{f.at(0,1.52f,-.567f),-f.right,f.up,-f.out};
    m.surface=navy;
    m.block(lens,{{-.214f,-.111f},{.214f,.111f}},.004f,.123f,kAllFaces);
    m.surface=iron;
    m.face(lens,{{-.153f,-.087f},{.153f,.087f}},.134f);
    m.surface={Material::TrimPaint,{.043f,.214f,.274f}};
    m.face(lens,{{-.073f,-.068f},{.073f,.068f}},.145f);
}

inline void studio(MeshBuilder& m,float side,float y) {
    const Frame backdrop{{side*3.16f,y,-4.271f}};
    m.surface=lamp;
    lettering::text(m,backdrop,0,2.608f,.056f,"NEWS",.561f,false);
    networkMark(m,{backdrop.at(-1.819f,2.623f,.052f)},.37f);
    m.surface=red;
    m.face(backdrop,{{2.414f,2.549f},{3.278f,2.916f}},.027f);
    m.surface=lamp;
    lettering::text(m,backdrop,2.844f,2.727f,.041f,"LIVE",.231f,false);
    for (float x:{1.65f,4.67f}) {
        camera(m,{{side*x,y,1.97f}},x<3 ? '1' : '2');
        notes(m,{{side*(x+(x<3 ? .564f : -.564f)),y+1.094f,-2.18f},{1,0,0},{0,0,-1},{0,1,0}});
    }
    // Continuous studio truss and a backlight above the scene wall.
    m.surface=iron;
    for (float z:{-.18f,-.022f})
        m.box({side*3.16f,y+3.683f,z},{3.277f,.043f,.043f});
    m.box(backdrop.at(0,3.193f,.026f),{3.568f,.093f,.263f});
    m.surface=lamp;
    m.quad(backdrop.at(0,3.079f,.181f),backdrop.right*3.432f,backdrop.out*.053f);
    const Frame desk{{side*3.16f,y,-1.639f}};
    m.surface=navy;
    m.face(desk,{{-1.727f,.356f},{1.727f,.942f}},.014f);
    m.surface=lamp;
    lettering::text(m,desk,.252f,.638f,.028f,"NEWS",.328f,false);
    networkMark(m,{desk.at(-.631f,.638f,.037f)},.214f);
}

inline void reception(MeshBuilder& m,float side,float y,float end) {
    const Frame counter{{3.83f*side,y,end-1.752f}};
    m.surface=lamp;
    lettering::text(m,counter,.337f,.693f,.017f,"NEWS",.452f,false);
    networkMark(m,{counter.at(-.844f,.693f,.028f)},.304f);
    notes(m,{counter.at(-.351f,1.184f,-.432f),counter.right,-counter.out,counter.up});
    // Alternating headlines, live frames and readouts on paired monitors.
    for (float x:{2.34f,5.1f}) for (float z:{-3.35f,.48f}) {
        for (int i:{-1,1}) {
            const Frame screen{{(x+i*.398f)*side,y+1.261f,z-.133f}};
            if (i<0) networkMark(m,screen,.143f);
            else {
                m.surface=enamel;
                for (int row=0;row<4;++row) {
                    const float h=.113f-row*.063f;
                    m.face(screen,{{-.304f,h},{.281f-row*.045f,h+.022f}});
                }
            }
        }
        notes(m,{{side*(x+.769f),y+.814f,z+.115f},{1,0,0},{0,0,-1},{0,1,0}});
    }
}

inline void furnished(MeshBuilder& m,const InteriorPlan& p,int floor,float y) {
    const float side=p.stairs && p.stairs->centre().x>0.f ? -1.f : 1.f;
    if (p.facility==Facility::Barracks) quarters(m,side,y,floor);
    else if (floor) studio(m,side,y);
    else reception(m,side,y,p.floors.front().bounds.max.y-.38f);
}

} // namespace gen::facility
