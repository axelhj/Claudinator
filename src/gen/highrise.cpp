// High-rise: optional masonry podium, a tower of 1-3 setback tiers (curtain wall, ribbon or
// punched grid), and a crown (flat with plant, spire, pyramid, stepped, mast).
#include "gen/building.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr float kMinTower = 9.0f;  // narrowest tier side (m)

const Surface kPlant{Material::CorrugatedSteel, {0.75f, 0.76f, 0.78f}};
const Surface kMetal{Material::Aluminum, {0.8f, 0.82f, 0.85f}};

int segmentsFor(int lod) { return lod == 0 ? 16 : lod == 1 ? 10 : 6; }

void plantBox(MeshBuilder& m, const Footprint& f, float y, float h) {
    m.surface = kPlant;
    const glm::vec2 c = f.centre(), half = f.size() * 0.5f;
    m.box({c.x, y + h * 0.5f, c.y}, {half.x, h * 0.5f, half.y}, kNoBottom);
}

void crown(MeshBuilder& m, const HighRiseParams& p, Footprint top, float y, int lod) {
    const glm::vec2 c = top.centre(), size = top.size();
    const float small = std::min(size.x, size.y);
    // Glass towers get metal crowns (a spandrel-glass box would read as a black block).
    const Surface wall = p.tower.wall.material == Material::Glass ? kMetal : p.tower.wall;
    switch (p.crown) {
        case Crown::Flat:
            flatRoof(m, top, y, 1.5f, wall, lod);
            plantBox(m, top.inset(small * 0.22f), y, 5.0f);
            break;
        case Crown::Spire:
            flatRoof(m, top, y, 1.0f, wall, lod);
            plantBox(m, top.inset(small * 0.3f), y, 4.0f);
            m.surface = kMetal;
            m.cone({c.x, y + 4.0f, c.y}, small * 0.12f, p.crownHeight, segmentsFor(lod), false);
            break;
        case Crown::Pyramid:
            m.surface = {Material::StandingSeam, {0.45f, 0.62f, 0.55f}};  // weathered copper
            m.hipRoof(top.min, top.max, y, std::min(p.crownHeight, small * 0.9f), 0.3f);
            break;
        case Crown::Stepped: {  // art-deco steps, the tower wall continuing
            Footprint f = top;
            float h = y;
            m.surface = wall;
            for (int i = 0; i < 3 && std::min(f.size().x, f.size().y) > 4.0f; ++i) {
                const float step = p.crownHeight / 3.0f;
                m.box({f.centre().x, h + step * 0.5f, f.centre().y},
                      {f.size().x * 0.5f, step * 0.5f, f.size().y * 0.5f}, kNoBottom);
                h += step;
                f = f.inset(small * 0.12f);
            }
            break;
        }
        case Crown::Mast:
            flatRoof(m, top, y, 1.2f, wall, lod);
            plantBox(m, top.inset(small * 0.25f), y, 4.5f);
            m.surface = {Material::Aluminum, {0.85f, 0.3f, 0.25f}};
            m.cylinder({c.x, y + 4.5f, c.y}, 0.5f, p.crownHeight, std::max(segmentsFor(lod) / 2, 6), false);
            m.cone({c.x, y + 4.5f + p.crownHeight, c.y}, 0.5f, 6.0f, std::max(segmentsFor(lod) / 2, 6), false);
            break;
    }
}

}  // namespace

