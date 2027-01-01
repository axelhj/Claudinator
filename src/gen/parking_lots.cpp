#include "gen/parking_lots.hpp"

#include "gen/parking.hpp"
#include "gen/city_meadow.hpp"
#include "mesh.hpp"
#include "parking_sites.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr Surface kPaving{Material::Asphalt, {0.72f, 0.73f, 0.73f}};
constexpr Surface kLine{Material::TrimPaint, {0.93f, 0.9f, 0.78f}};
constexpr Surface kIsland{Material::Concrete, {0.74f, 0.7f, 0.62f}};
constexpr float kEntrance = 3.85f, kBay = 2.7f;

struct Lot {
    const town::Plot& plot;
    glm::dvec2 origin;
    glm::vec2 half;
    float height, low, apron, entryHeight, lip = 0.0f;

    Lot(const town::Plot& p, const town::Plan& plan, grid::CellCoord cell, bool matchRoad, double access = 0.)
        : plot(p), origin(grid::cellOrigin(cell)), half(town::parkingHalf(p)), apron(float(p.size.y * 0.5 + 2.05)) {
        const auto [bottom, top] = town::parkingHeights(plan.island(), p);
        height = float(top) + 0.055f;
        low = float(bottom) - 0.15f;
        entryHeight = float(plan.island().ground(p.centre + p.front * double(apron))) + 0.045f;
        if (access > 0.) {
            apron = float(access);
            lip = apron - 1.10f;
            entryHeight = float(town::roadHeight(plan.island(), p.centre + p.front * access)) + .025f;
            return;
        }
        if (!matchRoad) return;
        const double fence = p.size.y * 0.5;
        const auto start = p.centre + p.front * fence, end = start + p.front * 32.0;
        const auto roads = plan.roadsNear(cell, 38.0);
        double nearest = 32.0;
        for (const auto& ref : roads.roads) {
            const town::Road& road = *ref.road;
            if (road.kind == town::RoadKind::Highway) continue;
            for (std::size_t k = 1; k < road.pts.size(); ++k) {
                const auto a = road.pts[k - 1], b = road.pts[k];
                const auto crossing = town::segmentCross(start, end, a, b);
                if (!crossing || crossing->x * 32.0 >= nearest) continue;
                const auto dir = glm::normalize(b - a);
                const double crossingAngle = std::abs(glm::dot(glm::dvec2(dir.y, -dir.x), p.front));
                if (crossingAngle < 0.65) continue;
                const double edge = fence + 32.0 * crossing->x - road.width / (2.0 * crossingAngle);
                if (edge < half.y + 1.25 || edge > fence + 11.0) continue;
                const auto contact = p.centre + p.front * (edge + 0.8);
                entryHeight = float(!road.grade ? town::roadHeight(plan.island(), contact)
                                                       : road.gradeAt(town::arcLength(road, contact))) + 0.025f;
                apron = float(edge + 0.8);
                lip = float(edge - 0.30);
                nearest = crossing->x * 32.0;
            }
        }
    }
    glm::vec3 at(glm::vec3 local) const {
        const glm::dvec2 p = plot.centre + plot.right() * double(local.x) + plot.front * double(local.z) - origin;
        return {float(p.x), local.y, float(p.y)};
    }
    glm::vec2 local(glm::dvec2 world) const {
        const auto d = world - plot.centre;
        return {float(glm::dot(d, plot.right())), float(glm::dot(d, plot.front))};
    }
    template <class Fn>
    void slots(Fn&& f) const {
        const int n = int((2.0f * half.x - 1.1f) / kBay);
        for (const int row : {-1, 1})
            for (int i = 0; i < n; ++i) {
                const float x = (float(i) - float(n - 1) * 0.5f) * kBay;
                if (row > 0 && std::abs(x) < kEntrance + kBay * 0.5f) continue;
                f(x, row, float(row) * (half.y - 2.9f));
            }
    }
};

struct Draw {
    const Lot& lot;
    MeshBuilder* mesh;
    CellColliders* collision;

