#include "gen/interior.hpp"

#include "gen/windows.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

Surface floorFinish(const InteriorPlan& plan) {
    const auto finish = rng::hash(plan.seed, 0xF1002) % 12u;
    if (plan.use == InteriorUse::House || finish >= 9u)
        return {Material::FloorBoards, glm::vec3(0.82f + 0.04f * float(finish))};
    if (finish < 4u) return {Material::Concrete, {.77f, .78f, .78f}};
    return {Material::FloorTile, {.94f, .93f, .9f}};
}

void addLevels(InteriorPlan& out, Footprint box, const FacadeSpec& f, float& y) {
    for (int i = 0; i < f.floors; ++i) {
        const float h = i == 0 ? f.groundHeight : f.floorHeight;
        out.floors.push_back({box, y, y + h, f, i});
        y += h;
    }
}

void entrance(InteriorPlan& p, Footprint box, const FacadeSpec& f, float y) {
    const Wall w = footprintWalls(box.min, box.max, y)[0];
    const float corner = std::min(f.corner, w.width * .25f);
    const Repeat bays = repeatAlong(w.width - 2.0f * corner, f.bay);
    const float left = corner + bays.step * float(bays.count / 2);
    const auto& spec = f.doorSpec;
    const Rect opening = openingIn({{left, 0.0f}, {left + bays.step, f.groundHeight}}, spec);
    float width = opening.w();
    float x = opening.centre().x;
    if (spec.kind == WindowKind::Storefront) {
        const Rect inside = opening.inset(spec.frame);
        const Repeat panes = repeatAlong(inside.w(), 1.6f);
        width = panes.step;
        x = inside.min.x + panes.centre(panes.count / 2);
    }
    const float height = std::clamp(opening.h(), 2.08f, 2.4f);
    p.door = w.frame.at(x, opening.min.y);
    p.aperture = {std::max(.46f, width * .5f - .04f), height, std::max(spec.depth + .15f, .34f)};
}

void tower(InteriorPlan& out, const HighRiseParams& p) {
    float y = 0.0f;
    Footprint box = p.box;
    if (p.podium) {
        entrance(out, box, p.podiumFacade, y);
        addLevels(out, box, p.podiumFacade, y);
        box = box.inset(p.towerInset);
    }
    int tiers = 1;
    for (Footprint f = box.inset(p.setback); tiers < p.tiers && std::min(f.size().x, f.size().y) >= 9.0f;
         f = f.inset(p.setback)) ++tiers;
    constexpr std::array shares{.6f, .25f, .15f};
    float total = 0.0f;
    for (int i = 0; i < tiers; ++i) total += shares[std::size_t(i)];
    int left = p.floors;
    for (int i = 0; i < tiers; ++i) {
        FacadeSpec f = p.tower;
        const int requested = std::max(1, int(std::lround(float(p.floors) * shares[std::size_t(i)] / total)));
        f.floors = i == tiers - 1 ? left : std::min(requested, left - (tiers - i - 1));
        left -= f.floors;
        f.groundHeight = i == 0 && !p.podium ? 5.0f : f.floorHeight;
        if (i == 0 && !p.podium) entrance(out, box, f, y);
        addLevels(out, box, f, y);
        box = box.inset(p.setback);
    }
}

}  // namespace

glm::vec3 InteriorPlan::local(glm::dvec3 at) const {
    const glm::vec3 p(at - origin);
    const glm::vec2 xz(p.x, p.z), right(front.y, -front.x);
    return {glm::dot(xz, right), p.y, glm::dot(xz, front)};
}

glm::dvec3 InteriorPlan::world(glm::vec3 at) const {
    const glm::vec2 xz = glm::vec2(front.y, -front.x) * at.x + front * at.z;
    return origin + glm::dvec3(xz.x, at.y, xz.y);
}

std::optional<InteriorPlan> interiorPlan(const Placement& p, glm::dvec2 cellOrigin) {
    const auto b = randomBuilding(p.type, p.seed, p.lot, 0);
    const glm::dvec2 centre = cellOrigin + glm::dvec2(p.centre);
    InteriorPlan out{InteriorUse::House, p.seed, {centre.x, p.base, centre.y}, p.forward, {}, {}, {}, {}, {}, 0};
    float floor = 0.0f;
    switch (p.type) {
        case BuildingType::Victorian:
            floor = .5f;
            entrance(out, b.victorian.box, b.victorian.facade, floor);
            addLevels(out, b.victorian.box, b.victorian.facade, floor);
            break;
        case BuildingType::Villa:
            entrance(out, b.villa.box, b.villa.facade, floor);
            addLevels(out, b.villa.box, b.villa.facade, floor);
            break;
        case BuildingType::Loft:
        case BuildingType::Office:
            out.use = b.office.shops ? InteriorUse::Shop : InteriorUse::Office;
            entrance(out, b.office.box, b.office.facade, floor);
            addLevels(out, b.office.box, b.office.facade, floor);
            break;
        case BuildingType::HighRise:
            out.use = InteriorUse::Tower;
            tower(out, b.highRise);
            break;
        default:
            return std::nullopt;
    }
    planInteriorCore(out);
    return out;
}

