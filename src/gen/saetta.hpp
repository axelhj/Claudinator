#pragma once
#include "gen/car_fascia.hpp"
#include "gen/shapes.hpp"

namespace gen::car_detail {

// The track package keeps the same wheelbase and cabin as the road car.
inline void trackTrim(MeshBuilder& m,int lod) {
    m.surface={Material::TrimPaint,{.023f,.029f,.034f}};
    m.box({0,1.197f,-2.059f},{.901f,.021f,.139f});
    for (float side:{-1.f,1.f}) {
        m.box({side*.48f,1.038f,-2.075f},{.015f,.151f,.054f});
        m.box({side*.902f,1.19f,-2.059f},{.011f,.069f,.162f});
        if (!lod) {
            m.box({side*.938f,.236f,0},{.071f,.016f,.92f});
            m.box({side*.69f,.223f,2.079f},{.193f,.012f,.114f});
        }
    }
}

// The V8 sits behind the seats. Air enters ahead of each rear arch and
// exits through the slats between the buttresses and the tail grille.
inline void saetta(MeshBuilder& m, const Shape& s, int lod, const DoorSplit* doors, bool cockpit) {
    constexpr Surface carbon{Material::TrimPaint,{.02f,.024f,.031f}};
    constexpr Surface inlet{Material::Rubber,{.022f,.023f,.024f}};
    constexpr Surface blade{Material::Lamp,{1.27f,1.31f,1.4f}}, brake{Material::Lamp,{1.35f,.012f,.008f}};
    const float half=s.length*.5f;
    const int n=lod ? 4 : 12;
    for (float side : {-1.f,1.f}) {
        const Fascia nose{m,s,1,side},tail{m,s,-1,side};
        nose.strip(carbon,.43f,.875f,.493f,.606f,.065f,.036f,.031f,n,.077f);
        nose.strip(blade,.46f,.86f,.52f,.625f,.012f,.017f,.047f,n);
        nose.strip(inlet,.245f,.864f,.347f,.402f,.059f,.103f,.026f,n,.085f);
        nose.strip(carbon,0,.922f,.239f,.27f,.019f,.027f,.078f,n,.16f);
        tail.strip(carbon,0,.898f,.674f,.716f,.129f,.094f,.036f,n,.099f);
        tail.strip(brake,.048f,.884f,.754f,.769f,.016f,.012f,.046f,n);
        tail.strip(inlet,.16f,.885f,.328f,.39f,.083f,.095f,.035f,n);
        const auto point = [&](float y,float z,float offset=0.f) {
            return glm::vec3(side*(sectionAt(s,z).halfWidth+.009f+offset),y,z);
        };
        // A continuous flared intake in the closed silhouette. Split both lips
        // at the actual door seam so the scoop opens with its door.
        const auto span=doorSpan(s);
        struct Rib { float z,low,high,flare; };
        const Rib ribs[]={{span.to,.302f,.33f,.008f},{.16f,.32f,.368f,.012f},
                          {-.23f,.348f,.484f,.021f},{-.46f,.382f,.628f,.037f},
                          {span.from,.438f,.767f,.057f},{-.86f,.535f,.788f,.062f},
                          {-.912f,.71f,.771f,.039f}};
        const auto contour=[&](Rib r) {
            return std::array{point(r.low-.039f,r.z,.003f),point(r.low,r.z,r.flare),
                              point(r.high,r.z,r.flare*.55f),point(r.high+.02f,r.z,.001f)};
        };
        for (std::size_t k=1;k<std::size(ribs);++k) {
            auto& out=doors && ribs[k].z>=span.from ? *doors->out[side>0 ? 0 : 1] : m.vertices();
            const auto a=contour(ribs[k-1]),b=contour(ribs[k]);
            for (int j=0;j<3;++j) {
                const auto mat=j==1 ? carbon : kPaint;
                const glm::vec3 inside(0,.63f,-.5f);
                tri(out,a[j],b[j],b[j+1],inside,mat);
                tri(out,a[j],b[j+1],a[j+1],inside,mat);
            }
        }
        if (lod) continue;
        for (int i=0;i<3;++i) {
            const float x=.588f+.072f*i;
            nose.strip(blade,x,x+.021f,.511f+.016f*i,.536f+.016f*i,.012f,.016f,.05f,2);
            tail.strip(carbon,.285f,.86f,.596f+.042f*i,.621f+.04f*i,.005f,.005f,.042f,n);
        }
        for (float x : {.46f,.611f}) {
            tail.lens(kMetal,x,.421f,.072f,.067f);
            tail.lens(inlet,x,.421f,.059f,.074f);
        }
        for (float x : {.27f,.72f}) {
            m.surface=carbon;
            m.box({side*x,.268f,-half+.149f},{.012f,.056f,.204f});
        }
        // Only the exterior sees the raised rear haunches. Their
        // hidden end caps would protrude through the rear shelf lining.
        if (!cockpit) tube(m.vertices(),{{-2.16f,.862f,.063f,.027f,side*.625f},
            {-1.72f,.897f,.126f,.068f,side*.69f},{-1.29f,.96f,.147f,.105f,side*.728f},
            {-.73f,1.042f,.086f,.092f,side*.717f},{-.585f,1.103f,.054f,.055f,side*.708f}},kPaint,10);
    }
    m.surface=carbon;
    for (int i=0;i<(lod?3:7);++i)
        m.box({0,.907f,-1.426f-i*(lod?.257f:.099f)},{.554f,.018f,.033f});
    m.box({0,.91f,-2.16f},{.731f,.019f,.074f});
}
}
