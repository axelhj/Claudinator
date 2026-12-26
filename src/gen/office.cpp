                                                                                          
                                                                                           
                                                                                             
#include "gen/building.hpp"
#include "gen/shopfront.hpp"
#include "gen/office_roof.hpp"
#include "gen/mediterranean.hpp"

#include <algorithm>
#include <array>

namespace gen {

OfficeParams randomOffice(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    OfficeParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(1.0f, 3.0f));
                                        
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

OfficeParams randomLoft(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    OfficeParams p;
    p.seed = seed;
    p.front = front;
    p.box = lot.inset(r.uniform(0.5f, 1.5f));
    p.style = OfficeStyle::Loft;
    p.facade.floors = r.range(3, 5);
    p.facade.groundHeight = r.uniform(4.2f, 4.8f);
    p.facade.floorHeight = r.uniform(3.6f, 4.0f);
    p.parapet = r.uniform(0.8f, 1.4f);
    p.hvac = r.range(0, 1);
    p.canopy = false;
    p.waterTank = r.chance(0.6f);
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
            f.wall = f.groundWall = {Material::Glass, f.a.glassTint * 0.5f};                   
            f.groundOwn = true;
            f.ground = f.a;
            f.ground.sill = 0.0f;                            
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
        case OfficeStyle::Loft: {
            static constexpr std::array<glm::vec3, 4> kBricks{{{0.75f, 0.42f, 0.32f},
                                                               {0.6f, 0.38f, 0.3f},
                                                               {0.85f, 0.7f, 0.55f},
                                                               {0.55f, 0.45f, 0.4f}}};
            const bool arched = r.chance(0.5f);
            f.a = randomWindow(r, arched ? WindowKind::Arched : WindowKind::Casement);
            f.a.width = r.uniform(1.5f, 1.9f), f.a.height = std::min(r.uniform(2.2f, 2.6f), f.floorHeight - 1.2f);
            f.a.sill = 0.8f;
            f.a.lintel = f.a.sillTrim = true;
            f.a.shutters = false;
            f.a.frameSurface = {Material::TrimPaint, r.chance(0.5f) ? glm::vec3(0.15f, 0.2f, 0.17f) : glm::vec3(0.1f)};
            f.b = f.a;
            f.bay = r.uniform(2.6f, 3.2f);
            f.corner = r.uniform(0.7f, 1.1f);
            f.wall = f.groundWall = {Material::Brick, r.pick(kBricks)};
            // Alternate exposed masonry with pale rendered apartments and
            // converted lofts with a darker street-level shopfront.
            const auto finish = rng::hash(p.seed,0xF1A7)%8;
            if (finish<4) {
                constexpr glm::vec3 plaster[] = {{.92f,.84f,.67f},{.88f,.87f,.82f},
                                                {.56f,.62f,.65f},{.65f,.68f,.57f}};
                f.wall = {Material::TrimPaint,plaster[finish]};
                if (finish%2) f.groundWall = {Material::Concrete,{.44f,.42f,.39f}};
            }
            f.groundOwn = true;
            f.ground = defaultWindow(WindowKind::Storefront);
            f.topOwn = arched && r.chance(0.5f);
            f.top = randomWindow(r, WindowKind::Arched);
            f.top.width = f.a.width * 0.8f, f.top.height = std::min(1.8f, f.floorHeight - 1.3f);
            break;
        }
    }
                                                                                    
    const bool glazed = f.groundOwn && f.ground.kind == WindowKind::Storefront;
    p.shops = glazed && Rng(rng::hash(p.seed, 0x5809)).chance(p.style == OfficeStyle::Loft ? 0.85f : 0.5f);
}

