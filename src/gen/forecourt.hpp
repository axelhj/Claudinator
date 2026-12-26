#pragma once
#include "gen/placement.hpp"
#include "gen/office_roof.hpp"

namespace gen {

// Local coordinates. The driveway is open across the +Z side of the lot.
// The same solids provide the canopy, kiosk, sign and pump island collisions.
template<class Emit>
void forecourt(const Placement& p, int lod, Emit emit) {
    constexpr Surface white{Material::TrimPaint,{.96f,.96f,.88f}}, dark{Material::Aluminum,{.075f,.096f,.12f}};
    constexpr Surface sun{Material::TrimPaint,{1.45f,.68f,.016f}}, steel{Material::Aluminum,{.55f,.61f,.65f}};
    constexpr Surface glass{Material::Glass,{.19f,.43f,.52f}};
    const Surface stripe{Material::TrimPaint,p.seed%2 ? glm::vec3(.035f,.255f,.7f) : glm::vec3(.89f,.045f,.017f)};
    const float z = p.footprint.max.y;
    const auto part = [&](Surface finish,glm::vec3 c,glm::vec3 h,bool solid=false) {
        c.z += z;
        emit(finish,c,h,solid);
    };
    // The kiosk is the primary building. Keep the apron as a separate driveable slab.
    // A separate maintenance entrance at the end of the shop turns
    // left onto the stair. Leave the canopy and pump islands untouched.
    const auto kiosk = [&](float x0, float x1, float z0, float z1, float low, float high, Surface s) {
        part(s, {(x0 + x1) * .5f, (low + high) * .5f, (z0 + z1) * .5f},
             {(x1 - x0) * .5f, (high - low) * .5f, (z1 - z0) * .5f}, true);
    };
    kiosk(-8.9f, -.3f, -21.83f, -15.07f, 0, 3.83f, white);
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
    part({Material::Asphalt,{.74f,.75f,.79f}},{0,-slab,-11},{10,slab,11},true);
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
        part(glass, {x > 0 ? 4.93f : x, 1.67f, -15.04f}, {x > 0 ? 1.86f : 2.54f, 1.17f, .044f});
        for (float k : {-1.f,1.f}) {
            part(dark,{x+k*1.12f,1.65f,-14.98f},{.038f,1.26f,.032f});
            const float pump = -7.95f+1.39f*k;
            part(stripe,{x,1.15f,pump},{.47f,.92f,.33f},true);
            part(white,{x,1.58f,pump},{.5f,.39f,.35f});
            part(dark,{x,1.61f,pump+.355f},{.37f,.16f,.018f});
            part(sun,{x,2.11f,pump},{.52f,.064f,.37f});
            if (lod==0) for (float dir : {-1.f,1.f}) {
                part(dark,{x+dir*.52f,1.21f,pump},{.042f,.63f,.056f});
                part(sun,{x+dir*.56f,.58f,pump+k*.67f},{.073f,.41f,.073f});
                part(white,{x+dir*1.88f,4.66f,pump},{.19f,.036f,.87f});
            }
        }
    }
    if (lod<2) for (float h : {4.63f,5.35f,6.07f}) {
        part(dark,{-9.1f,h,-1.34f},{.28f,.33f,1.18f});
        for (float side : {-1.f,1.f}) part(sun,{-9.1f+side*.29f,h,-1.34f},{.02f,.064f,.77f});
    }
}

inline void drawForecourt(MeshBuilder& m, const Placement& p, int lod) {
    forecourt(p, lod, [&](Surface finish, glm::vec3 centre, glm::vec3 half, bool) {
        m.surface = finish;
        m.box(centre, half);
    });
}
} // namespace gen
