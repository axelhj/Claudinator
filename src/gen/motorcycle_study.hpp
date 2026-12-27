#pragma once
#include "gen/shapes.hpp"
#include "mesh.hpp"
#include <numbers>
#include <cmath>

namespace gen::study {

constexpr Surface steel{Material::Aluminum,{.82f,.81f,.78f}}, dark{Material::TrimPaint,{.054f,.062f,.072f}};
constexpr Surface tire{Material::Rubber,{.13f,.13f,.14f}}, stop{Material::Lamp,{1.14f,.014f,.009f}};
constexpr Surface white{Material::Lamp,{1.03f,1.12f,1.17f}}, gold{Material::TrimPaint,{.83f,.52f,.18f}};
constexpr float pi = std::numbers::pi_v<float>;

inline void axle(Out& out, glm::vec3 hub, float radius, float width, Surface material) {
    const auto start=out.size();
    tube(out,{{-width,0,radius,radius},{width,0,radius,radius}},material,24);
    for (auto k=start;k<out.size();++k) {
        auto& v=out[k];
        v.pos=hub+glm::vec3(v.pos.z,v.pos.y,-v.pos.x);
        v.normal={v.normal.z,v.normal.y,-v.normal.x};
    }
}

inline void hoop(Out& out, glm::vec3 hub, float radius, float thickness, Surface finish,
                 float from=0.f, float arc=2*pi) {
    const auto point = [&](int i,int j) {
        const float a=from+arc*i/36.f, b=2*pi*j/10.f;
        const glm::vec3 r(0,std::cos(a),std::sin(a));
        const auto n=r*std::cos(b)+glm::vec3(std::sin(b),0,0);
        return Vertex{hub+radius*r+thickness*n,n,{float(i)/36,float(j)/10},finish.tint,std::uint32_t(finish.material),0};
    };
    for (int i=0;i<36;++i) for (int j=0;j<10;++j) {
        const auto a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);
        out.insert(out.end(),{a,b,c,a,c,d});
    }
}