    void box(glm::vec3 at, glm::vec3 half, Surface surface, bool solid = true) const {
        if (mesh) {
            mesh->surface = surface;
            mesh->block({lot.at(at), glm::vec3(lot.plot.right().x, 0, lot.plot.right().y),
                         {0, 1, 0}, glm::vec3(lot.plot.front.x, 0, lot.plot.front.y)},
                        {{-half.x, -half.y}, {half.x, half.y}}, -half.z, half.z, kAllFaces);
        }
        if (solid && collision) collision->boxes.push_back({lot.at(at), half, glm::vec2(lot.plot.front)});
    }

    void ramp(float x, float half, float z0, float h0, float z1, float h1) const {
        if (z1 < z0) {
            std::swap(z0, z1);
            std::swap(h0, h1);
        }
        const auto a = lot.at({x - half, h0, z0}), b = lot.at({x + half, h0, z0});
        const auto c = lot.at({x + half, h1, z1}), d = lot.at({x - half, h1, z1});
        if (mesh) {
            mesh->surface = kPaving;
            mesh->quad(a, d, c, b, {-half, z0}, {-half, z1}, {half, z1}, {half, z0});
        }
        if (collision) collision->triangles.insert(collision->triangles.end(), {a, d, c, a, c, b});
    }

    void entrance() const {
        if (lot.lip > 0) {
            const float lipHeight = lot.entryHeight + 0.17f;
            ramp(0, kEntrance, lot.half.y - 0.06f, lot.height, lot.lip, lipHeight);
            ramp(0, kEntrance, lot.lip, lipHeight, lot.apron, lot.entryHeight);
        } else ramp(0, kEntrance, lot.half.y - 0.06f, lot.height, lot.apron, lot.entryHeight);
    }
};

template <class Fn>
void eachLot(const town::Plan& plan, grid::CellCoord cell, Fn&& f, bool matchRoad = false, bool local = true) {
    const auto plots = plan.plotsAt(cell);
    for (const auto& ref : plots.plots)
        if (ref.plot->parking != town::ParkingUse::None) f(Lot(*ref.plot, plan, cell, matchRoad));
    if (local) {
        const auto park = greenway::survey(plan, cell);
        if (park.parking) f(Lot(*park.parking, plan, cell, false, park.apron));
    }
}

void surface(const Draw& d, int lod) {
    const Lot& l = d.lot;
    const auto h = l.half;
    const float y = l.height;
    d.box({0, (y + l.low) * 0.5f, 0}, {h.x, (y - l.low) * 0.5f, h.y}, kPaving);
    d.entrance();
    if (lod == 2) return;
    d.box({0, y + 0.09f, -h.y + 0.1f}, {h.x, 0.09f, 0.10f}, kIsland);
    for (float side : {-1.0f, 1.0f}) {
        d.box({side * (h.x - 0.1f), y + 0.09f, 0}, {0.10f, 0.09f, h.y}, kIsland);
        d.box({side * (h.x + kEntrance) * 0.5f, y + 0.09f, h.y - 0.1f},
              {(h.x - kEntrance) * 0.5f, 0.09f, 0.1f}, kIsland);
        const float u = side * (h.x - 0.68f);
        d.box({u, y + 0.1f, 0}, {0.5f, 0.15f, 0.8f}, kIsland);
        d.box({u, y + 2.45f, 0}, {0.071f, 2.45f, 0.071f}, {Material::Aluminum, glm::vec3(0.52f)});
        d.box({u - 0.31f * side, y + 4.93f, 0}, {0.42f, 0.09f, 0.22f},
              {Material::Lamp, {0.83f, 0.87f, 0.89f}}, false);
    }
    if (d.mesh) l.slots([&](float x, int row, float z) {
        for (float edge : {-kBay * 0.5f, kBay * 0.5f})
            d.box({x + edge, y + 0.016f, z}, {0.055f, 0.004f, 2.52f}, kLine, false);
        d.box({x, y + 0.028f, z + row * 2.2f}, {0.79f, 0.028f, 0.11f}, kIsland, false);
    });
}

float innerHalf(const Lot& lot) { return lot.half.x - town::kGarageRamp; }