HighRiseParams randomHighRise(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    static constexpr std::array<Surface, 4> kPodium{{{Material::Brick},
                                                     {Material::Concrete, {0.92f, 0.88f, 0.8f}},
                                                     {Material::Brick, {0.7f, 0.6f, 0.55f}},
                                                     {Material::Concrete, {0.6f, 0.6f, 0.6f}}}};
    HighRiseParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(0.5f, 1.5f));
    p.podium = r.chance(0.65f);
    p.towerInset = p.podium ? r.uniform(2.0f, 4.5f) : 0.0f;
    p.floors = r.range(20, 45);
    p.tiers = r.range(1, 3);
    p.setback = r.uniform(1.5f, 3.0f);

    FacadeSpec& pf = p.podiumFacade;
    pf.floors = r.range(2, 4);
    pf.groundHeight = 5.0f;
    pf.floorHeight = 4.0f;
    pf.a = pf.b = randomWindow(r, r.chance(0.5f) ? WindowKind::Arched : WindowKind::Punched);
    pf.bay = r.uniform(3.0f, 4.0f);
    pf.corner = r.uniform(0.8f, 1.5f);
    pf.wall = pf.groundWall = r.pick(kPodium);
    pf.groundOwn = pf.door = true;
    pf.ground = pf.doorSpec = defaultWindow(WindowKind::Storefront);
    pf.doorSpec.door = true;
    pf.seed = rng::hash(seed, 1);

    FacadeSpec& t = p.tower;
    t.floorHeight = r.uniform(3.6f, 4.0f);
    t.detailFloors = 8;  // about 30 m up: flat glass above (vertex budget); fins stay
    const float u = r.uniform();
    if (u < 0.55f) {
        t.a = t.b = randomWindow(r, WindowKind::CurtainWall);
        t.bay = r.uniform(1.5f, 2.0f);
        t.wall = t.groundWall = {Material::Glass, t.a.glassTint * 0.45f};
    } else if (u < 0.75f) {
        t.a = t.b = randomWindow(r, WindowKind::Ribbon);
        t.bay = 3.0f;
        t.wall = t.groundWall = r.pick(kPodium);
    } else {
        t.a = t.b = randomWindow(r, WindowKind::Punched);
        t.bay = r.uniform(2.0f, 2.6f);
        t.corner = r.uniform(0.8f, 1.6f);
        t.wall = t.groundWall = r.pick(kPodium);
        t.detailFloors = 4;
    }
    // Without a podium the tower meets the street with a tall glass lobby.
    t.ground = defaultWindow(WindowKind::CurtainWall);
    t.ground.sill = 0.0f;
    t.doorSpec = defaultWindow(WindowKind::Storefront);
    t.doorSpec.door = true;

    const float cu = r.uniform();
    p.crown = cu < 0.3f ? Crown::Flat : cu < 0.5f ? Crown::Spire : cu < 0.7f ? Crown::Pyramid
              : cu < 0.85f ? Crown::Stepped : Crown::Mast;
    p.crownHeight = r.uniform(8.0f, 30.0f);
    return p;
}

void generateHighRise(MeshBuilder& m, const HighRiseParams& p, int lod) {
    float y = 0.0f;
    int below = 0;  // storeys under the current tier (detailFloors counts from the street)
    Footprint tb = p.box;
    if (p.podium) {
        below = p.podiumFacade.floors;
        facadeAround(m, p.box, p.podiumFacade, p.front, lod);
        y = facadeHeight(p.podiumFacade);
        flatRoof(m, p.box, y, 0.9f, p.podiumFacade.wall, lod);
        tb = p.box.inset(p.towerInset);
    }
    // Tiers that stay at least kMinTower wide; they get 60 % / 25 % / 15 % of the floors.
    int tiers = 1;
    for (Footprint f = tb.inset(p.setback); tiers < p.tiers && std::min(f.size().x, f.size().y) >= kMinTower;
         f = f.inset(p.setback))
        ++tiers;
    static constexpr float kShare[3] = {0.6f, 0.25f, 0.15f};
    float total = 0.0f;
    for (int i = 0; i < tiers; ++i) total += kShare[i];
    int left = p.floors;
    for (int i = 0; i < tiers; ++i) {
        const bool last = i == tiers - 1;
        FacadeSpec f = p.tower;
        const int want = std::max(1, int(std::lround(float(p.floors) * kShare[i] / total)));
        f.floors = last ? left : std::min(want, left - (tiers - 1 - i));
        left -= f.floors;
        const bool street = !p.podium && i == 0;
        f.groundHeight = street ? 5.0f : f.floorHeight;
        f.groundOwn = f.door = street;
        f.seed = rng::hash(p.seed, 10 + i);
        f.detailFloors = std::max(0, p.tower.detailFloors - below);
        below += f.floors;
        facadeAround(m, tb, f, p.front, lod, y);
        y += facadeHeight(f);
        if (last) {
            crown(m, p, tb, y, lod);
        } else {
            flatRoof(m, tb, y, 0.6f, p.tower.wall, lod);
            tb = tb.inset(p.setback);
        }
    }
}

}  // namespace gen
