#include "gen/interior.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr Surface plaster{Material::TrimPaint, {.73f, .70f, .64f}};
constexpr Surface wood{Material::TrimPaint, {.29f, .19f, .12f}};
constexpr Surface frame{Material::TrimPaint, {.24f, .26f, .28f}};

bool overlaps(Footprint a, Footprint b) {
    return glm::all(glm::lessThan(a.min, b.max)) && glm::all(glm::lessThan(b.min, a.max));
}

}  // namespace

int InteriorPlan::floorAt(float y) const {
    for (std::size_t i = floors.size(); i-- > 0;)
        if (y + .045f >= floors[i].base) return int(i);
    return 0;
}

glm::vec3 InteriorPlan::liftAt(int floor) const {
    const auto& inner = floors.back().bounds;
    const float y = floor == 0 ? door.y : floors[std::size_t(floor)].base;
    return {inner.min.x + 3.65f, y + .05f, inner.min.y + 1.55f};
}

void planInteriorCore(InteriorPlan& p) {
    const auto& core = p.floors.back().bounds;
    if (p.floors.size() > 1 && core.size().x > 4.0f && core.size().y > 5.0f) {
        const float landing = p.use == InteriorUse::House ? 1.65f : 1.1f;
        const glm::vec2 at = core.min + glm::vec2(.75f, landing);
        const float run = std::min(6.7f, core.size().y - landing - 1.3f);
        p.stairs = Footprint{at, at + glm::vec2(1.45f, run)};
    }
    const auto& lobby = p.floors.front().bounds;
    const auto roll = rng::hash(p.seed, 0xA721) % 100;
    if ((p.use != InteriorUse::Office && p.use != InteriorUse::Tower) ||
        p.floors.size() < 2 || std::min(lobby.size().x, lobby.size().y) < 14.0f || roll >= 60) return;
    const auto half = glm::min(lobby.size() * .17f, glm::vec2(6.0f));
    const auto mid = lobby.centre() + glm::vec2(lobby.size().x * .10f, lobby.size().y * .08f);
    const Footprint opening{mid - half, mid + half};
    if (p.stairs && overlaps(*p.stairs, opening)) return;
    const int want = p.use == InteriorUse::Tower && p.floors.size() > 12 && roll < 17 ? 3 : 2;
    for (int i = 1; i < want; ++i) {
        const Footprint band = p.floors[std::size_t(i)].bounds.inset(1.25f);
        if (glm::any(glm::lessThan(opening.min, band.min)) || glm::any(glm::greaterThan(opening.max, band.max))) break;
        p.atrium = opening;
        p.atriumStoreys = i + 1;
    }
}

std::vector<InteriorPart> interiorStairs(const InteriorPlan& p, int from) {
    if (!p.stairs || from < 0 || from + 1 >= int(p.floors.size())) return {};
    const auto& r = *p.stairs;
    const float y0 = from == 0 ? p.door.y : p.floors[std::size_t(from)].base;
    const float y1 = p.floors[std::size_t(from + 1)].base;
    const int steps = int(std::ceil((y1 - y0) / .163f));
    std::vector<InteriorPart> parts;
    for (int i = 0; i < steps; ++i) {
        const float z0 = glm::mix(r.min.y, r.max.y, float(i) / float(steps));
        const float z1 = glm::mix(r.min.y, r.max.y, float(i + 1) / float(steps));
        const float y = glm::mix(y0, y1, float(i + 1) / float(steps));
        parts.push_back({{r.min.x, y - .18f, z0}, {r.max.x, y, z1}, wood});
    }
    return parts;
}

