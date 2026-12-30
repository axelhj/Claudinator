#pragma once

#include "airfields.hpp"
#include "gen/placement.hpp"
#include "mesh.hpp"

#include <cmath>

namespace gen {

// The two station layouts share a kiosk, offset to one side at a motorway stop.
inline glm::vec3 pumpOrigin(const Placement& p) {
    return p.services ? glm::vec3(-32,0,20) : glm::vec3(0,0,p.footprint.max.y);
}
inline glm::vec3 sandwichCounter(const Placement& p) {
    return pumpOrigin(p)+glm::vec3(-2.8f,0,-20.92f);
}

inline bool inShop(const Placement& p,glm::dvec2 origin,glm::dvec3 feet,bool counterOnly=true) {
    if (!p.fuel || std::abs(feet.y-p.base)>(counterOnly?.65:3.1)) return false;
    const auto offset=glm::vec2(glm::dvec2(feet.x,feet.z)-origin)-p.centre;
    const auto point=glm::vec2(glm::dot(offset,glm::vec2(p.forward.y,-p.forward.x)),glm::dot(offset,p.forward));
    const auto counter=sandwichCounter(p);
    const auto gap=point-glm::vec2(counter.x,counter.z);
    if (counterOnly) return gap.y>.15f && gap.y<2.1f && std::abs(gap.x)<1.65f;
    const auto room=point-glm::vec2(pumpOrigin(p).x,pumpOrigin(p).z);
    return room.x>-8.9f && room.x<-.3f && room.y>-21.83f && room.y<-15.07f;
}

enum class ShopSign { Sandwiches, Odd };

template<class Emit>
void sandwichStand(int lod,float door,ShopSign sign,Emit emit) {
    constexpr Surface green{Material::TrimPaint,{.02f,.205f,.155f}},cream{Material::TrimPaint,{.97f,.92f,.72f}};
    constexpr Surface gold{Material::TrimPaint,{1.f,.55f,.054f}},light{Material::Lamp,{1.27f,1.08f,.75f}};
    constexpr Surface dark{Material::TrimPaint,{.048f,.07f,.064f}};
    const auto part=[&](Surface s,glm::vec3 at,glm::vec3 half,bool solid=false) {
        emit(s,at,half,solid);
    };
    part(green,{0,.48f,0},{1.37f,.48f,.405f},true);
    if (lod>=2) return;
    part(cream,{0,.96f,0},{1.42f,.042f,.44f});
    part(gold,{0,.855f,.409f},{1.35f,.036f,.009f});
    part(dark,{0,.078f,.41f},{1.36f,.076f,.012f});
    part(green,{0,2.52f,-.265f},{1.67f,.33f,.175f});
    part(gold,{0,2.16f,-.058f},{1.7f,.053f,.38f});
    part(light,{0,2.098f,-.042f},{1.45f,.014f,.043f});
    for (float side : {-1.f,1.f})
        part(green,{side*1.335f,1.58f,-.28f},{.035f,.61f,.049f});
    if (lod) return;

    // The same counter board sits behind two different entrance signs.
    // Clear the projecting fuel canopy fascia above the door.
    const float board=door+(sign==ShopSign::Odd ? .13f : 0.f);
    part(green,{0,2.77f,board},{1.67f,.33f,.175f});
    part(gold,{0,2.43f,board+.035f},{1.7f,.043f,.24f});
    for (float side : {-1.f,1.f})
        part(green,{side*1.14f,1.2f,door},{.07f,1.2f,.15f});
    part(light,{0,3.04f,2.67f},{1.45f,.045f,.13f});
    // The airport draws both signs in its own local frame with the
    // other planar wayfinding. Keep the forecourt's raised lettering.
    if (sign==ShopSign::Odd) {
        constexpr unsigned letters[][7]{
            {15,16,16,14,1,1,30},{14,17,17,31,17,17,17},{17,25,25,21,19,19,17},{30,17,17,17,17,17,30},
            {17,17,17,21,21,21,10},{31,4,4,4,4,4,31},{15,16,16,16,16,16,15},{17,17,17,31,17,17,17},
            {31,16,16,30,16,16,31},{15,16,16,14,1,1,30}};
        for (int i=0;i<10;++i) for (int y=0;y<7;++y) for (int x=0;x<5;++x)
            if (letters[i][y]&(16u>>x)) {
                const auto u=.309f*(i-4.5f)+.048f*(x-2),v=.06f*(3-y);
                part(light,{u,2.52f+v,-.078f},{.024f,.03f,.018f});
            }
        constexpr unsigned upperO[]={14,17,17,17,17,17,14}, lowerD[]={1,1,15,17,17,17,15};
        for (int i=0;i<3;++i) for (int y=0;y<7;++y) for (int x=0;x<5;++x) {
            if (!((i ? lowerD : upperO)[y] & (16u>>x))) continue;
            const auto u=.46f*(i-1)+.073f*(x-2),v=.067f*(3-y);
            part(light,{u,2.77f+v,board+.187f},{.0365f,.0335f,.018f});
        }
        for (float side:{-1.f,1.f})
            part(gold,{side*1.155f,2.77f,board+.187f},{.325f,.024f,.018f});
    }

    // Paper trays, split rolls, lettuce, cheese and tomato in the serving window.
    constexpr Surface crust{Material::TrimPaint,{.83f,.385f,.088f}},bread{Material::TrimPaint,{1.f,.72f,.33f}};
    constexpr Surface leaves{Material::TrimPaint,{.186f,.55f,.063f}},tomato{Material::TrimPaint,{.87f,.053f,.021f}};
    for (int i=0;i<4;++i) {
        const float x=-1.05f+.515f*i;
        part(cream,{x,1.02f,.095f},{.227f,.018f,.16f});
        part(crust,{x,1.064f,.095f},{.183f,.028f,.108f});
        part(leaves,{x,1.10f,.095f},{.195f,.015f,.127f});
        part(gold,{x,1.124f,.11f},{.18f,.009f,.119f});
        for (float side : {-1.f,1.f}) part(tomato,{x+side*.085f,1.145f,.12f},{.076f,.013f,.097f});
        part(bread,{x,1.173f,.095f},{.188f,.022f,.11f});
        part(crust,{x,1.20f,.095f},{.165f,.016f,.085f});
        for (int j=-1;j<=1;++j) part(bread,{x+.086f*j,1.217f,.095f},{.012f,.003f,.058f});
    }
    part(dark,{.975f,1.052f,.055f},{.216f,.052f,.168f});
    part(dark,{.975f,1.19f,.065f},{.195f,.13f,.043f});
    part(light,{.975f,1.19f,.112f},{.17f,.097f,.007f});
}


inline glm::dvec2 towerCentre(const town::Airfield& a) {
    return {town::kGateU-40.,a.apronTo()-8.};
}

inline bool inTowerShop(const town::Airfield& a,glm::dvec3 feet,bool counterOnly=true) {
    if (std::abs(feet.y-a.height)>(counterOnly?.65:3.1)) return false;
    const auto q=a.local({feet.x,feet.z})-towerCentre(a);
    if (counterOnly) return std::abs(q.x)<1.65 && q.y>-.1 && q.y<1.85;
    return std::abs(q.x)<3. && std::abs(q.y)<3.;
}

// A door facing the runway leads into the ground floor of the tower.
// Use the same walls for the renderer and for collision queries.
template<class Emit>
void towerShop(const town::Airfield& a,int lod,Emit emit) {
    const auto pos=towerCentre(a);
    const glm::vec3 centre(pos.x,0,pos.y);
    constexpr Surface plaster{Material::Concrete,{.85f,.84f,.8f}}, tile{Material::TrimPaint,{.61f,.58f,.52f}};
    emit(plaster,centre+glm::vec3(0,6.12f,0),{3,2.88f,3},true);
    emit(tile,centre+glm::vec3(0,.01f,0),{3,.03f,3},true);
    emit(plaster,centre+glm::vec3(0,1.62f,2.89f),{3,1.62f,.11f},true);
    for (float sign : {-1.f,1.f}) {
        emit(plaster,centre+glm::vec3(sign*2.89f,1.62f,0),{.11f,1.62f,2.78f},true);
        emit(plaster,centre+glm::vec3(sign*2.05f,1.62f,-2.89f),{.95f,1.62f,.11f},true);
    }
    emit(plaster,centre+glm::vec3(0,2.82f,-2.89f),{1.1f,.42f,.11f},true);
    const float sign=a.along.x*a.side.y-a.along.y*a.side.x<0 ? 1.f : -1.f;
    sandwichStand(lod,5.08f,ShopSign::Sandwiches,[&](Surface s,glm::vec3 q,glm::vec3 half,bool solid) {
        emit(s,centre+glm::vec3(q.x*sign,q.y,2.f-q.z),half,solid);
    });
}

}
