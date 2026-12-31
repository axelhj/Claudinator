#pragma once
#include "gen/placement.hpp"
#include "gen/road_stop.hpp"
#include "gen/sandwich.hpp"
#include "gen/office_roof.hpp"
#include "gen/kiosk_detail.hpp"
#include "gen/hillside.hpp"

#include <optional>

namespace gen {

inline bool fitForecourt(Placement& p,const town::Plan& plan,glm::dvec2 origin,float depth,float setback=0.f) {
    Placement candidate=p;
    candidate.fuel=true;
    candidate.footprint={{-10,depth-setback-22.4f},{10,depth-setback-.4f}};
    if (!fitPad(plan.island(),origin,candidate,depth)) return false;
    // Each extra metre of driveway can absorb 12 cm of rise. Check
    // both wheels at the street before accepting a sloping approach.
    if (candidate.base-candidate.footing>=.94f+.12f*setback) return false;
    if (setback>0.f) for (double side:{-9.,0.,9.}) {
        const auto front=glm::dvec2(p.forward);
        const auto q=origin+glm::dvec2(p.centre)+glm::dvec2(front.y,-front.x)*side+front*(depth+.5);
        if (std::abs(plan.island().ground(q)-candidate.base)>.18*(setback+.9)) return false;
    }
    p=candidate;
    return true;
}

inline std::optional<Placement> marketStation(const town::Plan& plan,const town::PlotRef& ref,glm::dvec2 origin) {
    const auto& lot=*ref.plot;
    if (!lot.tight || lot.zone!=grid::Zone::Industrial || !ref.hood->dense ||
        ref.hood->districtGroup<128 || lot.size.x<21. || lot.size.y<23.) return {};
    Placement p;
    p.plot=ref.index;
    p.seed=lot.seed;
    p.type=BuildingType::Office;
    p.centre=glm::vec2(lot.centre-origin);
    p.forward=glm::vec2(lot.front);
    const auto half=glm::vec2(lot.size*.5);
    p.lot={-half,half};
    if (!fitForecourt(p,plan,origin,half.y)) {
        const auto room=std::min(2.f,2.f*half.y-23.f);
        if (room<=0.f || !fitForecourt(p,plan,origin,half.y,room)) return {};
    }
    return p;
}

template<class Emit>
void forecourt(const Placement& p, int lod, Emit emit) {
    constexpr Surface white{Material::TrimPaint,{.96f,.96f,.88f}}, dark{Material::Aluminum,{.075f,.096f,.12f}};
    constexpr Surface sun{Material::TrimPaint,{1.45f,.68f,.016f}}, steel{Material::Aluminum,{.55f,.61f,.65f}};
    constexpr Surface glass{Material::Glass,{.19f,.43f,.52f}};
    const auto stripe=fuelling::brand(p);
    if(p.services) stopBuildings(p,lod,emit);
    const auto part = [&](Surface finish,glm::vec3 c,glm::vec3 h,bool solid=false) {
        emit(finish,c+pumpOrigin(p),h,solid);
    };

    const auto kiosk = [&](float x0, float x1, float z0, float z1, float low, float high, Surface s) {
        part(s, {(x0 + x1) * .5f, (low + high) * .5f, (z0 + z1) * .5f},
             {(x1 - x0) * .5f, (high - low) * .5f, (z1 - z0) * .5f}, true);
    };
    kiosk(-8.9f,-.3f,-21.83f,-21.63f,0,3.83f,white);
    kiosk(-8.9f,-8.7f,-21.63f,-15.07f,0,3.83f,white);
    kiosk(-.5f,-.3f,-21.63f,-15.07f,0,3.83f,white);
    if (lod) kiosk(-8.7f,-3.9f,-15.27f,-15.07f,0,3.83f,white);
    else {
        kiosk(-8.7f,-3.9f,-15.27f,-15.07f,0,.5f,white);
        kiosk(-8.7f,-3.9f,-15.27f,-15.07f,2.84f,3.83f,white);
        kiosk(-8.7f,-8.43f,-15.27f,-15.07f,.5f,2.84f,white);
        kiosk(-4.25f,-3.9f,-15.27f,-15.07f,.5f,2.84f,white);
    }
    kiosk(-1.7f,-.5f,-15.27f,-15.07f,0,3.83f,white);
    kiosk(-3.9f,-1.7f,-15.27f,-15.07f,2.4f,3.83f,white);
    part({Material::FloorTile,{.786f,.764f,.704f}},{-4.6f,.02f,-18.45f},{4.15f,.02f,3.28f});
    kiosk(-7.88f,-5.19f,-21.615f,-20.97f,.04f,2.184f,dark);
    if (lod<2) {
        const Surface display{lod ? Material::Glass : Material::CarGlass,glass.tint};
        part(display,{-6.34f,1.67f,-15.04f},{2.09f,1.17f,.044f});
        part(glass,{.84f,1.67f,-15.04f},{2.23f,1.17f,.044f});
        for (int shelf=0;shelf<4;++shelf) {
            const float height=.43f+.41f*shelf;
            part(dark,{-8.36f,height,-18.4f},{.33f,.036f,2.43f});
        }
    }
    kiosk(-.3f, 8.9f, -21.83f, -19.3f, 0, 3.83f, white);
    kiosk(-.3f, 6.9f, -17.58f, -15.07f, 0, 3.83f, white);
    kiosk(8.55f, 8.9f, -19.3f, -15.07f, 0, 3.83f, white);
    kiosk(6.9f, 8.55f, -15.28f, -15.07f, 2.45f, 3.83f, white);
    kiosk(-9.2f, -.3f, -21.99f, -14.91f, 3.83f, 4.13f, dark);
    kiosk(-.3f, 9.2f, -21.99f, -19.3f, 3.83f, 4.13f, dark);
    kiosk(-.3f, 9.2f, -17.58f, -14.91f, 3.83f, 4.13f, dark);
    kiosk(6.9f, 9.2f, -19.3f, -17.58f, 3.83f, 4.13f, dark);
    for (int i = 0; i < 26; ++i) {
        const float h = 4.13f * (i + 1) / 26;
        kiosk(6.9f - 7.2f * (i + 1) / 26, 6.9f - 7.2f * i / 26, -19.3f, -17.58f, 0, h, steel);
    }
    for (const auto& piece : roofEntry({{-19.3f, -6.9f}, {-17.58f, .3f}}, 4.13f)) {
        const auto& b = piece.bounds;
        kiosk(-b.max.z, -b.min.z, b.min.x, b.max.x, b.min.y, b.max.y, piece.finish);
    }
    const float slab = std::max(.08f, .5f * (p.base - p.footing));
    if(!p.services) part({Material::Asphalt,{.74f,.75f,.79f}},{0,-slab,-11},{10,slab,11},true);
    part(stripe,{0,3.33f,-14.92f},{9,.33f,.21f});
    part(white,{0,4.85f,-7.95f},{8.8f,.17f,5.7f},true);
    part(stripe,{0,5.28f,-7.95f},{8.93f,.28f,5.85f},true);
    part(sun,{0,5.57f,-7.95f},{8.96f,.066f,5.88f},true);
    part(steel,{-9.1f,3.83f,-1.34f},{.21f,3.83f,.21f},true);
    part(stripe,{-9.1f,7.53f,-1.34f},{.36f,1.02f,1.25f},true);
    part(sun,{-9.1f,8.52f,-1.34f},{.4f,.12f,1.3f},true);
    for (float x : {-5.6f,0.f,5.6f}) {
        part(white,{x,2.38f,-7.95f},{.255f,2.38f,.255f},true);
        part(steel,{x,.13f,-7.95f},{.72f,.13f,2.33f},true);
        if (lod==2) continue;
        if (x>0) part(glass,{4.93f,1.67f,-15.04f},{1.86f,1.17f,.044f});
        for (float k : {-1.f,1.f}) {
            part(dark,{x+k*1.12f,1.65f,-14.98f},{.038f,1.26f,.032f});
            const float pump = -7.95f+1.39f*k;
            part(stripe,{x,1.15f,pump},{.47f,.92f,.33f},true);
            part(white,{x,1.58f,pump},{.5f,.39f,.35f});
            part(dark,{x,1.61f,pump+.355f},{.37f,.16f,.018f});
            part(sun,{x,2.11f,pump},{.52f,.064f,.37f});
            if (lod==0) for (float dir : {-1.f,1.f}) {
                part(sun,{x+dir*.56f,.58f,pump+k*.67f},{.073f,.41f,.073f});
                part(white,{x+dir*1.88f,4.66f,pump},{.19f,.036f,.87f});
            }
        }
    }
    sandwichStand(lod,-14.97f-kioskDesk,ShopSign::Odd,[&](Surface s,glm::vec3 c,glm::vec3 half,bool solid) {
        emit(s,sandwichCounter(p)+c,half,solid);
    });
    if (lod<2) part(dark,{-9.1f,5.362f,-1.34f},{.23f,1.09f,1.184f});
}

inline void drawForecourt(MeshBuilder& m, const Placement& p, int lod) {
    if(p.services) { stopEntrances(m,p); stopSigns(m,p,lod); }
    forecourt(p, lod, [&](Surface finish, glm::vec3 centre, glm::vec3 half, bool) {
        m.surface = finish;
        m.windowId=(finish.material==Material::Glass || finish.material==Material::CarGlass) ? 0x58000000u : 0;
        m.box(centre, half);
        m.windowId=0;
    });
    fuelling::finish(m,p,lod);
}
}
