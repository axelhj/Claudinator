#pragma once

#include "gen/motorcycle_wheel.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace gen::bike::detail {

constexpr Surface markings{Material::Lamp,{1.14f,1.20f,1.12f}};
constexpr Surface orange{Material::Lamp,{1.35f,.25f,.025f}};
constexpr glm::vec3 vertical(0,1,0), right(1,0,0), ahead(0,0,1);

inline float dialAngle(float kph) { return std::lerp(-2.31f,2.31f,std::clamp(kph/350.f,0.f,1.f)); }

inline glm::mat4 dial(Model model) {
    // Includes the cruiser fork offset. The face and needle use the same
    // transform on parked instances, traffic, and the player's bike.
    const auto at=model==Model::CruiserBike ? glm::vec3(0,1.237f,.341f) :
                  model==Model::SuperBike ? glm::vec3(0,1.137f,.326f) : glm::vec3(0,1.131f,.39f);
    return glm::rotate(glm::translate(glm::mat4(1),at),.55f,right);
}

inline Out needle() {
    Out out;
    rod(out,{0,-.013f,-.005f},{0,.064f,-.005f},.002f,orange);
    shaft(out,{0,0,-.009f},{0,0,0},.008f,steel,16);
    return out;
}

inline void transform(Out& out, std::size_t first, const glm::mat4& frame) {
    for (;first<out.size();++first) {
        auto& v=out[first];
        v.pos=glm::vec3(frame*glm::vec4(v.pos,1));
        v.normal=glm::mat3(frame)*v.normal;
    }
}

inline void digit(Out& out, glm::vec3 origin, int d) {
    constexpr int mask[]{0x3f,0x06,0x5b,0x4f,0x66,0x6d};
    constexpr glm::vec2 corners[]{{-1,2},{1,2},{1,0},{1,-2},{-1,-2},{-1,0}};
    const auto corner=[&](int i) { return origin+.00275f*glm::vec3(-corners[i].x,corners[i].y,0); };
    for (int i=0;i<7;++i)
        if (mask[d]&(1<<i)) rod(out,corner(i==6 ? 5 : i),corner(i==6 ? 2 : (i+1)%6),.00103f,markings);
}

inline void speedometer(Out& out, Model model, bool parked) {
    auto frame=dial(model);
    if (model==Model::CruiserBike) frame[3].z+=.075f; // Before shifting the entire frame.
    const auto start=out.size();
    shaft(out,.004f*ahead,.067f*ahead,.085f,dark,48);
    shaft(out,{},.013f*ahead,.081f,model==Model::SuperBike ? bronze : steel,56);
    shaft(out,-.001f*ahead,.004f*ahead,.074f,black,56);
    for (int i=0;i<=35;++i) {
        const auto angle=dialAngle(10.f*i);
        const glm::vec3 ray(-std::sin(angle),std::cos(angle),0);
        const bool major=i%5==0;
        rod(out,.071f*ray-.0022f*ahead,(major?.058f:.065f)*ray-.0022f*ahead,
            major ? .00158f : .00108f,i>=30 ? orange : markings);
        if (!major) continue;
        const auto at=.045f*ray-.002f*ahead;
        const int count=i>=10 ? 3 : i ? 2 : 1;
        int n=i*10;
        for (int k=0;k<count;++k,n/=10) digit(out,at+.009f*(k-.5f*(count-1))*right,n%10);
    }
    for (int i=-1;i<=1;++i) {
        const auto x=.009f*i*right-.031f*vertical;
        shaft(out,x-.003f*ahead,x,.0025f,i ? orange : markings,8);
    }
    if (parked) {
        const auto first=out.size();
        const auto hand=needle();
        out.insert(out.end(),hand.begin(),hand.end());
        transform(out,first,glm::rotate(glm::mat4(1),dialAngle(0),ahead));
    }
    transform(out,start,frame);
}