template <class Fn>
void garageBays(const Lot& lot, Fn&& f) {
    constexpr float pitch = 5.8f;
    const int count = std::max(2, int((2.0f * lot.half.y - 2.0f * town::kGarageLanding - 2.0f) / pitch));
    for (int deck = 0; deck < town::kGarageDecks; ++deck)
        for (float side : {-1.0f, 1.0f})
            for (int k = 0; k < count; ++k)
                f(deck, side * (innerHalf(lot) - 1.6f), (float(k) - float(count - 1) * 0.5f) * pitch);
}

void garage(const Draw& d, int lod) {
    constexpr Surface concrete{Material::Concrete, {0.73f, 0.72f, 0.67f}};
    constexpr Surface rail{Material::TrimPaint, {0.41f, 0.48f, 0.48f}};
    const Lot& l = d.lot;
    const auto h = l.half;
    const float inner = innerHalf(l), run = h.y - town::kGarageLanding;
    const float top = l.height + (town::kGarageDecks - 1) * town::kGarageRise;
    d.box({0, (l.height + l.low) * 0.5f, 0}, {h.x, (l.height - l.low) * 0.5f, h.y}, kPaving);
    d.entrance();
    for (int k = 0; k < town::kGarageDecks; ++k) {
        const float y = l.height + k * town::kGarageRise;
        if (k > 0) {
            d.box({0, y - 0.14f, 0}, {inner + 0.015f, 0.14f, h.y}, concrete);
            for (float x : {-1.0f, 1.0f})
                for (float z : {-1.0f, 1.0f})
                    d.box({x * (h.x + inner) * 0.5f, y - 0.14f, z * (h.y + run) * 0.5f},
                          {town::kGarageRamp * 0.5f, 0.14f, town::kGarageLanding * 0.5f + 0.015f}, concrete);
            for (float z : {-h.y + 0.15f, h.y - 0.15f})
                d.box({0, y + 0.46f, z}, {h.x, 0.46f, 0.15f}, rail);
        }
        for (float x : {-1.0f, 1.0f}) {
            d.box({x * (h.x - 0.1f), y + 0.41f, 0}, {0.10f, 0.41f, h.y}, rail);
            if (k > 0) d.box({x * (inner + 0.075f), y + 0.45f, 0}, {0.075f, 0.45f, run - 0.55f}, rail);
        }
        if (k + 1 == town::kGarageDecks) continue;
        const float side = k % 2 == 0 ? 1.0f : -1.0f;
        const float rampX = side * (h.x + inner) * 0.5f;

        const auto rise = [](float t) {
            const float edge = std::min(t, 1.f-t);
            const float eased = (edge < .1f ? 5.f*edge*edge : edge-.05f) / .9f;
            return (t > .5f ? 1.f - eased : eased) * town::kGarageRise;
        };
        const auto at = [&](float t) { return side * (run+.04f) * (2.f*t-1.f); };
        float last = 0;
        for (float t : {.05f,.1f,.9f,.95f,1.f}) {
            d.ramp(rampX,town::kGarageRamp*.5f,at(last),y+rise(last),at(t),y+rise(t));
            last = t;
        }
        if (lod < 2) {
            const int segments = int(std::ceil(2.0f * run / 2.3f));
            for (int i = 0; i < segments; ++i) {
                const float f = (float(i) + 0.5f) / segments;
                const float z = side * glm::mix(-run, run, f);
                const float r = y + rise(f);
                for (float x : {h.x - 0.12f, inner + 0.12f})
                    d.box({side * x, r + 0.46f, z}, {0.11f, 0.47f, run / segments}, rail);
            }

            constexpr Surface amber{Material::TrimPaint,{1.45f,.86f,.095f}};
            const float turn = -side * (run + town::kGarageLanding * .5f);
            d.box({side*inner*.44f,y+.014f,turn},{inner*.39f,.009f,.115f},amber,false);
            for (int j=0; j<5; ++j)
                d.box({side*(inner*.90f-j*.19f),y+.014f,turn},{.10f,.009f,.12f+j*.14f},amber,false);
            for (float z : {-0.53f * run, 0.53f * run})
                d.box({0, y + town::kGarageRise - 0.33f, z}, {1.17f, 0.074f, 0.23f},
                      {Material::Lamp, {0.82f, 0.9f, 0.89f}}, false);
        }
    }
    for (float x : {-h.x + 0.31f, h.x - 0.31f})
        for (float z : {-h.y + 0.29f, 0.0f, h.y - 0.29f})
            d.box({x, (top + l.height) * 0.5f, z}, {0.30f, (top - l.height) * 0.5f, 0.28f}, concrete);
    if (lod < 2 && d.mesh) garageBays(l, [&](int k, float x, float z) {
        const float y = l.height + k * town::kGarageRise + 0.015f;
        d.box({x - std::copysign(1.26f, x), y, z}, {0.036f, 0.005f, 2.83f}, kLine, false);
        for (float v : {-2.83f, 2.83f}) d.box({x, y, z + v}, {1.3f, 0.005f, 0.034f}, kLine, false);
    });
}