InteriorLayout interiorLayout(const InteriorPlan& p, int index) {
    InteriorLayout out;
    const auto& f = p.floors[std::size_t(index)];
    const Footprint b = f.bounds.inset(.31f);
    const float y = index == 0 ? p.door.y : f.base;
    const Footprint shell = f.bounds.inset(kInteriorWallDepth);
    const auto add = [&](glm::vec3 lo, glm::vec3 hi, Surface surface, bool solid = true, bool partition = false) {
        const Footprint& limit = partition ? shell : b;
        const Footprint spot{{lo.x, lo.z}, {hi.x, hi.z}};
        if (glm::any(glm::lessThan(spot.min, limit.min)) || glm::any(glm::greaterThan(spot.max, limit.max)) ||
            glm::any(glm::lessThanEqual(hi - lo, glm::vec3(.012f)))) return;
        if ((p.stairs && overlaps(spot, {p.stairs->min - .62f, p.stairs->max + .62f})) ||
            (p.atrium && overlaps(spot, {p.atrium->min - .35f, p.atrium->max + .35f}))) return;
        if (p.use == InteriorUse::Tower &&
            glm::length(glm::vec2(p.liftAt(index).x, p.liftAt(index).z) - spot.centre()) < 2.0f) return;
        if (index == 0 && std::abs(spot.centre().x - p.door.x) < 1.0f && spot.max.y > b.max.y - 2.35f) return;
        out.parts.push_back({lo, hi, surface, solid});
    };
    const auto wall = [&](glm::vec3 lo, glm::vec3 hi) { add(lo, hi, plaster, true, true); };
    const auto doorway = [&](float x, float z) {
        constexpr float opening = .52f, trim = .065f;
        const float top = std::min(y + 2.05f, f.top - .29f);
        add({x - .06f, top, z - opening}, {x + .06f, f.top - .16f, z + opening}, plaster);
        for (const float side : {-1.0f, 1.0f}) {
            const float edge = z + side * opening;
            add({x - .085f, y, edge - trim * .5f}, {x + .085f, top, edge + trim * .5f}, wood, false);
        }
        add({x - .085f, top - trim, z - opening - trim}, {x + .085f, top, z + opening + trim}, wood, false);
    };
    Rng r(rng::hash(p.seed, index, 0x720D));
    const auto furnish = [&](RoomUse use, Footprint room) {
        if (glm::any(glm::lessThan(room.size(), glm::vec2(1.35f)))) return;
        out.rooms.push_back({use, room});
        const glm::vec2 c = room.centre();
        const auto box = [&](glm::vec2 at, glm::vec2 half, float bottom, float top, Surface shade, bool solid = true) {
            add({at.x - half.x, y + bottom, at.y - half.y},
                {at.x + half.x, y + top, at.y + half.y}, shade, solid);
        };
        const Surface fabric{Material::TrimPaint, {.19f + r.uniform(0.0f, .18f), .38f, .43f}};
        if (use == RoomUse::Living) {
            const glm::vec2 seat(room.max.x - .78f, c.y);
            box(seat, {.55f, .99f}, .05f, .47f, fabric);
            box(seat + glm::vec2(.43f, 0), {.13f, .99f}, .44f, .91f, fabric);
            for (float end : {-1.0f, 1.0f}) box(seat + glm::vec2(0, .85f * end), {.54f, .13f}, .45f, .66f, fabric);
            const glm::vec2 table = seat - glm::vec2(1.12f, 0);
            box(table, {.31f, .64f}, .4f, .49f, wood);
            for (float dx : {-.23f, .23f})
                for (float dz : {-.51f, .51f}) box(table + glm::vec2(dx, dz), {.04f, .04f}, 0, .4f, wood);
        } else if (use == RoomUse::Bedroom) {
            box(c, {.73f, 1.01f}, .07f, .4f, wood);
            box(c, {.72f, .99f}, .4f, .58f, fabric);
            box(c - glm::vec2(0, .7f), {.46f, .2f}, .58f, .65f, plaster, false);
        } else if (use == RoomUse::Kitchen || use == RoomUse::Stock) {
            box({c.x, room.min.y + .48f}, {std::min(room.size().x * .4f, 1.55f), .31f}, 0, .91f, wood);
            box({c.x, room.min.y + .48f}, {.37f, .31f}, .91f, .96f, frame);
        } else if (use == RoomUse::Work || use == RoomUse::Sales) {
            const int count = std::clamp(int(room.size().x / 4.0f), 1, 5);
            for (int i = 0; i < count; ++i) {
                const glm::vec2 desk(glm::mix(room.min.x, room.max.x, (float(i) + .5f) / float(count)), c.y);
                box(desk, {.86f, .46f}, .72f, .8f, wood);
                for (const float x : {-.74f, .74f}) box(desk + glm::vec2(x, 0), {.055f, .39f}, 0, .72f, frame);
                if (use == RoomUse::Work) {
                    box(desk + glm::vec2(0, .68f), {.29f, .25f}, .34f, .43f, fabric);
                    box(desk + glm::vec2(0, .89f), {.29f, .06f}, .42f, .84f, fabric);
                    for (float dx : {-.21f, .21f})
                        for (float dz : {.50f, .86f}) box(desk + glm::vec2(dx, dz), {.035f, .035f}, 0, .34f, frame);
                }
            }
        }
    };
    if (p.use == InteriorUse::House) {
        const float x = glm::clamp(p.door.x, b.min.x + 2.0f, b.max.x - 2.0f);
        const float rearDoor = glm::mix(b.min.y, b.max.y, .27f);
        const float frontDoor = glm::mix(b.min.y, b.max.y, .69f);
        for (const float side : {-1.0f, 1.0f}) {
            const float edge = x + side * .76f;
            wall({edge - .06f, y, shell.min.y}, {edge + .06f, f.top - .16f, rearDoor - .52f});
            wall({edge - .06f, y, rearDoor + .52f}, {edge + .06f, f.top - .16f, frontDoor - .52f});
            wall({edge - .06f, y, frontDoor + .52f}, {edge + .06f, f.top - .16f, shell.max.y});
            doorway(edge, rearDoor);
            doorway(edge, frontDoor);
        }
        const float mid = glm::mix(b.min.y, b.max.y, .5f);
        wall({shell.min.x, y, mid - .06f}, {x - .82f, f.top - .16f, mid + .06f});
        furnish(RoomUse::Hall, {{x - .7f, b.min.y}, {x + .7f, b.max.y}});
        furnish(index == 0 ? RoomUse::Kitchen : RoomUse::Bedroom, {b.min, {x - .84f, mid - .1f}});
        furnish(RoomUse::Bedroom, {{b.min.x, mid + .1f}, {x - .84f, b.max.y}});
        wall({x + .82f, y, mid - .06f}, {shell.max.x, f.top - .16f, mid + .06f});
        furnish(index == 0 ? RoomUse::Living : RoomUse::Bedroom, {{x + .84f, mid + .1f}, b.max});
        furnish(index == 0 ? RoomUse::Kitchen : RoomUse::Bedroom, {{x + .84f, b.min.y}, {b.max.x, mid - .1f}});
    } else if (p.use == InteriorUse::Shop) {
        const float z = glm::mix(b.min.y, b.max.y, .32f), x = b.centre().x;
        wall({shell.min.x, y, z - .07f}, {x - .56f, f.top - .16f, z + .07f});
        wall({x + .56f, y, z - .07f}, {shell.max.x, f.top - .16f, z + .07f});
        furnish(RoomUse::Stock, {b.min, {b.max.x, z - .12f}});
        furnish(RoomUse::Sales, {{b.min.x, z + .12f}, b.max});
    } else {
        const auto c = b.centre();
        furnish(index == 0 ? RoomUse::Lobby : RoomUse::Hall, {c - glm::vec2(1.15f), c + glm::vec2(1.15f)});
        furnish(RoomUse::Work, {b.min + glm::vec2(0, .8f), {b.max.x, c.y - 1.3f}});
        furnish(RoomUse::Work, {{b.min.x, c.y + 1.3f}, b.max - glm::vec2(0, .8f)});
    }
    return out;
}

}  // namespace gen
