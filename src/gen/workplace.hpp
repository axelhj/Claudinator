#pragma once

#include "gen/interior.hpp"
#include "gen/interior_wreck.hpp"
#include "gen/office_roof.hpp"
#include "gen/workplace_fittings.hpp"
#include "rng.hpp"

namespace gen {



template<class Block>
void hallWall(const InteriorPlan& plan,const Wall& wall, float low, float high, const glm::vec3* opening,
              float half, float height, Block block) {
    const auto part = [&](float a, float b, float bottom) {
        const auto& f = wall.frame;
        std::vector<float> bands{bottom,high};
        for (const auto& breach:plan.breaches)
            for (float h:{breach.bottom,breach.top}) if (h>bottom && h<high) bands.push_back(h);
        std::sort(bands.begin(),bands.end());
        for (std::size_t i=1;i<bands.size();++i)
            intactWall(plan,wall,.5f*(bands[i-1]+bands[i]),a,b,[&](float start,float end) {
                const auto lo=f.at(start,bands[i-1]-f.origin.y,-.045f);
                const auto hi=f.at(end,bands[i]-f.origin.y,-.19f);
                block(glm::min(lo,hi),glm::max(lo,hi),{Material::Concrete,{.62f,.65f,.64f}});
            });
    };
    if (!opening) return part(0, wall.width, low);
    const float x = glm::dot(*opening - wall.frame.origin, wall.frame.right);
    part(0, x - half, low);
    part(x + half, wall.width, low);
    part(x - half, x + half, low + height);
}

template<class Block>
void buildHall(const InteriorPlan& p,MeshBuilder& m,int detail,Block block) {
    const auto& hall = *p.hall;
    const auto bounds = hall.bounds.inset(.035f);
    const auto a = bounds.min, b = bounds.max;
    const float y = hall.height - .21f;
    const bool standalone = hall.officeFace < 0;
    const int door = standalone ? 0 : (hall.officeFace + 2) % 4;
    const auto walls = footprintWalls(hall.bounds.min, hall.bounds.max, 0);
    for (int i = 0; i < 4; ++i)
        hallWall(p,walls[i], 0, y, i == door ? &hall.opening : nullptr,
                 standalone ? p.aperture.x : .91f, standalone ? p.aperture.y : 2.45f, block);
    constexpr Surface steel{Material::Aluminum, {.22f, .26f, .31f}};
    constexpr Surface slab{Material::Concrete, {.45f, .47f, .46f}};
    constexpr Surface safety{Material::TrimPaint, {.96f, .56f, .075f}};
    constexpr Surface lit{Material::TrimPaint, {2.1f, 2.05f, 1.94f}};
    block({a.x, -.14f, a.y}, {b.x, 0, b.y}, slab);
    if (hall.workshop) block({a.x, y, a.y}, {b.x, y + .14f, b.y}, steel);
    if (standalone && !p.breaches.empty()) {
        wreckFloor(p,0,0,y,block);
        return;
    }
    const bool active=detail>=0 && detail<=1 && p.breaches.empty();
    const auto accent=works::livery(p.seed);
    if (active) for (int i=0;i<4;++i)
        works::lining(m,walls[i],i==door ? &hall.opening : nullptr,
                      standalone ? p.aperture.x : .91f,standalone ? p.aperture.y : 2.45f,accent);
    const auto service = hallStairs(hall.bounds);
    const auto size = bounds.size();
    if (hall.workshop) {
        const float crane = y - 1.15f, rail = b.y - .37f * size.y;
        for (float x : {a.x + .3f, b.x - .3f}) {
            block({x - .12f, crane - .2f, a.y}, {x + .12f, crane, b.y}, steel, false);
            for (float z = a.y + 1; z < b.y - 1; z += 5.5f)
                block({x - .12f, 0, z - .12f}, {x + .12f, crane, z + .12f}, steel);
        }
        block({a.x + .2f, crane, rail - .22f}, {b.x - .2f, crane + .43f, rail + .22f}, safety, false);
        const float lift = a.x + .43f * size.x;
        block({lift - .48f, crane - .4f, rail - .31f}, {lift + .48f, crane, rail + .31f}, steel, false);
        for (float x : {lift - .14f, lift + .14f})
            block({x - .026f, crane - 1.97f, rail - .02f}, {x + .026f, crane, rail + .02f}, steel, false);
        block({lift - .22f, crane - 2.2f, rail - .12f}, {lift + .22f, crane - 1.95f, rail + .12f}, safety, false);
        if (active) works::hoist(m,lift,crane,rail);
    }
    const int spans = std::max(1, int(size.y / 5));
    for (int i = 0; i < spans; ++i) {
        const float z = a.y + size.y * (i + .5f) / spans;
        const bool overStair = !hall.workshop && z < service.max.y + .3f;
        block({a.x, y - .36f, z - .095f}, {overStair ? service.min.x - .14f : b.x, y, z + .095f}, steel, false);
        if (active) works::joist(m,a.x+.178f,overStair ? service.min.x-.14f : b.x-.178f,y,z);
        const int n = std::max(1, int(size.x / 7));
        for (int j = 0; j < n; ++j) {
            const float x = a.x + size.x * (j + .5f) / n;
            if (overStair && x > service.min.x - 1.f) continue;
            block({x - .85f, y - .46f, z - .14f}, {x + .85f, y - .36f, z + .14f}, lit, false);
            if (active) works::fixture(m,x,y,z);
        }
    }

    Rng r(rng::hash(p.seed, 0xD0C));
    const float end = std::min(b.y - 3.2f, hall.opening.z - 1.85f);
    block({a.x + .5f, -.01f, end}, {b.x - .5f, .009f, end + .11f}, safety, false);
    int row=0;
    for (float x = a.x + 1.5f; x < b.x - 1.0f; x += 4.7f) {
        if (end < a.y + 3 || (!hall.workshop && x > service.min.x - 2.f)) break;
        block({x + .83f, -.01f, a.y + .7f}, {x + .92f, .012f, end}, safety, false);
        ++row;
        if (active) {
            const float length=end-a.y-.7f;
            m.surface=works::yellow;
            m.quad({x-.86f,.019f,end-length*.5f},{.047f,0,0},{0,0,-length*.5f});
            if (x+3.517f<b.x-.22f) {
                m.surface=works::white;
                for (int j=-2;j<=2;++j)
                    m.quad({x+2.35f+.449f*j,.019f,end+.719f},{.102f,0,0},{-.235f,0,-.469f});
            }
        }
        for (float z = a.y + 2; z < end - 1; z += 2.65f) {
            if (hall.workshop) {
                const int station = r.range(0, 3);
                const Surface enamel = station == 0 ? Surface{Material::TrimPaint, {.16f, .43f, .41f}}
                    : station == 1 ? Surface{Material::TrimPaint, {.17f, .34f, .57f}}
                    : Surface{Material::TrimPaint, {.58f, .17f, .085f}};
                const auto part = [&](float dx, float dz, float w, float d, float low, float high, Surface s) {
                    block({x + dx - w, low, z + dz - d}, {x + dx + w, high, z + dz + d}, s, false);
                };
                if (station == 3) {

                    for (int j = 0; j < 5; ++j) {
                        const float h = j * .18f;
                        for (float end : {-.77f, .77f}) part(0, end, .48f, .07f, h, h + .07f, steel);
                        for (float dx : {-.32f, 0.f, .32f})
                            part(dx, 0, .15f, 1, h + .07f, h + .18f, {Material::TrimPaint, {.75f, .56f, .33f}});
                    }
                    block({x - .48f, 0, z - 1}, {x + .48f, .9f, z + 1}, steel, true, false);
                    continue;
                }
                block({x - .53f, 0, z - .9f}, {x + .53f, .12f, z + .9f}, steel);
                block({x - .51f, .12f, z - .87f}, {x + .51f, .89f, z + .87f}, enamel);
                block({x - .61f, .89f, z - 1}, {x + .61f, .98f, z + 1}, steel);
                for (float side : {-1.f, 1.f}) for (int j = 0; j < 3; ++j) {
                    const float h = .2f + .22f * j;
                    part(side * .52f, 0, .015f, .77f, h, h + .17f, steel);
                    part(side * .55f, 0, .025f, .21f, h + .08f, h + .11f, slab);
                }
                if (station == 0) {
                    for (float end : {-.72f, .72f})
                        part(0, end, .31f, .18f, .98f, 1.49f, enamel);
                    part(0, 0, .105f, .55f, 1.17f, 1.38f, slab);
                    part(.36f, 0, .055f, .92f, 1.02f, 1.13f, safety);
                } else if (station == 1) {
                    part(-.32f, 0, .1f, .14f, .98f, 2.21f, steel);
                    part(0, 0, .47f, .24f, 1.85f, 2.15f, enamel);
                    part(.11f, 0, .065f, .065f, 1.41f, 1.86f, slab);
                    part(.1f, 0, .23f, .29f, 1.15f, 1.24f, safety);
                } else {
                    part(-.37f, 0, .05f, .88f, .98f, 1.92f, steel);
                    for (int i = 0; i < 7; ++i) {
                        const float dz = -.64f + i * .2f;
                        part(-.30f, dz, .025f, .04f, 1.19f + i * .045f, 1.74f, slab);
                        part(-.30f, dz, .03f, .07f, 1.69f, 1.8f, safety);
                    }
                    part(.1f, .45f, .24f, .32f, .98f, 1.23f, enamel);
                }
                if (active) works::equipment(m,station,x,z);
                continue;
            }
            const int tiers = r.range(2, 4);
            if (active && z+2.65f>=end-1) works::rackEnd(m,x,z,row,accent);
            for (float dx : {-.56f, .56f}) for (float dz : {-1.12f, 1.12f})
                block({x + dx - .05f, 0, z + dz - .05f}, {x + dx + .05f, 1.28f * tiers, z + dz + .05f}, steel);
            for (int j = 0; j < tiers; ++j) {
                const float base = j * 1.28f + .16f;
                block({x - .59f, base - .12f, z - 1.16f}, {x + .59f, base, z + 1.16f}, safety);
                for (float dz : {-.51f, .51f}) {
                    if (r.chance(.17f)) continue;
                    const float top = base + r.uniform(.48f, 1.03f);
                    const auto carton = glm::vec3(.62f,.41f,.23f) * r.uniform(.7f,1.15f);
                    block({x - .48f, base, z + dz - .45f}, {x + .48f, top, z + dz + .45f},
                          {Material::TrimPaint, carton});
                    works::package(m,x,z+dz,base,top,j,active);
                }
            }
        }
    }
}

template<class Add>
void publicRooms(InteriorLayout& out, const InteriorPlan& p, int index, Footprint b, float y, Add add) {
    constexpr Surface oak{Material::TrimPaint, {.36f, .18f, .085f}};
    constexpr Surface stone{Material::Concrete, {.76f, .73f, .65f}};
    constexpr Surface cloth{Material::Cloth, {.12f, .24f, .32f}};
    constexpr Surface dark{Material::TrimPaint, {.075f, .09f, .11f}};
    const auto box = [&](float x, float z, float w, float d, float low, float high, Surface s) {
        const auto count=out.parts.size();
        add({x - w, y + low, z - d}, {x + w, y + high, z + d}, s);
        return count!=out.parts.size();
    };
    if (p.hall) {
        const auto& h = *p.hall;
        if (!index) out.rooms.push_back({h.workshop ? RoomUse::Workshop : RoomUse::Storage, h.bounds.inset(.3f)});
        if (h.officeFace < 0) return;
        out.rooms.push_back({index ? RoomUse::Work : RoomUse::Dispatch, b});
        const float x = p.stairs->centre().x < b.centre().x ? b.max.x - 1.45f : b.min.x + 1.45f;
        for (float z : {b.min.y + 1.05f, b.max.y - 1.05f}) {
            if (!index && z > b.centre().y && !h.workshop) continue;
            if (std::abs(x - p.door.x) < 1.85f) continue;
            box(x, z, .94f, .39f, 0, .79f, oak);
            box(x, z, .31f, .08f, .79f, 1.26f, dark);
            box(x + .59f, z, .18f, .15f, .79f, .91f, stone);
            const float side=z<b.centre().y ? 1.f : -1.f;
            const float seat=z+side*.74f;
            if (box(x,seat,.22f,.21f,0,.45f,cloth)) out.seats.push_back({{x,y+.45f,seat},{0,-side}});
        }
        return;
    }
    const float mid = b.centre().x;
    out.rooms.push_back({index ? RoomUse::Chamber : RoomUse::Lobby, b});
    const float front = b.min.y + 2.1f;

    const float span = std::min(3.55f, b.size().x * .23f);
    box(mid, front, span, .43f, 0, .98f, oak);
    box(mid, front, span + .07f, .48f, .98f, 1.06f, stone);
    for (float x = mid - span + .6f; x < mid + span; x += 1.25f) {
        if (box(x, front - .81f, .27f, .24f, 0, .48f, cloth))
            out.seats.push_back({{x,y+.48f,front-.81f},{0,1}});
        box(x, front - 1.03f, .27f, .05f, .48f, 1.07f, cloth);
        box(x, front, .19f, .08f, 1.06f, 1.19f, dark);
    }
    const float top = p.floors[std::size_t(index)].top - y - .17f;
    const Surface brass{Material::Aluminum, {.86f, .62f, .23f}};

    const float screen = b.min.y + .34f;
    box(mid, screen, 1.7f, .14f, 0, top, stone);
    box(mid, screen + .16f, 1.32f, .04f, 0, top, cloth);
    for (float dx : {-1.23f, 1.23f}) box(mid + dx, screen + .22f, .035f, .024f, 0, top, brass);
    for (int j = 0; j < 6; ++j)
        box(mid, screen + .23f, .19f + .079f * j, .027f, 1.65f + .12f * j, 1.78f + .12f * j, brass);
    for (int j = 0; j < 5; ++j)
        box(mid, screen + .23f, .65f - j * .12f, .027f, 2.38f + .08f * j, 2.47f + .08f * j, brass);
    box(mid, front + .45f, span - .12f, .025f, .12f, .84f, cloth);
    for (float dx = -span + .24f; dx < span; dx += .6f)
        box(mid + dx, front + .49f, .023f, .02f, .12f, .84f, brass);
    for (float side : {-1.f, 1.f}) {
        const float x = mid + side * 2.66f;
        const float column = mid + side * std::min(b.size().x * .32f, 5.1f);
        for (float z = front + 1.4f; z < b.max.y - 1.8f; z += 5.5f) {
            box(column, z, .24f, .24f, 0, top, stone);
            for (float base : {0.f, top - .29f}) {
                box(column, z, .34f, .34f, base, base + .26f, oak);
                box(column, z, .36f, .36f, base + .26f, base + .29f, brass);
            }
        }
        if (!index) {

            for (float z = front + 3; z < b.max.y - 1.95f; z += 3.65f) {
                for (float dz : {-.69f, 0.f, .69f}) {
                    if (box(x, z + dz, .32f, .31f, .39f, .52f, cloth))
                        out.seats.push_back({{x,y+.52f,z+dz},{-side,0}});
                    box(x + side * .28f, z + dz, .055f, .31f, .52f, .99f, cloth);
                    for (float dx : {-.24f, .24f}) box(x + dx, z + dz, .04f, .22f, 0, .39f, oak);
                }
                box(x, z - 1.46f, .28f, .28f, 0, .58f, stone);
                for (int j = -2; j <= 2; ++j)
                    box(x + .12f * j, z - 1.46f, .095f, .18f, .58f, 1.49f - .17f * std::abs(j),
                        {Material::TrimPaint, {.12f, .35f + j * .04f, .16f}});
            }
        } else {
            for (float z = front + 2.15f; z < b.max.y - 1.6f; z += 1.52f) {
                if (box(x, z, 1.52f, .26f, .37f, .48f, oak))
                    for (float dx : {-.96f,0.f,.96f}) out.seats.push_back({{x+dx,y+.48f,z},{0,-1}});
                box(x, z + .22f, 1.52f, .055f, .48f, .98f, cloth);
                for (float dx : {-1.3f, 1.3f}) box(x + dx, z, .07f, .19f, 0, .37f, dark);
            }
        }
    }
}
}
