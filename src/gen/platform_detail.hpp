#pragma once

#include "gen/civic_detail.hpp"
#include "gen/service_letters.hpp"
#include <algorithm>
#include <cmath>

namespace gen::station {
constexpr Surface paint{Material::TrimPaint,{.072f,.25f,.31f}};
constexpr Surface ivory{Material::TrimPaint,{.95f,.89f,.72f}};
constexpr Surface iron{Material::Aluminum,{.18f,.24f,.24f}};
constexpr Surface zinc{Material::StandingSeam,{.78f,.8f,.78f}};
constexpr Surface lamp{Material::Lamp,{1.f,.9f,.71f}};
constexpr Surface ochre{Material::TrimPaint,{.97f,.61f,.083f}};

// Components use metres from the track centreline, platform and stop marker.
// The ticket machine, boarding strip and the transfer at +27 m stay open.
template<class Box>
void shelter(Box box,float reach,bool junction,int line,int lod,bool collision) {
    const Surface stripe=line%3==0 ? ochre : line%3==1 ? Surface{Material::TrimPaint,{.8f,.22f,.13f}}
                                                       : Surface{Material::TrimPaint,{.32f,.63f,.41f}};
    // Windbreaks sit behind each bench, one on each side of the machine.
    for(float side:{-1.f,1.f})
        box({Material::CarGlass,{.43f,.65f,.7f}},5.38f,1.42f,side*3.1f,.036f,1.36f,1.61f);
    for(float side:{-1.f,1.f}) box(paint,5.15f,1.9f,side*31.f,.078f,1.91f,.078f);
    if(collision || lod>=2) return;
    box(stripe,1.404f,3.102f,0,.03f,.056f,reach);
    box(paint,6.51f,3.055f,0,.102f,.097f,reach+.04f);
    box(zinc,4.f,3.342f,0,2.52f,.034f,reach);
    for(float side:{-1.f,1.f}) {
        box(iron,5.38f,1.44f,side*1.49f,.068f,1.45f,.049f);
        box(iron,5.38f,1.44f,side*4.71f,.068f,1.45f,.049f);
        box(iron,5.38f,2.85f,side*3.1f,.066f,.055f,1.61f);
        box(iron,5.38f,.135f,side*3.1f,.066f,.122f,1.61f);
        box(ivory,5.38f,1.41f,side*3.1f,.049f,.045f,1.61f);
        box(stripe,5.38f,1.3f,side*3.1f,.05f,.032f,1.61f);
        // Framed route strip behind the seat at each end.
        box(paint,5.28f,1.965f,side*3.1f,.058f,.376f,1.27f);
        box(ivory,5.21f,1.964f,side*3.1f,.014f,.315f,1.21f);
        box(stripe,5.18f,1.97f,side*3.1f,.018f,.037f,1.09f);
        if (!lod) for(int j=-3;j<=3;++j) {
            box(iron,5.149f,1.97f,side*3.1f+.34f*j,.018f,.055f,.046f);
            box(iron,5.18f,1.97f+.144f*(j%2 ? 1.f : -1.f),side*3.1f+.34f*j,.019f,.018f,.104f);
        }
        // End lamps remain visible beyond a stopped train from the road.
        const float z=side*31.f;
        box(iron,4.59f,3.82f,z,.69f,.07f,.136f);
        box(lamp,4.23f,3.704f,z,.321f,.06f,.115f);
        if(lod) continue;
        for(int i=0;i<(junction ? 4 : 1);++i) {
            const float bay=side*(reach-.32f-4.9f*i);
            box(iron,4.04f,2.916f,bay,2.47f,.078f,.058f);
            box(ivory,5.1f,2.795f,bay,.27f,.065f,.13f);
            box(iron,5.1f,.215f,bay,.14f,.22f,.132f);
            if(junction) box(lamp,3.1f,2.808f,bay,.71f,.049f,.076f);
        }
        for(int j=0;j<3;++j) box(iron,4.8f,.713f,side*2.93f+1.24f*(j-1),.29f,.04f,.035f);
        for(float end:{-1.f,1.f})
            box(iron,4.91f,.636f,side*2.93f+1.24f*end,.04f,.09f,.033f);
    }
    if(!lod) {
        box(iron,3.61f,2.536f,0,.224f,.222f,.05f);
        box(paint,3.61f,2.921f,0,.047f,.112f,.05f);
        // The turning edge is a contrasting coping, with short inset studs
        // breaking up the yellow stripe on the existing platform.
        box(ivory,1.752f,.012f,0,.117f,.012f,35.99f);
        for(int i=-17;i<=17;++i) box(iron,1.75f,.029f,2.f*i,.096f,.007f,.019f);
    }
}

// A fixed 10:10 dial like the ones above the town hall pediments.
inline void clock(MeshBuilder& m,glm::vec3 centre,glm::vec3 along) {
    for(float sign:{-1.f,1.f}) {
        const auto z=along*sign;
        const Frame f{centre,glm::vec3(z.z,0,-z.x),{0,1,0},z};
        civic::dial(m,f,.264f,true,0);
    }
}

// Bring the brick hall, roofline and transfer bridge into the same
// architectural family as the local platforms.
template<class Box>
void express(Box box,float x,float mid,int lod) {
    if(lod>=2) return;
    const float sign=x>0.f ? 1.f : -1.f;
    for(float s:{-1.f,1.f}) {
        box(iron,s*mid,4.f,0,2.66f,.11f,31.12f);
        box(ochre,s*(mid-2.606f),3.74f,0,.025f,.055f,31.f);
        box(iron,s*(mid+2.55f),3.71f,0,.157f,.135f,31.12f);
        // Glazing mullions and an edge girder on the enclosed footbridge.
        box(paint,0,8.231f,45.f+s*1.21f,mid,.096f,.179f);
        box(iron,0,7.043f,45.f+s*1.34f,mid,.08f,.072f);
        const int steps=std::max(3,int(std::ceil(mid/2.)));
        for(int j=-steps;j<=steps;++j)
            box(paint,mid*j/steps,7.63f,45.f+s*1.323f,.041f,.562f,.048f);
        for(int k=-2;k<=2;++k) {
            const float z=k*15.f;
            box(paint,s*mid,3.48f,z,2.51f,.116f,.11f);
            if(!lod) {
                box(lamp,s*(mid-1.3f),3.322f,z,.77f,.06f,.071f);
                box(iron,s*mid,.285f,z,.17f,.29f,.169f);
            }
        }
        box(ivory,x,6.795f,s*16.013f,6.54f,.124f,.097f);
        for(int j=-3;j<=3;++j) {
            box(paint,x+1.59f*j,4.38f,s*16.022f,.59f,1.13f,.043f);
            box({Material::Glass,{.32f,.39f,.42f}},x+1.59f*j,4.38f,s*16.077f,.502f,1.021f,.029f);
            if(!lod) box(ivory,x+1.59f*j,3.286f,s*16.07f,.669f,.079f,.144f);
        }
        const float face=x+s*6.53f;
        box(ivory,face,6.82f,0,.116f,.134f,16.09f);
        box(iron,face,4.026f,0,.22f,.081f,15.95f);
        for(int z=-14;z<=14;z+=2) {
            if(s==-sign && std::abs(z)<=12)
                box(paint,face+s*.067f,2.2f,float(z),.084f,1.64f,.056f);
            if(z%4==0) {
                box(ivory,face,5.47f,float(z),.12f,.811f,1.33f);
                box({Material::Glass,{.26f,.34f,.38f}},face+s*.14f,5.46f,float(z),.048f,.681f,1.21f);
                if(!lod) box(paint,face+s*.2f,5.46f,float(z),.044f,.7f,.042f);
            }
        }
        if(!lod) {
            box(paint,x+s*4.37f,7.48f,0,.177f,.141f,16.1f);
            const float z=s*10.4f;
            {
                box(iron,x,7.88f,z,2.46f,.58f,1.71f);
                box(zinc,x,8.52f,z,2.57f,.06f,1.8f);
                for(float dx:{-1.68f,-.56f,.56f,1.68f})
                    box(paint,x+dx,8.606f,z,.38f,.037f,1.48f);
            }
        }
    }
}

}
