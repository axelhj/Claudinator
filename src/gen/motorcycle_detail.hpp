#pragma once

#include "gen/motorcycle_bars.hpp"

namespace gen::bike::detail {

inline void mudguard(Out& out, Model model, bool front) {
    const bool low=model==Model::CruiserBike;
    const auto hub=glm::vec3(0,.335f,front ? (low ? .87f : .72f) : -.72f);
    const auto paint=front ? Surface{Material::CarPaint,{1,1,1}} : dark;
    const float width=front ? .078f : low ? .106f : .099f;
    const auto point=[&](int i,int j) {
        const float u=j*.2f;
        const auto r=radial((front ? -1.08f : -.92f)+.048f*i);
        const auto n=glm::normalize(r+.38f*u*right);
        return Vertex{hub+(.376f-.015f*u*u)*r+width*u*right,n,{u,i*.025f},paint.tint,
                      std::uint32_t(paint.material),0};
    };
    for (int i=0;i<40;++i) {
        for (int j=-5;j<5;++j) {
            const auto a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);
            out.insert(out.end(),{a,b,c,a,c,d});
            const auto inside=a.pos+a.normal;
            tri(out,a.pos,c.pos,b.pos,inside,dark);
            tri(out,a.pos,d.pos,c.pos,inside,dark);
        }
        for (int j : {-5,5}) rod(out,point(i,j).pos,point(i+1,j).pos,.004f,low ? steel : dark);
    }
}

inline void frontFork(Out& forkMesh, Out& axleMesh, Model model) {
    const bool super=model==Model::SuperBike,low=model==Model::CruiserBike;
    MeshBuilder m(axleMesh);
    for (float side : {-1.f,1.f}) {
        const auto x=side*right;
        const glm::vec3 hub(0,.335f,low ? .87f : .72f),fork(side*.114f,1.04f,.43f);
        const auto root=hub+.114f*x;
        const auto slider=glm::mix(root,fork,.41f);
        shaft(forkMesh,root,slider,.024f,steel,20);
        shaft(forkMesh,slider,fork,.034f,super ? gold : steel,24);
        for (float t : {.415f,.455f,.84f,.96f})
            shaft(forkMesh,glm::mix(root,fork,t),glm::mix(root,fork,t+.028f),.041f,alloy,20);
        const auto caliper=hub+.092f*x-.127f*ahead+.046f*vertical;
        m.surface=super ? gold : red;
        m.box(caliper,{.026f,.055f,.029f});
        shaft(axleMesh,caliper,glm::mix(root,fork,.135f),.018f,alloy);
        for (float t : {-1.f,1.f}) {
            const auto pin=caliper+.03f*t*vertical;
            shaft(axleMesh,pin,pin+.03f*x,.01f,steel,6);
        }
        const auto hose=caliper+.076f*vertical;
        shaft(axleMesh,caliper,hose,.007f,black);
        shaft(axleMesh,hose,glm::mix(root,fork,.89f)-.048f*ahead,.006f,black);
    }
}

