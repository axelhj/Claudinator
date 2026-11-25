// Office: 2-5 storeys of curtain wall, ribbon windows over spandrels, or punched precast,
// a lobby (storefront entrance) at the front, parapet, plant on the roof, entrance canopy.
#include "gen/building.hpp"

#include <algorithm>
#include <array>

namespace gen {

OfficeParams randomOffice(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    OfficeParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(1.0f, 3.0f));
    // Some are shallower front-to-back.
    const bool deepAlongZ = front == 0 || front == 2;
    const float shrink = r.uniform(0.0f, 0.3f) * (deepAlongZ ? p.box.size().y : p.box.size().x);
    if (deepAlongZ) p.box.min.y += shrink * 0.5f, p.box.max.y -= shrink * 0.5f;
    else p.box.min.x += shrink * 0.5f, p.box.max.x -= shrink * 0.5f;

    const float u = r.uniform();
    p.style = u < 0.35f ? OfficeStyle::Curtain : u < 0.75f ? OfficeStyle::Ribbon : OfficeStyle::Punched;
    p.facade.floors = r.range(2, 5);
    p.facade.groundHeight = r.uniform(4.0f, 4.6f);
    p.facade.floorHeight = r.uniform(3.5f, 3.9f);
    p.parapet = r.uniform(0.6f, 1.4f);
    p.hvac = r.range(1, 4);
    p.canopy = r.chance(0.7f);
    styleOffice(r, p);
    return p;
}

void styleOffice(Rng& r, OfficeParams& p) {
    static constexpr std::array<Surface, 4> kPanels{{{Material::Concrete, {0.9f, 0.88f, 0.84f}},
                                                     {Material::Aluminum, {0.7f, 0.72f, 0.74f}},
                                                     {Material::Brick, {0.8f, 0.75f, 0.7f}},
                                                     {Material::Concrete, {0.7f, 0.68f, 0.64f}}}};
    FacadeSpec& f = p.facade;
    f.seed = p.seed;
    f.door = true;
    f.doorSpec = defaultWindow(WindowKind::Storefront);
    f.doorSpec.door = true;
    f.rhythm = 0;
    f.rhythmLength = 1;
    f.topOwn = false;
    f.swapEvery = 0;
    switch (p.style) {
        case OfficeStyle::Curtain:
            f.a = f.b = randomWindow(r, WindowKind::CurtainWall);
            f.bay = r.uniform(1.5f, 2.2f);
            f.corner = 0.0f;
            f.wall = f.groundWall = {Material::Glass, f.a.glassTint * 0.5f};  // spandrel glass
            f.groundOwn = true;
            f.ground = f.a;
            f.ground.sill = 0.0f;  // full-height lobby glass
            break;
        case OfficeStyle::Ribbon:
            f.a = f.b = randomWindow(r, WindowKind::Ribbon);
            f.bay = r.uniform(2.8f, 3.6f);
            f.corner = r.chance(0.5f) ? 0.0f : r.uniform(0.6f, 1.5f);
            f.wall = r.pick(kPanels);
            f.groundWall = r.chance(0.5f) ? f.wall : Surface{Material::Concrete, {0.5f, 0.5f, 0.5f}};
            f.groundOwn = r.chance(0.6f);
            f.ground = defaultWindow(WindowKind::Storefront);
            break;
        case OfficeStyle::Punched:
            f.a = randomWindow(r, r.chance(0.5f) ? WindowKind::Punched : WindowKind::Casement);
            f.a.width *= 1.3f, f.a.height = 1.9f, f.a.sill = 0.8f;
            f.b = f.a;
            f.b.width *= 0.6f;
            randomRhythm(r, f);
            f.bay = r.uniform(2.2f, 3.0f);
            f.corner = r.uniform(0.6f, 1.2f);
            f.wall = r.pick(kPanels);
            f.groundWall = {Material::Concrete, {0.55f, 0.55f, 0.53f}};
            f.groundOwn = true;
            f.ground = defaultWindow(WindowKind::Storefront);
            f.swapEvery = r.chance(0.3f) ? 2 : 0;
            break;
    }
}

void generateOffice(MeshBuilder& m, const OfficeParams& p, int lod) {
    const FacadeSpec& f = p.facade;
    const float H = facadeHeight(f);
    facadeAround(m, p.box, f, p.front, lod);
    const Surface parapetWall = p.style == OfficeStyle::Curtain
                                    ? Surface{Material::Aluminum, {0.7f, 0.72f, 0.74f}}
                                    : f.wall;
    flatRoof(m, p.box, H, p.parapet, parapetWall, lod);

    // Roof layout from its own stream, so editing params doesn't reshuffle it.
    Rng r(rng::hash(p.seed, 77));
    const Footprint roof = p.box.inset(2.5f);
    const glm::vec2 rs = glm::max(roof.size(), glm::vec2(0.1f));
    // Stair / lift penthouse (every LOD: it shapes the skyline).
    const glm::vec2 ph{r.uniform(1.6f, 2.5f), r.uniform(1.4f, 2.0f)};
    const glm::vec2 pc = roof.min + ph + (rs - 2.0f * ph) * glm::vec2(r.uniform(), r.uniform());
    m.surface = {Material::Concrete, {0.8f, 0.8f, 0.78f}};
    m.box({pc.x, H + 1.6f, pc.y}, {ph.x, 1.6f, ph.y}, kNoBottom);
    if (lod >= 2) return;

    for (int i = 0; i < p.hvac; ++i) {
        const glm::vec2 half{r.uniform(0.8f, 1.4f), r.uniform(0.6f, 1.0f)};
        const glm::vec2 c = roof.min + half + (rs - 2.0f * half) * glm::vec2(r.uniform(), r.uniform());
        if (glm::all(glm::lessThan(glm::abs(c - pc), ph + half + 0.3f))) continue;  // clash
        hvacUnit(m, c, half, H, lod);
    }
    if (p.canopy) {  // over the front door
        const Wall w = footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)];
        const float y = std::min(f.groundHeight - 0.5f, 3.4f), cw = std::min(6.0f, w.width * 0.5f);
        m.surface = {Material::Aluminum, {0.3f, 0.3f, 0.32f}};
        m.block(w.frame, {{w.width * 0.5f - cw * 0.5f, y}, {w.width * 0.5f + cw * 0.5f, y + 0.25f}},
                0.0f, 2.2f, kNoBack);
    }
}

}  // namespace gen
