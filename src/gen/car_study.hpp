#pragma once
#include "gen/car_fascia.hpp"
#include "gen/motorcycle_study.hpp"

namespace gen::study {

constexpr Model bases[]{Model::Executive,Model::Coupe,Model::Suv,Model::Sedan,Model::Estate};

inline Out coach(int group, int option) {
    using namespace car_detail;
    constexpr glm::vec3 colours[][3]{
        {{.12f,.25f,.37f},{.08f,.16f,.245f},{.44f,.44f,.48f}},
        {{.69f,.14f,.065f},{.7f,.11f,.046f},{.093f,.33f,.39f}},
        {{.16f,.29f,.19f},{.2f,.29f,.245f},{.73f,.67f,.55f}},
        {{.38f,.16f,.12f},{.13f,.425f,.395f},{.53f,.075f,.058f}},
        {{.35f,.38f,.42f},{.53f,.305f,.11f},{.275f,.38f,.52f}}
    };
    const auto model=bases[group];
    const auto color=colours[group][option];
    if (!option) {
        auto stock=carMesh(model,0);
        for (auto& v : stock) if (v.material==std::uint32_t(Material::CarPaint)) v.color*=color;
        return stock;
    }
    const bool heritage=group>=3, alt=option==2;
    const auto spec=carSpec(model);
    auto s=shapeOf(model);
    // Keep axle centres and rolling radius identical to the comparison car.
    if (group==0) {
        s.nose=alt?.78f:.935f; s.roof=alt?1.435f:1.55f; s.endRound=alt?.474f:.204f;
        s.wsBase=alt?1.42f:1.11f; s.roofFront=.29f; s.roofRear=alt?-.946f:-1.285f;
        s.blBase=alt?-2.33f:-1.758f; s.tumble=alt?.149f:.078f;
    } else if (group==1) {
        s.roof=alt?1.325f:1.278f; s.nose=.71f; s.tail=alt?.99f:.81f;
        s.wsBase=alt?1.22f:.925f; s.roofFront=alt?.21f:-.135f;
        s.roofRear=alt?-.64f:-.833f; s.blBase=alt?-1.57f:-2.09f; s.endRound=alt?.235f:.48f;
    } else if (group==2) {
        s.endRound=alt?.18f:.39f; s.nose=alt?1.08f:.943f; s.tumble=alt?.051f:.12f;
        s.roof=alt?1.883f:1.625f; s.roofRear=alt?-1.95f:-1.29f; s.roofFront=alt?.86f:.25f;
        s.blBase=-2.24f; s.tail=1.09f;
    } else if (group==3) {
        s.nose=.823f; s.wsBase=.81f; s.roofFront=alt?.083f:.395f; s.belt=.906f;
        s.roofRear=alt?-.87f:-1.15f; s.blBase=alt?-1.8f:-1.44f; s.endRound=alt?.17f:.42f;
        s.tumble=alt?.127f:.066f; s.roof=alt?1.339f:1.567f;
    } else {
        s.nose=.872f; s.tail=.93f; s.endRound=alt?.24f:.134f; s.wsBase=.965f;
        s.roofFront=alt?.21f:.492f; s.roofRear=alt?-1.34f:-2.00f; s.tumble=.071f;
        s.blBase=-2.32f; s.roof=alt?1.397f:1.591f;
    }
    const float w=s.width*.5f,half=s.length*.5f;
    Out out;
    MeshBuilder m(out);
    const Surface paint{Material::CarPaint,color};
    const Surface ivory{Material::TrimPaint,{.861f,.816f,.673f}};
    const auto metal=heritage||group==0?steel:dark;
    const Lining lining{cabinOf(s).liningFrom,s.wsBase+.05f,dark,dark};
    loftBody(m,s,0,paint,kClearGlass,&lining);
    if ((heritage&&!alt)||(group==2&&alt))
        for (auto& v : out) if (v.material==std::uint32_t(Material::CarPaint) && v.pos.y>s.roof-.085f)
            v.color=heritage?ivory.tint:dark.tint;
    addInterior(m,s,model,true,false);
    for (float end : {-1.f,1.f}) {
        const float h=end<0?s.tail-.27f:s.sill+.17f;
        m.surface=dark;
        m.box({0,h,end*(half+.071f)},{.268f,.075f,.012f});
        m.surface=ivory;
        m.box({0,h,end*(half+.085f)},{.249f,.055f,.005f});
        m.surface=dark;
        for (int k=-3;k<=3;++k) {
            const float x=k*.054f;
            m.box({x,h,end*(half+.092f)},{.012f,.026f,.003f});
            m.box({x+.012f,h+(k%2?.014f:-.014f),end*(half+.092f)},{.011f,.006f,.003f});
        }
    }
    for (float side : {-1.f,1.f}) {
        for (float end : {-1.f,1.f}) {
            const Fascia face{m,s,end,side};
            const float top=end>0?s.nose:s.tail;
            const float y=top-.205f;
            const float edge=w-.103f;
            if (heritage) {
                face.strip(steel,0,edge,s.sill+.119f,s.sill+.139f,.052f,.05f,.079f,16,.095f);
                if (end>0) {
                    face.strip(steel,0,.485f,y,y,.131f,.123f,.027f,4,.034f);
                    face.strip(dark,0,.469f,y,y,.116f,.108f,.031f,4);
                    for (int j=-3;j<=3;++j) face.strip(steel,0,.469f,y+.029f*j,y+.029f*j,.004f,.004f,.039f,4);
                    for (float x : {.565f,.757f}) {
                        if (group==3 && !alt && x<.6f) continue;
                        const float r=group==3&&!alt?.124f:.087f;
                        face.lens(steel,x,y,r+.013f,.05f);
                        face.lens(white,x,y,r,.061f);
                    }
                } else {
                    for (float x : {.55f,.712f}) {
                        face.lens(steel,x,y,.078f,.044f);
                        face.lens(stop,x,y,.064f,.052f);
                    }
                }
            } else {
                const bool grille=end>0 && !alt && group==0;
                face.strip(dark,0,edge,y,y+.047f,.073f,.048f,.031f,18,.04f);
                face.strip(end>0?white:stop,end>0&&!alt?.45f:.014f,edge,y+.018f,y+.065f,.013f,.019f,.044f,16,.01f);
                if (alt||group==1)
                    for (int j=0;j<4;++j)
                        face.strip(end>0?white:stop,.576f+.055f*j,.613f+.055f*j,y-.015f,y-.011f,.012f,.012f,.045f,3);
                else face.strip(end>0?white:stop,edge-.047f,edge,y+.062f,y-.063f,.014f,.016f,.05f,4);
                face.strip(metal,0,edge,s.sill+.11f,s.sill+.13f,.036f,.029f,.048f,15,.082f);
                if (grille) {
                    face.strip(steel,0,.42f,y-.057f,y-.057f,.167f,.154f,.054f,6,.053f);
                    face.strip(dark,0,.408f,y-.057f,y-.057f,.15f,.14f,.056f,6);
                    for (int j=0;j<13;++j) {
                        const float x=.031f*j+.012f;
                        face.strip(steel,x,x+.009f,y-.057f,y-.057f,.144f,.144f,.066f);
                    }
                } else if (end>0) {
                    face.strip(dark,0,.48f,s.sill+.21f,s.sill+.19f,.058f,.036f,.021f,6);
                }
            }
            const glm::vec3 hub(side*spec.track,s.wheelR,end*.5f*s.wheelbase);
            auto wheel=carWheel(model);
            for (auto v : wheel) {
                v.pos.x*=side; v.pos.z*=side;
                v.normal.x*=side; v.normal.z*=side;
                v.pos+=hub;
                out.push_back(v);
            }
            const auto c=hub+glm::vec3(side*.126f,0,0);
            axle(out,c,s.wheelR*.721f,.006f,heritage?ivory:dark);
            hoop(out,c+glm::vec3(side*.015f,0,0),s.wheelR*.702f,.012f,steel);
            const int n=heritage?16:group==0?13:6;
            for (int i=0;i<n;++i) {
                const float a=2*pi*i/n;
                const auto point=[&](float t,float r){return c+glm::vec3(side*.011f,r*std::cos(t),r*std::sin(t));};
                rod(out,point(a,.047f),point(a+(alt?.245f:0.f),s.wheelR*.69f),heritage?.006f:.014f,steel);
                if (n==6) rod(out,point(a,.065f),point(a-.18f,s.wheelR*.69f),.009f,steel);
            }
            axle(out,c,heritage?.124f:.056f,.032f,steel);
        }
        m.surface=metal;
        m.box({side*(w-.016f),s.sill+.073f,0},{.028f,.039f,s.wheelbase*.5f-s.wheelR-.073f});
        m.surface=metal;
        for (float z : {s.roofFront-.615f,s.roofRear+.115f}) {
            if (z==s.roofRear+.115f && (group==1||group==3)) continue;
            m.box({side*(sectionAt(s,z).halfWidth+.006f),s.belt-.092f,z},{.017f,.017f,.098f});
        }
        const float divide=s.roofFront-.8f;
        const auto seam=[&](float h) {
            return glm::vec3(side*(sectionAt(s,divide).halfWidth+.003f),h,divide);
        };
        rod(out,seam(s.sill+.13f),seam(s.belt-.069f),.004f,dark);
        if (group==1 || heritage) {
            const float port=side*(w-.335f);
            tube(out,{{-half-.133f,s.sill+.047f,.073f,.041f,port},{-half+.1f,s.sill+.047f,.073f,.041f,port}},steel,12);
            tube(out,{{-half-.137f,s.sill+.047f,.063f,.032f,port},{-half-.11f,s.sill+.047f,.063f,.032f,port}},dark,12);
        }
        const float z=s.wsBase-.254f;
        rod(out,{side*(w-.137f),s.belt,z},{side*(w+.062f),s.belt+.139f,z},.023f,metal);
        tube(out,{{z-.076f,s.belt+.14f,.111f,.059f,side*(w+.086f)},
                  {z+.072f,s.belt+.14f,.082f,.043f,side*(w+.086f)}},metal,12);
        if (group==2||group==4) {
            const float rail=side*(w-.33f);
            rod(out,{rail,s.roof+.045f,s.roofRear},{rail,s.roof+.045f,s.roofFront},.022f,metal);
            for (float at : {s.roofRear+.16f,s.roofFront-.16f})
                rod(out,{rail,s.roof-.065f,at},{rail,s.roof+.048f,at},.026f,metal);
        }
        if (heritage) {
            for (int k=0;k<24;++k) {
                const auto pin=[&](int i) {
                    const float t=glm::mix(-half+.193f,half-.193f,i/24.f);
                    const auto p=sectionAt(s,t);
                    return glm::vec3(side*(p.halfWidth+.008f),p.top-.16f,t);
                };
                rod(out,pin(k),pin(k+1),.012f,steel);
            }
        }
    }
    for (auto& v : out)
        if (v.material==std::uint32_t(Material::CarPaint)) v.windowId=0x4D455441u;
    return out;
}
}