// Four independent silhouettes on two wheelbases. These are review meshes only.
inline Out motorcycle(int version) {
    const bool cafe=version==0, cruiser=version==1, race=version==2, trail=version==3;
    const bool classic=cafe||cruiser;
    const float rake=cruiser?.87f:trail?.785f:.72f;
    const auto paint=Surface{Material::CarPaint,cafe?glm::vec3(.07f,.32f,.25f):cruiser?glm::vec3(.48f,.085f,.035f):
                             race?glm::vec3(.83f,.072f,.043f):glm::vec3(.91f,.56f,.075f)};
    const Surface saddle{Material::Cloth,classic?glm::vec3(.34f,.15f,.073f):glm::vec3(.09f,.1f,.12f)};
    const auto trim=classic?steel:dark;
    Out out;
    MeshBuilder m(out);
    const auto bar=[&](glm::vec3 a,glm::vec3 b,float w,Surface s){rod(out,a,b,w,s);};
    for (float end : {-1.f,1.f}) {
        const bool front=end>0;
        const float r=front&&trail?.382f:.335f;
        const glm::vec3 hub(0,r,front?rake:-.72f);
        const float rubber=front?.064f:cruiser?.091f:.079f;
        hoop(out,hub,r-rubber,rubber,tire);
        hoop(out,hub,r-2.f*rubber+.013f,.02f,trail?gold:trim);
        axle(out,hub,.056f,.124f,steel);
        axle(out,hub+glm::vec3(.065f,0,0),.132f,.007f,steel);
        const int spokes=classic||trail?28:7;
        for (int i=0;i<spokes;++i) {
            const float a=i*2*pi/spokes;
            bar(hub+glm::vec3((i%2?.037f:-.037f),0,0),
                hub+glm::vec3(0,std::cos(a),std::sin(a))*(r-2.f*rubber),race?.014f:.004f,classic?steel:dark);
        }
        // Crown of the mudguard follows the tyre.
        for (int i=0;i<16;++i) {
            const auto edge=[&](int k) {
                const float a=(front?-1.08f:-.92f)+k*.12f;
                return hub+glm::vec3(0,std::cos(a),std::sin(a))*(r+.034f);
            };
            const auto a=edge(i),b=edge(i+1);
            m.surface=front?paint:dark;
            const glm::vec3 span(rubber+.008f,0,0);
            m.beam(a-span,b-span,2.f*span,glm::normalize((a+b)*.5f-hub)*.009f);
        }
        for (float side : {-1.f,1.f}) {
            const float x=side*.114f;
            const auto root=hub+glm::vec3(x,0,0);
            if (front) {
                const glm::vec3 tip(x,trail?1.18f:1.04f,.43f);
                bar(root,tip,.024f,steel);
                bar(glm::mix(root,tip,.41f),tip,.033f,classic?steel:gold);
                bar(tip,{side*.38f,cruiser?1.24f:tip.y,.29f},.018f,trim);
                bar({side*.32f,cruiser?1.194f:tip.y+.03f,.32f},{side*.435f,cruiser?1.27f:tip.y,.25f},.026f,tire);
                bar({x,.92f,.473f},{x,.36f,.25f},.031f,dark);
                bar({x,.92f,.473f},{x,.66f,-.41f},.036f,dark);
            } else {
                bar(root,{x,.39f,.18f},.042f,trim);
                bar(root,{x,.72f,-.41f},.033f,classic?steel:gold);
                bar({x,.74f,-.62f},{x,.39f,.02f},.036f,dark);
            }
        }
    }
    const float seat=cruiser?.663f:trail?.91f:.795f;
    tube(out,{{-.81f,.833f,.046f,.044f},{-.58f,.817f,.173f,.086f},{-.33f,seat,.179f,.05f},
              {-.115f,seat,.144f,.062f}},saddle,16);
    tube(out,{{-.23f,seat-.058f,.121f,.106f},{.025f,.84f,.222f,.16f},{.26f,.855f,.216f,.162f},
              {.42f,.854f,.136f,.09f}},paint,20);
    axle(out,{0,.445f,.01f},.164f,.19f,dark);
    axle(out,{0,.445f,.01f},.108f,.204f,trim);
    for (float s : {-1.f,1.f}) {
        bar({0,.42f,0},{0,.684f,s*.178f},.122f,dark);
        for (int j=0;j<6;++j) {
            m.surface=steel;
            m.box({0,.532f+j*.027f,s*(.064f+j*.021f)},{.168f,.006f,.095f});
        }
        bar({s*.16f,.602f,.214f},{s*.211f,.225f,.149f},.032f,trim);
        bar({s*.211f,.225f,.149f},{s*.217f,.251f,-.47f},.032f,trim);
        tube(out,{{-.918f,.38f,.06f,.06f,s*.224f},{-.395f,.246f,.072f,.072f,s*.217f}},trim,12);
        tube(out,{{-.925f,.38f,.045f,.045f,s*.224f},{-.90f,.38f,.045f,.045f,s*.224f}},dark,12);
        bar({s*.116f,.64f,-.43f},{s*.116f,seat-.031f,-.285f},.036f,dark);
        bar({s*.14f,.37f,.01f},{s*.21f,.226f,.017f},.021f,trim);
        const float mirrorY=cruiser?1.346f:trail?1.32f:1.168f;
        bar({s*.298f,mirrorY-.14f,.316f},{s*.368f,mirrorY,.42f},.009f,trim);
        tube(out,{{.39f,mirrorY,.063f,.041f,s*.38f},{.434f,mirrorY,.056f,.032f,s*.38f}},trim,10);
        bar({s*.17f,.362f,-.19f},{s*.31f,.362f,-.19f},.017f,tire);
        if (cruiser||trail) {
            m.surface=trail?steel:saddle;
            m.box({s*.238f,.625f,-.657f},{.113f,.147f,.236f});
            m.surface=dark;
            m.box({s*.238f,.73f,-.657f},{.119f,.015f,.242f});
        }
    }
    if (classic) {
        tube(out,{{.444f,.939f,.096f,.096f},{.628f,.939f,.128f,.128f}},trim,20);
        tube(out,{{.629f,.939f,.104f,.104f},{.65f,.939f,.099f,.099f}},white,20);
    } else {
        const float h=trail?1.1f:.965f;
        if (race) {
            tube(out,{{-.32f,.298f,.178f,.077f},{.24f,.36f,.243f,.143f},{.404f,.486f,.238f,.216f}},paint,18);
        }
        tube(out,{{.343f,.88f,.232f,.179f},{.56f,h,.223f,.162f},{.806f,h-.025f,.116f,.05f}},paint,16);
        tube(out,{{.33f,h+.18f,.161f,.065f},{.633f,h+.095f,.177f,.047f}},dark,16);
        for (float s : {-1.f,1.f}) {
            bar({s*.025f,h-.043f,.811f},{s*.174f,h+.035f,.715f},.018f,white);
            bar({s*.22f,.84f,.33f},{s*.22f,.448f,.173f},.068f,paint);
        }
        tube(out,{{-.885f,.899f,.092f,.045f},{-.45f,.788f,.161f,.071f}},paint,16);
    }
    m.surface=stop;
    m.box({0,race||trail?.896f:.821f,race||trail?-.89f:-.82f},{.082f,.025f,.016f});
    return out;
}
}