InteriorGeometry interiorShell(const InteriorPlan& p, int detail) {
    InteriorGeometry out;
    out.collision.cell = grid::cellAt(p.origin.x, p.origin.z);
    const glm::dvec2 begin = grid::cellOrigin(out.collision.cell);
    MeshBuilder m(out.mesh);
    m.windowId = kIndoorSurface;
    const auto block = [&](glm::vec3 lo, glm::vec3 hi, Surface surface, bool solid = true, bool draw = true) {
        if (glm::any(glm::lessThanEqual(hi - lo, glm::vec3(.01f)))) return;
        const glm::vec3 centre = (lo + hi) * .5f, half = (hi - lo) * .5f;
        m.surface = surface;
        if (draw) m.box(centre, half);
        if (!solid) return;
        const glm::dvec3 at = p.world(centre);
        out.collision.boxes.push_back({{float(at.x - begin.x), float(at.y), float(at.z - begin.y)}, half, p.front});
    };
    constexpr Surface wall{Material::TrimPaint, {.64f, .58f, .49f}};
    const Surface floor = floorFinish(p);
    constexpr Surface slab{Material::TrimPaint, {.68f, .68f, .65f}};
    constexpr Surface light{Material::TrimPaint, {2.1f, 1.9f, 1.45f}};
    const auto holesAt = [&](int floor) {
        std::vector<Footprint> holes;
        if (floor <= 0 || floor >= int(p.floors.size())) return holes;
        if (p.stairs) holes.push_back(*p.stairs);
        if (p.atrium && floor < p.atriumStoreys) holes.push_back(*p.atrium);
        return holes;
    };
    const auto slabWithVoids = [&](Footprint bounds, int floorIndex, float low, float high, const Surface* finish = nullptr) {
        std::vector<Footprint> pieces{bounds};
        for (const Footprint& hole : holesAt(floorIndex)) {
            std::vector<Footprint> next;
            for (const auto& a : pieces) {
                const auto lo = glm::max(a.min, hole.min), hi = glm::min(a.max, hole.max);
                if (glm::any(glm::greaterThanEqual(lo, hi))) {
                    next.push_back(a);
                    continue;
                }
                next.push_back({a.min, {lo.x, a.max.y}});
                next.push_back({{hi.x, a.min.y}, a.max});
                next.push_back({{lo.x, a.min.y}, {hi.x, lo.y}});
                next.push_back({{lo.x, hi.y}, {hi.x, a.max.y}});
            }
            pieces = std::move(next);
        }
        for (const auto& a : pieces) {
            const std::size_t start = m.size();
            block({a.min.x, low, a.min.y}, {a.max.x, high, a.max.y}, slab);
            if (!finish) continue;
            for (std::size_t j = start; j < m.size(); ++j) {
                Vertex& v = out.mesh[j];
                if (v.normal.y < 0.5f) continue;
                v.material = std::uint32_t(finish->material);
                v.color = finish->tint;
                v.uv = {v.pos.x, -v.pos.z};  // follow the building axes across the whole slab
            }
        }
    };
    constexpr Surface guard{Material::TrimPaint, {.24f, .29f, .33f}};
    for (std::size_t i = 0; i < p.floors.size(); ++i) {
        const auto& f = p.floors[i];
        const float x0 = f.bounds.min.x + .05f, x1 = f.bounds.max.x - .05f;
        const float z0 = f.bounds.min.y + .05f, z1 = f.bounds.max.y - .05f;
        const float y0 = i == 0 ? p.door.y : f.base, y1 = f.top - .16f;
        const Footprint area{{x0, z0}, {x1, z1}};
        slabWithVoids(area, int(i), y0 - .12f, y0, &floor);
        slabWithVoids(area, int(i) + 1, y1, y1 + .14f);
        for (const auto& step : interiorStairs(p, int(i))) block(step.lo, step.hi, step.surface);
        if (p.atrium && i > 0 && int(i) < p.atriumStoreys) {
            const auto& a = *p.atrium;
            for (const float x : {a.min.x, a.max.x}) {
                block({x - .045f, y0, a.min.y}, {x + .045f, y0 + 1.07f, a.max.y}, guard, true, false);
                block({x - .048f, y0 + 1.02f, a.min.y}, {x + .048f, y0 + 1.08f, a.max.y}, guard, false);
                for (int k = 0; k <= 6; ++k) {
                    const float z = glm::mix(a.min.y, a.max.y, float(k) / 6.0f);
                    block({x - .025f, y0, z - .025f}, {x + .025f, y0 + 1.05f, z + .025f}, guard, false);
                }
            }
            for (const float z : {a.min.y, a.max.y}) {
                block({a.min.x, y0, z - .05f}, {a.max.x, y0 + 1.07f, z + .05f}, guard, true, false);
                block({a.min.x, y0 + 1.02f, z - .05f}, {a.max.x, y0 + 1.08f, z + .05f}, guard, false);
                for (int k = 1; k < 6; ++k) {
                    const float x = glm::mix(a.min.x, a.max.x, float(k) / 6.0f);
                    block({x - .025f, y0, z - .025f}, {x + .025f, y0 + 1.05f, z + .025f}, guard, false);
                }
            }
        }
        if (std::abs(int(i) - detail) <= 1) {
            for (const auto& part : interiorLayout(p, int(i)).parts) block(part.lo, part.hi, part.surface, part.solid);
            if (p.use == InteriorUse::Tower) {
                const auto a = p.liftAt(int(i));
                block({a.x - .73f, y0, a.z - .72f}, {a.x + .73f, y0 + 2.45f, a.z - .61f}, guard);
                block({a.x - .7f, y0 + .02f, a.z - .6f}, {a.x + .7f, y0 + 2.2f, a.z - .56f}, slab, false);
                block({a.x - .025f, y0 + .02f, a.z - .55f}, {a.x + .025f, y0 + 2.2f, a.z - .53f}, guard, false);
                block({a.x + .76f, y0 + .98f, a.z - .66f}, {a.x + .87f, y0 + 1.19f, a.z - .53f}, light, false);
            }
        }
        const auto walls = footprintWalls(f.bounds.min, f.bounds.max, f.base);
        for (int face = 0; face < 4; ++face) {
            const Wall& side = walls[std::size_t(face)];
            const auto part = [&](float a, float b, float bottom, float top, bool collision) {
                if (b <= a || top <= bottom) return;
                const auto lo = side.frame.at(a, bottom - f.base, -.05f);
                const auto hi = side.frame.at(b, top - f.base, -kInteriorWallDepth);
                block(glm::min(lo, hi), glm::max(lo, hi), wall, collision, !collision);
            };
            const float edge = std::min(f.facade.corner, side.width * .25f);
            const Repeat bays = repeatAlong(side.width - 2.0f * edge, f.facade.bay);
            if (i == 0 && face == 0) {
                const float a = p.door.x - side.frame.origin.x - p.aperture.x, b = a + 2.0f * p.aperture.x;
                part(0.0f, a, y0, y1, true);
                part(b, side.width, y0, y1, true);
                part(a, b, y0 + p.aperture.y, y1, true);
            } else part(0.0f, side.width, y0, y1, true);
            float cursor = 0.0f;
            for (int bay = 0; bay < bays.count; ++bay) {
                const bool door = i == 0 && face == 0 && bay == bays.count / 2;
                const float a = edge + bays.step * float(bay);
                const auto& spec = windowAt(f.facade, f.storey, bay, bays.count, face == 0);
                const Rect opening = openingIn({{a, 0.0f}, {a + bays.step, f.top - f.base}}, spec);
                const float lo = door ? p.door.x - side.frame.origin.x - p.aperture.x : opening.min.x + .08f;
                const float hi = door ? lo + 2.0f * p.aperture.x : opening.max.x - .08f;
                const float bottom = door ? y0 : std::max(y0 + .48f, f.base + opening.min.y + .05f);
                const float top = door ? y0 + p.aperture.y : std::min(y1 - .12f, f.base + opening.max.y - .06f);
                if (hi - lo < .45f || top - bottom < .42f || lo < cursor) continue;
                part(cursor, lo, y0, y1, false);
                part(lo, hi, y0, bottom, false);
                part(lo, hi, top, y1, false);
                cursor = hi;
            }
            part(cursor, side.width, y0, y1, false);
        }
        if (i == 0) {
            const float a = p.door.x - p.aperture.x;
            constexpr Surface door{Material::TrimPaint, {.24f, .16f, .11f}};
            block({a - .055f, y0 + .02f, z1 - 1.65f * p.aperture.x},
                  {a + .015f, y0 + p.aperture.y - .035f, z1 - .07f}, door);
        }
        const int nx = std::clamp(int(std::ceil((x1 - x0) / 7.0f)), 1, 8);
        const int nz = std::clamp(int(std::ceil((z1 - z0) / 7.0f)), 1, 8);
        for (int ix = 0; ix < nx; ++ix)
            for (int iz = 0; iz < nz; ++iz) {
                const float x = glm::mix(x0, x1, (float(ix) + .5f) / float(nx));
                const float z = glm::mix(z0, z1, (float(iz) + .5f) / float(nz));
                const auto holes = holesAt(int(i) + 1);
                if (std::any_of(holes.begin(), holes.end(), [&](const Footprint& h) {
                    return x > h.min.x - .32f && x < h.max.x + .32f && z > h.min.y - .62f && z < h.max.y + .62f;
                })) continue;
                block({x - .32f, y1 - .09f, z - .62f}, {x + .32f, y1 - .01f, z + .62f}, light, false);
            }
    }
    return out;
}

}  // namespace gen