inline void bars(Out& out, Out& body, Model model, bool parked) {
    const bool low=model==Model::CruiserBike,super=model==Model::SuperBike;
    const auto finish=super ? alloy : steel;
    const glm::vec3 yoke(0,1.043f,.43f);
    shaft(out,yoke-.114f*right,yoke+.114f*right,.029f,finish,18);
    shaft(out,yoke,yoke+.046f*vertical,.031f,dark,16);
    shaft(out,yoke+.043f*vertical,yoke+.054f*vertical,.021f,steel,6);
    shaft(out,yoke,glm::vec3(0,low ? 1.235f : 1.12f,.433f),.022f,alloy);
    speedometer(out,model,parked);
    MeshBuilder m(out);
    for (float side : {-1.f,1.f}) {
        const auto x=side*right;
        const auto fork=yoke+x*.114f;
        const auto grip=x*.374f+vertical*(low ? 1.234f : 1.05f)+ahead*(low ? .286f : .288f);
        const auto axis=glm::normalize(x-.31f*ahead+(low ? .27f : -.035f)*vertical);
        const auto riser=fork+.04f*x+.155f*vertical-.028f*ahead;
        const auto root=grip-.13f*axis;
        if (low) shaft(out,fork,riser,.019f,finish);
        shaft(out,low ? riser : fork,root,.018f,finish,16);
        shaft(out,root,grip+.071f*axis,.015f,finish);
        shaft(out,grip-.062f*axis,grip+.058f*axis,.023f,black,20);
        for (int i=-6;i<=6;++i) {
            const auto p=grip+.009f*i*axis;
            shaft(out,p,p+.003f*axis,.0245f,study::tire,16);
        }
        shaft(out,grip+.057f*axis,grip+.075f*axis,.022f,alloy,16);
        shaft(out,grip+.074f*axis,grip+.079f*axis,.014f,black,12);
        shaft(out,fork-.022f*vertical,fork+.022f*vertical,.037f,alloy,20);
        shaft(out,fork+.022f*vertical,fork+.03f*vertical,.025f,super ? gold : steel,6);
        shaft(out,fork+.03f*vertical,fork+.033f*vertical,.010f,dark,12);
        // Switchgear, fluid reservoir, lever pivot and ball end.
        const auto switchAt=grip-.086f*axis;
        shaft(out,switchAt-.024f*axis,switchAt+.022f*axis,.037f,dark,18);
        m.surface=side<0 ? red : alloy;
        m.box(switchAt+.018f*vertical-.03f*ahead,{.013f,.009f,.009f});
        m.surface=alloy;
        m.box(switchAt-.013f*vertical-.034f*ahead,{.013f,.006f,.006f});
        const auto pivot=switchAt+.036f*ahead;
        shaft(out,pivot-.023f*vertical,pivot+.021f*vertical,.016f,alloy);
        shaft(out,pivot+.021f*vertical,pivot+.028f*vertical,.011f,steel,6);
        const auto bend=pivot+.025f*x+.041f*ahead;
        const auto end=grip+.061f*x+.053f*ahead;
        shaft(out,pivot,bend,.009f,finish);
        shaft(out,bend,end,.008f,finish);
        shaft(out,end-.005f*x,end+.006f*x,.011f,steel);
        if (side<0) {
            const auto jar=pivot-.062f*x+.038f*vertical;
            shaft(out,pivot,jar,.009f,alloy);
            shaft(out,jar,jar+.044f*vertical,.027f,bronze,20);
            shaft(out,jar+.04f*vertical,jar+.05f*vertical,.029f,dark,20);
        }
        // Two bowed lines loop under each grip to the head stock.
        for (int i=0;i<2;++i) {
            const auto a=i ? pivot : switchAt;
            const auto b=yoke+.073f*x-.086f*vertical;
            const auto control=a-.13f*x+.12f*ahead+vertical*(i ? .12f : -.08f);
            const auto at=[&](float t){return glm::mix(glm::mix(a,control,t),glm::mix(control,b,t),t);};
            for (int k=0;k<10;++k) shaft(out,at(.1f*k),at(.1f*(k+1)),.0045f,i ? black : alloy,8);
        }
        // Cool glass set into the original mirrors, behind the stalk.
        const auto mirror=super ? glm::vec3(.366f*side,1.13f,.531f)
                                : glm::vec3(.38f*side,low ? 1.346f : 1.168f,.388f);
        const auto c=mirror-vertical*.002f;
        // The sport mirrors mount on the fairing. The others mount on the bars.
        auto& glass=super ? body : out;
        const auto start=glass.size();
        tube(glass,{{c.z-.001f,c.y,.055f,super?.024f:.033f,c.x},
                  {c.z+.003f,c.y,.055f,super?.024f:.033f,c.x}},steel,28);
        for (auto k=start;k<glass.size();++k) {
            auto& v=glass[k];
            const auto delta=v.pos-c;
            if (v.normal.z>-.9f) continue;
            v.pos.z+=2.f*glm::dot(delta,delta)-.006f;
            v.normal=glm::normalize(-ahead+7.f*delta);
            v.color=glm::mix(glm::vec3(.32f,.368f,.41f),glm::vec3(.87f,.95f,1.f),
                             glm::smoothstep(-.021f,.02f,delta.y));
        }
    }
}

}
