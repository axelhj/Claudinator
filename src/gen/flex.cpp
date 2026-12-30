                                                                                             
                                                                                                
                                                                            
#include "gen/building.hpp"
#include "gen/office_roof.hpp"
#include "gen/industrial_detail.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

constexpr std::array<glm::vec3, 4> kCladding{{{0.82f, 0.84f, 0.86f}, {0.5f, 0.56f, 0.64f}, {0.78f, 0.74f, 0.62f}, {0.6f, 0.62f, 0.6f}}};
constexpr std::array<Surface, 3> kFronts{{{Material::Concrete, {0.85f, 0.84f, 0.8f}},
                                          {Material::Brick, {0.8f, 0.7f, 0.64f}},
                                          {Material::Aluminum, {0.7f, 0.72f, 0.74f}}}};

struct Size {
    float w, d;
};
Size sizeOf(const FlexParams& p) {
    const bool alongX = p.front == 0 || p.front == 2;
    return {alongX ? p.box.size().x : p.box.size().y, alongX ? p.box.size().y : p.box.size().x};
}

}              

FlexParams randomFlex(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    FlexParams p;
    p.seed = seed;
    p.front = front;
    const bool alongX = front == 0 || front == 2;
    const float lw = alongX ? lot.size().x : lot.size().y, ld = alongX ? lot.size().y : lot.size().x;
    const float setback = std::min(r.uniform(3.0f, 6.0f), std::max(ld * 0.2f, 1.0f));
    const float w = std::clamp(r.uniform(16.0f, 30.0f), std::min(12.0f, lw - 2.0f), lw - 2.0f);
    const float d = std::clamp(r.uniform(22.0f, 36.0f), std::min(16.0f, ld - setback - 1.0f), ld - setback - 1.0f);
    p.box = frontBox(lot, front, w, d, setback);
    p.officeDepth = std::min(r.uniform(7.0f, 9.0f), d * 0.45f);
    p.hallHeight = r.uniform(7.6f, 9.0f);
    p.cladding = {Material::CorrugatedSteel, r.pick(kCladding)};
    p.doors = w > 20.0f && r.chance(0.5f) ? 2 : 1;
    p.doorSide = r.chance(0.5f) ? 1 : -1;
    FacadeSpec& f = p.office;
    f.seed = rng::hash(seed, 5);
    f.floors = 2;
    f.groundHeight = 3.8f;
    f.floorHeight = 3.4f;
    f.a = f.b = randomWindow(r, r.chance(0.6f) ? WindowKind::Ribbon : WindowKind::Punched);
    f.bay = r.uniform(2.8f, 3.4f);
    f.corner = r.uniform(0.0f, 0.8f);
    f.wall = f.groundWall = r.pick(kFronts);
    f.door = true;
    f.doorSpec = defaultWindow(WindowKind::Storefront);
    f.doorSpec.door = true;
    return p;
}

void generateFlex(MeshBuilder& m, const FlexParams& p, int lod) {
    const std::size_t first = m.size();
    const Size s = sizeOf(p);
    const float hw = s.w * 0.5f, hd = s.d * 0.5f, zo = hd - p.officeDepth;
                                                                                  
    const Footprint hall{{-hw + 0.5f, -hd}, {hw - 0.5f, zo}};
    const auto walls = footprintWalls(hall.min, hall.max, 0.0f);
    WindowSpec door = defaultWindow(WindowKind::RollUp);
    door.width = 3.6f, door.height = 4.0f, door.sill = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const Wall& w = walls[std::size_t(i)];
        std::vector<Opening> openings;
        const bool loading=i==(p.doorSide>0 ? 1 : 3);
        if (loading && lod<2 && w.width>=4.5f) {
            const int count=w.width<12.9f ? 1 : p.doors;
            const float step = w.width / float(count + 1);
            for (int k = 1; k <= count; ++k) {
                const float x = step * float(k);
                openings.push_back({{{x - 2.1f, 0.0f}, {x + 2.1f, 4.6f}}, door, 0});
            }
        }
        wallWithOpenings(m, w, p.hallHeight, openings, p.cladding, lod);
        if (!i) continue; // Shared with the office entrance.
        works::cladding(m,w,0,w.width,p.hallHeight,p.seed,loading,lod);
        if (!loading) continue;
        works::title(m,w.frame,w.width*.5f,w.width,p.hallHeight,p.seed,true,lod);
        for (const auto& a:openings) {
            const auto o=openingIn(a.cell,a.spec);
            works::roller(m,w.frame,o.centre().x,o.w(),o.min.y,o.max.y,works::livery(p.seed),false,lod);
        }
    }
    m.surface = {Material::StandingSeam, {0.55f, 0.57f, 0.6f}};
    m.gableRoof(hall.min, hall.max, p.hallHeight, 0.15f * (hall.max.x - hall.min.x) * 0.5f, false, 0.3f, &p.cladding);

                                                                                       
    const Footprint office{{-hw, zo}, {hw, hd}};
    facadeAround(m, office, p.office, 0, lod);
    const float H = facadeHeight(p.office);
    const auto stairs = annexStairs(office, true, false, 0);
    flatRoof(m, office, H, .8f, p.office.wall, lod);
    if (lod < 2) drawEntry(m, stairs, H, true, lod);
    if (lod < 2) {
        hvacUnit(m, {hw * 0.4f, (zo + hd) * 0.5f}, {1.0f, 0.7f}, H, lod);
        const Wall fw = footprintWalls(office.min, office.max, 0.0f)[0];
        works::canopy(m,fw,p.office,p.seed,lod);
    }
    placeFrom(m, first, p.box.centre(), p.front);
}

}                  