void drawLot(const Draw& d, int lod) {
    if (d.lot.plot.parking == town::ParkingUse::Garage) garage(d, lod);
    else surface(d, lod);
}

}              

void addParkingLots(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    MeshBuilder mesh(out);
    eachLot(plan, cell, [&](const Lot& l) { drawLot({l, &mesh, nullptr}, lod); }, true);
}

void parkingColliders(CellColliders& out, const town::Plan& plan) {
    eachLot(plan, out.cell, [&](const Lot& l) { drawLot({l, nullptr, &out}, 0); }, true);
}

void lotCars(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell) {
    const auto origin = grid::cellOrigin(cell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            eachLot(plan, {cell.x + dx, cell.z + dz}, [&](const Lot& l) {
                std::erase_if(out, [&](const Plant& car) {
                    const auto p = l.local(origin + glm::dvec2(car.pos.x, car.pos.z));
                    return std::abs(p.x) < 5.9f && p.y > l.half.y - 0.1f && p.y < l.apron + 6.0f;
                });
            }, false, dx == 0 && dz == 0);
    eachLot(plan, cell, [&](const Lot& l) {
        Rng r(rng::hash(l.plot.seed, 0x5E71));
        if (l.plot.parking == town::ParkingUse::Garage) {
            int occupied = -1;
            garageBays(l, [&](int level, float x, float z) {
                if (occupied == level && !r.chance(0.45f)) return;
                occupied = level;
                const auto dir = l.plot.front * (x < 0.0f ? 1.0 : -1.0);
                const auto model = pickModel(r, false);
                out.push_back({model, l.at({x, l.height + level * town::kGarageRise, z}),
                    float(std::atan2(dir.x, dir.y)), 1.0f, pickPaint(r, model)});
            });
            return;
        }
        l.slots([&](float x, int row, float z) {
            if (!r.chance(0.65f)) return;
            const auto dir = l.plot.front * -double(row);
            const auto model = pickModel(r, false);
            out.push_back({model, l.at({x, l.height, z}), float(std::atan2(dir.x, dir.y)), 1.0f, pickPaint(r, model)});
        });
    });
}

void lotTrees(std::vector<Plant>& plants, const town::Plan& plan, grid::CellCoord cell) {
    const auto origin = grid::cellOrigin(cell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            eachLot(plan, {cell.x + dx, cell.z + dz}, [&](const Lot& l) {
                std::erase_if(plants, [&](const Plant& p) {
                    const glm::vec2 at = l.local(origin + glm::dvec2(p.pos.x, p.pos.z));
                    return std::abs(at.x) <= l.half.x + 0.65f && at.y >= -l.half.y - 0.65f && at.y <= l.apron + 0.65f;
                });
            }, false, dx == 0 && dz == 0);
    eachLot(plan, cell, [&](const Lot& l) {
        if (l.plot.parking == town::ParkingUse::Garage) return;
        for (float side : {-1.0f, 1.0f})
            plants.push_back({Model::LiveOakA, l.at({side * (l.half.x - 0.8f), l.height, -0.5f}),
                0.5f * side, 0.46f, {0.88f, 0.93f, 0.84f}});
    });
}

}                  
