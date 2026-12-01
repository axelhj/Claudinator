#include "gen/interior.hpp"

#include "gen/windows.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

void addLevels(InteriorPlan& out, Footprint box, const FacadeSpec& f, float& y) {
    for (int i = 0; i < f.floors; ++i) {
        const float h = i == 0 ? f.groundHeight : f.floorHeight;
        out.floors.push_back({box, y, y + h});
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
    InteriorPlan out{InteriorUse::House, p.seed, {centre.x, p.base, centre.y}, p.forward, {}, {}, {}};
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
    return out;
}

InteriorGeometry interiorShell(const InteriorPlan& p) {
    InteriorGeometry out;
    out.collision.cell = grid::cellAt(p.origin.x, p.origin.z);
    const glm::dvec2 begin = grid::cellOrigin(out.collision.cell);
    MeshBuilder m(out.mesh);
    m.windowId = kIndoorSurface;
    const auto block = [&](glm::vec3 lo, glm::vec3 hi, Surface surface, bool solid = true) {
        if (glm::any(glm::lessThanEqual(hi - lo, glm::vec3(.01f)))) return;
        const glm::vec3 centre = (lo + hi) * .5f, half = (hi - lo) * .5f;
        m.surface = surface;
        m.box(centre, half);
        if (!solid) return;
        const glm::dvec3 at = p.world(centre);
        out.collision.boxes.push_back({{float(at.x - begin.x), float(at.y), float(at.z - begin.y)}, half, p.front});
    };
    constexpr Surface wall{Material::TrimPaint, {.64f, .58f, .49f}};
    constexpr Surface floor{Material::TrimPaint, {.39f, .26f, .16f}};
    constexpr Surface slab{Material::TrimPaint, {.68f, .68f, .65f}};
    constexpr Surface light{Material::TrimPaint, {2.1f, 1.9f, 1.45f}};
    for (std::size_t i = 0; i < p.floors.size(); ++i) {
        const auto& f = p.floors[i];
        const float x0 = f.bounds.min.x + .05f, x1 = f.bounds.max.x - .05f;
        const float z0 = f.bounds.min.y + .05f, z1 = f.bounds.max.y - .05f;
        const float y0 = i == 0 ? p.door.y : f.base, y1 = f.top - .16f;
        block({x0, y0 - .12f, z0}, {x1, y0, z1}, floor);
        block({x0, y1, z0}, {x1, y1 + .14f, z1}, slab);
        block({x0, y0, z0}, {x0 + .18f, y1, z1}, wall);
        block({x1 - .18f, y0, z0}, {x1, y1, z1}, wall);
        block({x0, y0, z0}, {x1, y1, z0 + .18f}, wall);
        if (i == 0) {
            const float a = p.door.x - p.aperture.x, b = p.door.x + p.aperture.x;
            block({x0, y0, z1 - .22f}, {a, y1, z1}, wall);
            block({b, y0, z1 - .22f}, {x1, y1, z1}, wall);
            block({a, y0 + p.aperture.y, z1 - .22f}, {b, y1, z1}, wall);
            constexpr Surface door{Material::TrimPaint, {.24f, .16f, .11f}};
            block({a - .055f, y0 + .02f, z1 - 1.65f * p.aperture.x},
                  {a + .015f, y0 + p.aperture.y - .035f, z1 - .07f}, door);
        } else block({x0, y0, z1 - .18f}, {x1, y1, z1}, wall);
        const int nx = std::clamp(int(std::ceil((x1 - x0) / 7.0f)), 1, 8);
        const int nz = std::clamp(int(std::ceil((z1 - z0) / 7.0f)), 1, 8);
        for (int ix = 0; ix < nx; ++ix)
            for (int iz = 0; iz < nz; ++iz) {
                const float x = glm::mix(x0, x1, (float(ix) + .5f) / float(nx));
                const float z = glm::mix(z0, z1, (float(iz) + .5f) / float(nz));
                block({x - .32f, y1 - .09f, z - .62f}, {x + .32f, y1 - .01f, z + .62f}, light, false);
            }
    }
    return out;
}

}  // namespace gen
