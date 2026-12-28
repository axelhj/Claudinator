#include "gen/news.hpp"

#include "gen/front_walk.hpp"
#include "gen/hillside.hpp"

namespace gen {

Placement newsroom(const town::Plan& plan, const town::Station& s, grid::CellCoord cell) {
    const auto& plot = plan.plots()[std::size_t(s.plot)];
    const auto origin = grid::cellOrigin(cell);
    Placement p;
    p.facility = Facility::Newsroom;
    p.plot = s.plot;
    p.seed = plot.seed;
    p.centre = glm::vec2(s.centre-origin);
    p.forward = s.front;
    p.base = float(s.base);
    p.footing = p.base - 2.2f;
    const glm::vec2 half(s.halfW,s.halfD), lot(plot.size*.5);
    p.footprint = {-half,half};
    p.lot = {-lot,lot};
    fitEntrance(plan.island(),origin,p,lot.y);
    planWalk(p,plot,origin);
    return p;
}

constexpr float kParapet = .9f, kWall = .3f;

void drawFacility(MeshBuilder& m, const OfficeParams& p, int lod) {
    const auto hw = p.box.max.x, hd = p.box.max.y, h = facadeHeight(p.facade);
    facadeAround(m,p.box,p.facade,p.front,lod);
    if (p.facility == Facility::Barracks) {
        m.surface = {Material::StandingSeam,{.35f,.39f,.34f}};
        m.gableRoof(p.box.min,p.box.max,h,1.65f,true,.27f,&p.facade.wall);
        return;
    }
    m.surface = {Material::TrimPaint,{.71f,.083f,.057f}};
    m.box({0.f,3.15f,hd+.88f},{2.f,.11f,.88f});
    m.trimBand(p.box.min,p.box.max,h-.33f,h,.12f);
    m.surface = {Material::Concrete,{.58f,.58f,.56f}};
    m.quad({0,h,0},{0,0,hd},{hw,0,0});
    m.surface = Surface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    const float t = kWall, py = h + kParapet * 0.5f;                                        
    for (const float z : {-1.0f, 1.0f}) m.box({0.0f, py, z * (hd - t * 0.5f + 0.05f)}, {hw + 0.05f, kParapet * 0.5f, t * 0.5f + 0.05f});
    for (const float x : {-1.0f, 1.0f}) m.box({x * (hw - t * 0.5f + 0.05f), py, 0.0f}, {t * 0.5f + 0.05f, kParapet * 0.5f, hd - t});
                                                           
    const glm::vec3 pad(0.0f, h, -0.5f);
    m.surface = Surface{Material::Asphalt, {0.2f, 0.2f, 0.21f}};
    m.cylinder(pad, 6.0f, 0.04f, lod < 2 ? 32 : 12);
    if (lod < 2) {
        m.surface = Surface{Material::TrimPaint, {0.95f, 0.95f, 0.93f}};
        for (int i = 0; i < 32; ++i) {                              
            const float a = 6.2831853f * (float(i) + 0.5f) / 32.0f, r = 5.5f;
            const glm::vec3 c = pad + glm::vec3(r * std::cos(a), 0.06f, r * std::sin(a));
            const glm::vec3 t(-std::sin(a) * 0.56f, 0.0f, std::cos(a) * 0.56f), n(std::cos(a) * 0.2f, 0.0f, std::sin(a) * 0.2f);
            m.beam(c - t - n, c + t - n, n * 2.0f, glm::vec3(0.0f, 0.02f, 0.0f));
        }
        for (const float x : {-1.0f, 1.0f}) m.box(pad + glm::vec3(x * 1.4f, 0.06f, 0.0f), {0.3f, 0.02f, 2.2f});
        m.box(pad + glm::vec3(0.0f, 0.06f, 0.0f), {1.1f, 0.02f, 0.3f});
    }
                                                               
    const glm::vec3 hut(hw - 2.0f, h, -hd + 2.0f);
    m.surface = Surface{Material::Brick, {0.62f, 0.36f, 0.3f}};
    m.box(hut + glm::vec3(0.0f, 1.35f, 0.0f), {1.3f, 1.35f, 1.3f});
    m.surface = Surface{Material::TrimPaint, {0.92f, 0.92f, 0.9f}};
    m.box(hut + glm::vec3(0.0f, 2.75f, 0.0f), {1.45f, 0.08f, 1.45f});
    m.surface = Surface{Material::Aluminum, {0.2f, 0.2f, 0.22f}};
    m.box(hut + glm::vec3(0.0f, 1.05f, 1.32f), {0.5f, 1.05f, 0.04f});
    const glm::vec3 mast(-hw + 1.2f, h, -hd + 1.2f);
    m.surface = Surface{Material::Aluminum, {0.75f, 0.75f, 0.77f}};
    m.cylinder(mast, 0.12f, 14.0f, 6);
    if (lod < 2)
        for (const float y : {6.0f, 10.0f, 13.0f}) m.box(mast + glm::vec3(0.0f, y, 0.0f), {0.6f, 0.03f, 0.03f});
    m.surface = Surface{Material::TrimPaint, {0.8f, 0.1f, 0.08f}};
    m.box(mast + glm::vec3(0.0f, 14.1f, 0.0f), {0.15f, 0.15f, 0.15f});
}

std::vector<ColliderBox> stationBoxes(const Placement& s) {
    std::vector<ColliderBox> out;
    const auto add = [&](glm::vec3 c, glm::vec3 h) {
        const auto p = s.centre + s.forward*c.z + glm::vec2(s.forward.y,-s.forward.x)*c.x;
        out.push_back({{p.x,s.base+c.y,p.y}, h, s.forward});
    };
    const float hw = s.footprint.max.x, hd = s.footprint.max.y, h = float(town::Station::kHeight), t = kWall;
    const float bottom = s.footing - s.base;
    add({0.f,(h+bottom)*.5f,0.f},{hw,(h-bottom)*.5f,hd});
    add({0.0f, h + kParapet * 0.5f, hd - t * 0.5f}, {hw, kParapet * 0.5f, t * 0.5f});
    add({0.0f, h + kParapet * 0.5f, -hd + t * 0.5f}, {hw, kParapet * 0.5f, t * 0.5f});
    for (const float x : {-1.0f, 1.0f}) add({x * (hw - t * 0.5f), h + kParapet * 0.5f, 0.0f}, {t * 0.5f, kParapet * 0.5f, hd});
    add({hw - 2.0f, h + 1.4f, -hd + 2.0f}, {1.3f, 1.4f, 1.3f});
    add({-hw + 1.2f, h + 7.0f, -hd + 1.2f}, {0.15f, 7.0f, 0.15f});
    return out;
}

}                  
