#pragma once

#include "gen/formula.hpp"
#include "gen/shapes.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <numbers>

namespace gen::formula::detail {

using V=glm::vec3;
constexpr float tau=2.f*std::numbers::pi_v<float>;
constexpr Surface paintwork{Material::CarPaint};
constexpr Surface carbon{Material::TrimPaint,{.038f,.048f,.061f}}, liner{Material::Rubber,{.058f,.054f,.054f}};
constexpr Surface graphite{Material::Aluminum,{.145f,.156f,.18f}}, alloy{Material::Aluminum,{.66f,.69f,.72f}};
constexpr Surface dark{Material::TrimPaint,{.009f,.012f,.018f}}, belt{Material::Cloth,{.66f,.029f,.017f}};
constexpr Surface yellow{Material::TrimPaint,{.96f,.62f,.015f}}, white{Material::TrimPaint,{.92f,.949f,.957f}};
constexpr Surface red{Material::Lamp,{1.27f,.021f,.005f}}, blue{Material::TrimPaint,{.058f,.29f,.95f}};
constexpr Surface mint{Material::Lamp,{.11f,1.22f,.72f}};
constexpr V gauge{-.056f,.032f,-.031f};

inline void box(Out& out,V c,V h,Surface finish) {
    addBox(out,c,h,finish);
}

// Eye a little behind the hips, with clear sight over the cowl, mirrors and
// front wheels. The headrest and bolsters wrap the shoulders, never the lens.
inline void tub(Out& out,Surface stripe,bool close) {
    box(out,{0,.103f,-.08f},{.34f,.019f,.74f},carbon);
    box(out,{0,.49f,-.598f},{.299f,.395f,.047f},liner);
    box(out,{0,.473f,.473f},{.305f,.212f,.026f},carbon);
    box(out,{0,.15f,-.105f},{.2f,.02f,.272f},liner);
    box(out,{0,.828f,-.571f},{.129f,.115f,.047f},carbon);
    for (float s:{-1.f,1.f}) {
        // Raised coaming and its inner carbon sill run into the cowl.
        const Ring a{-.69f,.484f,.085f,.305f,.283f*s};
        const Ring b{-.39f,.455f,.063f,.242f,.302f*s};
        const Ring c{.165f,.451f,.052f,.192f,.302f*s};
        const Ring d{.561f,.468f,.084f,.235f,.255f*s};
        tube(out,{a,b,c,d},paintwork,close ? 18 : 8);
        box(out,{s*.276f,.392f,-.039f},{.026f,.226f,.513f},carbon);
        rod(out,{s*.256f,.653f,-.54f},{s*.256f,.603f,.49f},.018f,carbon);
        rod(out,{s*.251f,.684f,-.54f},{s*.251f,.632f,.49f},.009f,stripe);
        // Long, narrow stalks and a separate polished mirror surface.
        rod(out,{s*.326f,.53f,.359f},{s*.542f,.678f,.421f},.013f,carbon);
        tube(out,{{.377f,.723f,.098f,.048f,s*.55f},{.438f,.724f,.101f,.044f,s*.55f},
                  {.475f,.724f,.073f,.023f,s*.538f}},stripe,close ? 16 : 8);
        if (!close) continue;
        tube(out,{{.37f,.722f,.085f,.035f,s*.55f},{.378f,.722f,.086f,.037f,s*.55f}},
             {Material::Aluminum,{.43f,.57f,.66f}},16);
        rod(out,{s*.341f,.506f,.48f},{s*.53f,.68f,.42f},.009f,graphite);
        rod(out,{s*.19f,.204f,-.394f},{s*.223f,.59f,-.518f},.059f,liner);
        rod(out,{s*.135f,.207f,-.306f},{s*.126f,.655f,-.52f},.048f,carbon);
        rod(out,{s*.127f,.258f,-.239f},{s*.126f,.692f,-.469f},.029f,belt);
        rod(out,{s*.113f,.159f,-.058f},{s*.127f,.26f,-.239f},.022f,belt);
        box(out,{s*.129f,.402f,-.301f},{.028f,.021f,.016f},alloy);
        for (int i=0;i<5;++i) {
            const float z=-.34f+.164f*i;
            box(out,{s*.256f,.655f-.05f*(z+.54f),z},{.005f,.003f,.005f},graphite);
        }
    }
    const V hub(steering(0)[3]);
    rod(out,hub,hub+V(0,-.077f,.225f),.029f,graphite);
    if (!close) return;
    // Raised edge keeps the dark cockpit face continuous with the nose shell.
    for (int i=-6;i<6;++i) {
        const auto arc=[](int j) { return V(.042f*j,.713f-.0013f*j*j,.451f-.0019f*j*j); };
        rod(out,arc(i),arc(i+1),.012f,carbon);
    }
    box(out,{0,.582f,.425f},{.211f,.092f,.025f},dark);
    box(out,{0,.394f,-.472f},{.134f,.176f,.042f},liner);
}

// A paddle-shift wheel. Keep the two vertical grips on the actual hand IK
// targets while the switch panel, rotary controls and speed strip turn with it.
inline void controls(Out& out,bool close) {
    box(out,{0,0,0},{.101f,.076f,.018f},carbon);
    box(out,{0,.032f,-.02f},{.064f,.028f,.005f},graphite);
    box(out,{0,.032f,-.0265f},{.061f,.025f,.002f},dark);
    for (float s:{-1.f,1.f}) {
        rod(out,{.081f*s,.061f,0},{.144f*s,.073f,0},.016f,carbon);
        rod(out,{.081f*s,-.056f,0},{.144f*s,-.069f,0},.015f,carbon);
        rod(out,{.145f*s,-.074f,0},{.145f*s,.075f,0},.019f,liner);
        if (!close) continue;
        box(out,{s*.146f,.065f,0},{.024f,.014f,.023f},liner);
        box(out,{s*.146f,-.066f,0},{.024f,.012f,.023f},liner);
        rod(out,{s*.125f,.061f,.033f},{s*.116f,-.049f,.042f},.008f,alloy);
        rod(out,{s*.062f,.018f,0},{s*.121f,.01f,.041f},.008f,graphite);
        for (int i=0;i<4;++i) {
            const float y=.049f-.026f*i;
            tube(out,{{-.029f,y,.011f,.011f,s*.085f},{-.017f,y,.011f,.011f,s*.085f}},graphite,10);
            tube(out,{{-.033f,y,.008f,.008f,s*.085f},{-.028f,y,.008f,.008f,s*.085f}},
                 i==0 ? red : i==1 ? blue : i==2 ? yellow : white,10);
        }
        rod(out,{.091f*s,.078f,0},{.112f*s,.089f,0},.007f,yellow);
    }
    if (!close) return;
    for (int i=-1;i<=1;++i) {
        const float x=.045f*i;
        tube(out,{{-.024f,-.038f,.021f,.021f,x},{-.017f,-.038f,.021f,.021f,x}},graphite,16);
        tube(out,{{-.034f,-.038f,.015f,.015f,x},{-.023f,-.038f,.015f,.015f,x}},
             i ? (i>0 ? blue : yellow) : carbon,16);
        rod(out,{x,-.038f,-.035f},{x+.007f*i,-.028f,-.035f},.0016f,white);
    }
    for (int i=0;i<=12;++i)
        box(out,gauge+V(i*.112f/12.f,-.013f,0),{.0011f,i%3 ? .002f : .004f,.0009f},i>9 ? red : white);
    rod(out,{-.053f,.048f,-.031f},{.011f,.048f,-.031f},.001f,mint);
    rod(out,{.024f,.048f,-.031f},{.055f,.048f,-.031f},.001f,yellow);
}

}