void generateOffice(MeshBuilder& m, const OfficeParams& p, int lod) {
    const FacadeSpec& f = p.facade;
    const float H = facadeHeight(f);
    facadeAround(m, p.box, f, p.front, lod);
    const Surface parapetWall = p.style == OfficeStyle::Curtain
                                    ? Surface{Material::Aluminum, {0.7f, 0.72f, 0.74f}}
                                    : f.wall;
    const auto variant = rng::hash(p.seed,0xC055)%4;
    if (lod < 2 && p.style != OfficeStyle::Loft) {
        m.surface = {Material::Aluminum,variant == 1 ? glm::vec3(.23f,.27f,.3f) : glm::vec3(.81f,.77f,.68f)};
        if (variant == 0 || variant == 1)
            for (float y = f.groundHeight; y < H-.5f; y += f.floorHeight)
                m.trimBand(p.box.min,p.box.max,y-.16f,y+.06f,variant ? .27f : .45f);
        if (variant == 2)
            for (const auto& w : footprintWalls(p.box.min,p.box.max,0)) {
                const auto bays = repeatAlong(w.width-2.f*f.corner,f.bay);
                for (int i = 1; i < bays.count; i += 2) {
                    const float x = f.corner+i*bays.step;
                    m.block(w.frame,{{x-.08f,f.groundHeight},{x+.08f,H+.24f}},.01f,.43f);
                }
            }
    }
    const bool access = accessibleRoof(p);
    const auto stairs = stairFootprint(p.box, false, p.seed);
    flatRoof(m, p.box, H, p.parapet, parapetWall, lod, access ? &stairs : nullptr);
    if (p.style == OfficeStyle::Loft && lod < 2) {                                        
        m.surface = {Material::Concrete, {0.78f, 0.74f, 0.66f}};
        m.trimBand(p.box.min, p.box.max, H - 0.5f, H, 0.3f);
        if (lod == 0) m.trimBand(p.box.min, p.box.max, f.groundHeight - 0.25f, f.groundHeight, 0.1f);
    }

                                                                               
    if (access) {
        for (const auto& part : roofEntry(stairs,H)) {
            const auto& b = part.bounds;
            m.surface = part.finish;
            m.box((b.min+b.max)*.5f,(b.max-b.min)*.5f);
        }
        const auto unit = roofUnit(p.box,stairs,H);
        hvacUnit(m, {(unit.min.x+unit.max.x)*.5f,(unit.min.z+unit.max.z)*.5f}, {1.25f,.85f}, H, lod);
    } else if (f.frenchBalconies) {
        mediterraneanRoof(m,p,H,lod);
    } else {
        Rng r(rng::hash(p.seed, 77));
        const Footprint roof = p.box.inset(2.5f);
        const glm::vec2 rs = glm::max(roof.size(), glm::vec2(0.1f));

        const glm::vec2 ph{r.uniform(1.6f, 2.5f), r.uniform(1.4f, 2.0f)};
        const glm::vec2 pc = roof.min + ph + (rs - 2.0f * ph) * glm::vec2(r.uniform(), r.uniform());
        m.surface = {Material::Concrete, {0.8f, 0.8f, 0.78f}};
        m.box({pc.x, H + 1.6f, pc.y}, {ph.x, 1.6f, ph.y}, kNoBottom);
        std::vector<std::pair<glm::vec2, glm::vec2>> occupied{{pc, ph}};
        if (p.waterTank) {
            const glm::vec2 tc = roof.min + 2.2f + (rs - 4.4f) * glm::vec2(r.uniform(), r.uniform());
            if (glm::any(glm::greaterThan(glm::abs(tc - pc), ph + 2.0f))) {
                occupied.emplace_back(tc, glm::vec2(1.8f));
                m.surface = {Material::Aluminum, {0.18f, 0.18f, 0.18f}};
                for (const glm::vec2 d : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)})
                    m.cylinder({tc.x + d.x * 1.1f, H, tc.y + d.y * 1.1f}, 0.12f, 3.0f, lod == 0 ? 6 : 4, false);
                m.surface = {Material::Clapboard, {0.42f, 0.3f, 0.2f}};
                m.cylinder({tc.x, H + 3.0f, tc.y}, 1.6f, 3.2f, lod == 0 ? 16 : lod == 1 ? 10 : 6, true);
                m.surface = {Material::StandingSeam, {0.3f, 0.3f, 0.3f}};
                m.cone({tc.x, H + 6.2f, tc.y}, 1.75f, 1.2f, lod == 0 ? 16 : lod == 1 ? 10 : 6);
            }
        }
        if (lod >= 2) return;

        for (int i = 0; i < p.hvac; ++i) {
            const glm::vec2 half{r.uniform(0.8f, 1.4f), r.uniform(0.6f, 1.0f)};
            const glm::vec2 c = roof.min + half + (rs - 2.0f * half) * glm::vec2(r.uniform(), r.uniform());
            if (glm::any(glm::greaterThan(half * 2.f, rs)) ||
                std::any_of(occupied.begin(), occupied.end(), [&](const auto& other) {
                    return glm::all(glm::lessThan(glm::abs(c - other.first), other.second + half + .3f));
                })) continue;
            occupied.emplace_back(c, half);
            hvacUnit(m, c, half, H, lod);
        }
    }
    if (lod >= 2) return;
    if (p.shops) shopfront(m, footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)], f, p.seed, lod);
    else if (p.canopy) {                        
        const Wall w = footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)];
        const float y = std::min(f.groundHeight - 0.5f, 3.4f), cw = std::min(6.0f, w.width * 0.5f);
        m.surface = {Material::Aluminum, {0.3f, 0.3f, 0.32f}};
        m.block(w.frame, {{w.width * 0.5f - cw * 0.5f, y}, {w.width * 0.5f + cw * 0.5f, y + 0.25f}},
                0.0f, 2.2f, kNoBack);
    }
}

}                  