inline void engine(Out& out, Model model) {
    const bool super=model==Model::SuperBike,low=model==Model::CruiserBike;
    const auto trim=low ? steel : alloy;
    const glm::vec3 centre(0,.445f,super ? .047f : .01f);
    for (float side : {-1.f,1.f}) {
        const auto x=side*right;
        const auto caseAt=centre+x*(super ? .221f : .201f);
        shaft(out,caseAt-.038f*x,caseAt+.004f*x,.119f,trim,36);
        shaft(out,caseAt,caseAt+.009f*x,.091f,super ? bronze : dark,36);
        shaft(out,caseAt+.008f*x,caseAt+.015f*x,.073f,trim,36);
        shaft(out,caseAt+.015f*x,caseAt+.022f*x,.032f,alloy,24);
        shaft(out,caseAt+.022f*x,caseAt+.026f*x,.016f,steel,6);
        for (int i=0;i<10;++i) {
            const auto p=caseAt+.104f*radial(i*2*pi/10);
            shaft(out,p,p+.013f*x,.008f,dark,6);
            shaft(out,p+.013f*x,p+.015f*x,.005f,steel,6);
        }
        // Ribbed head covers and spark plug leads on the exposed V twin.
        if (!super) for (float bank : {-1.f,1.f}) {
            const auto up=glm::normalize(vertical+.65f*bank*ahead);
            const auto head=glm::vec3(.118f*side,.684f,.178f*bank);
            shaft(out,head-.17f*up,head,.073f,dark,20);
            for (int k=0;k<6;++k) {
                const auto p=head-.024f*k*up;
                shaft(out,p-.006f*up,p,.087f,trim,20);
            }
            shaft(out,head,head+.031f*up,.077f,alloy,20);
            const auto plug=head+.048f*x;
            shaft(out,plug,plug+.056f*up,.012f,black);
            shaft(out,plug+.056f*up,head-.165f*bank*ahead,.006f,black);
        }
        // Coil spring around the original rear damper.
        const glm::vec3 rear(.114f*side,.335f,-.72f),top(.114f*side,.72f,-.41f);
        const auto normal=glm::normalize(glm::cross(top-rear,right));
        const auto coil=[&](int i) {
            const float a=2*pi*i/10;
            return glm::mix(rear,top,.26f+.0068f*i)+.043f*(std::cos(a)*right+std::sin(a)*normal);
        };
        for (int i=0;i<90;++i) rod(out,coil(i),coil(i+1),.006f,super ? red : steel);
        shaft(out,rear,glm::mix(rear,top,.29f),.048f,alloy);
        shaft(out,glm::mix(rear,top,.87f),top,.048f,alloy);
        const auto peg=super ? glm::vec3(side*.265f,.39f,-.27f) : glm::vec3(side*.265f,.362f,low ? -.05f : -.19f);
        shaft(out,peg-.099f*x,peg+.04f*x,.021f,black);
        for (int k=-3;k<=3;++k) {
            const auto p=peg+.011f*k*x;
            shaft(out,p,p+.004f*x,.024f,study::tire);
        }
        const auto pedal=peg-.038f*x+.129f*ahead;
        shaft(out,peg-.058f*x,pedal,.009f,alloy);
        shaft(out,pedal,pedal+.047f*x,.014f,black);
        if (!super) {
            const glm::vec3 pipe(.223f*side,.369f,-.874f);
            shaft(out,pipe,pipe+.032f*ahead-.008f*vertical,.066f,alloy,24);
            const auto a=glm::vec3(.16f*side,.602f,.214f), elbow=glm::vec3(.211f*side,.225f,.149f);
            const auto b=glm::vec3(.217f*side,.251f,-.47f);
            const auto u=glm::mix(a,elbow,.81f), v=glm::mix(elbow,b,.15f);
            shaft(out,a,u,.037f,trim,20);
            for (int j=0;j<8;++j) {
                const auto bend=[&](float t) {
                    return glm::mix(glm::mix(u,elbow,t),glm::mix(elbow,v,t),t);
                };
                shaft(out,bend(j/8.f),bend((j+1)/8.f),.037f,trim,16);
            }
            shaft(out,v,b,.037f,trim,20);
        } else {
            // Recessed intake mesh behind the paired running lamps.
            for (int k=0;k<6;++k) {
                const auto p=glm::vec3(0,.907f+.021f*k,.668f+.011f*k);
                rod(out,p,p+.113f*x,.011f,dark);
            }
            const auto vent=glm::vec3(.232f*side,.437f,-.109f);
            for (int i=0;i<3;++i) {
                const auto p=vent+.059f*i*vertical;
                rod(out,p,p+.042f*x+.114f*vertical+.281f*ahead,.005f,alloy);
                shaft(out,p-.03f*x,p+.004f*x,.008f,steel,6);
            }
        }
    }
    // Top and return runs of the chain line up with the rear sprocket.
    for (float s : {-1.f,1.f}) {
        const glm::vec3 a(-.079f,.335f+s*.12f,-.72f),b(-.079f,.42f+s*.065f,-.148f);
        rod(out,a,b,.009f,dark);
        for (int i=0;i<24;++i)
            rod(out,glm::mix(a,b,i/24.f),glm::mix(a,b,(i+.72f)/24.f),.011f,bronze);
    }
}

inline void saddleTrim(Out& out, Model model) {
    const bool low=model==Model::CruiserBike,super=model==Model::SuperBike;
    constexpr Surface seam{Material::Cloth,{.68f,.47f,.27f}};
    constexpr Surface leather{Material::Cloth,{.18f,.077f,.036f}};
    const float h=low ? .663f : .795f;
    const Ring classic[]={{-.81f,.833f,.046f,.044f},{-.58f,.817f,.173f,.086f},
                          {-.33f,h,.179f,.05f},{-.115f,h,.144f,.062f}};
    const Ring sport[]={{-.69f,1.002f,.098f,.013f},{-.484f,.894f,.143f,.029f},
                        {-.345f,.828f,.159f,.042f},{-.14f,.811f,.141f,.041f}};
    const auto section=[&](float t,float angle) {
        const auto* rings=super ? sport : classic;
        const int i=std::min(2,int(t));
        const auto at=[&](const Ring& r) {
            return glm::vec3(std::sin(angle)*r.rx,r.cy+std::cos(angle)*r.ry,r.z);
        };
        return glm::mix(at(rings[i]),at(rings[i+1]),t-i);
    };
    for (float s : {-1.f,1.f}) {
        for (int k=0;k<3;++k)
            shaft(out,section(k,s*1.35f),section(k+1,s*1.35f),.006f,super ? red : leather);
        for (int k=0;k<40;++k)
            rod(out,section(k*.075f,s*1.18f),section((k+.61f)*.075f,s*1.18f),.0017f,seam);
        if (low) {
            const auto at=glm::vec3(.238f*s,.65f,-.657f);
            for (float end : {-1.f,1.f}) {
                const auto strap=at+vertical*.065f+.125f*end*ahead;
                MeshBuilder m(out);
                m.surface=leather;
                m.box(strap,{.121f,.079f,.015f});
                m.surface=bronze;
                m.box(strap+right*(.121f*s),{.006f,.012f,.02f});
            }
        }
    }
    if (!super) for (int i=1;i<13;++i) {
        const float t=.23f+i*.182f;
        for (int j=-5;j<5;++j) rod(out,section(t,j*.221f),section(t,(j+1)*.221f),.0025f,leather);
    }
    const auto lid=glm::vec3(0,super ? 1.078f : 1.009f,.123f);
    shaft(out,lid-.03f*vertical,lid+.01f*vertical,.062f,alloy,32);
    shaft(out,lid+.01f*vertical,lid+.013f*vertical,.051f,steel,32);
    shaft(out,lid+.013f*vertical,lid+.016f*vertical,.036f,dark,24);
    for (int i=0;i<6;++i) {
        const float a=i*2*pi/6;
        const auto p=lid+.045f*glm::vec3(std::cos(a),0,std::sin(a));
        shaft(out,p,p+.016f*vertical,.004f,alloy,6);
    }
}

}
