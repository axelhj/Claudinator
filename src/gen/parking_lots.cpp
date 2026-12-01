#include "gen/parking_lots.hpp"

#include "gen/parking.hpp"
#include "mesh.hpp"
#include "parking_sites.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr Surface kPaving{Material::Asphalt, {0.72f, 0.73f, 0.73f}};
constexpr Surface kLine{Material::TrimPaint, {0.93f, 0.9f, 0.78f}};
constexpr Surface kIsland{Material::Concrete, {0.74f, 0.7f, 0.62f}};
constexpr float kEntrance = 3.2f, kBay = 2.7f;

struct Lot {
    const town::Plot& plot;
    glm::dvec2 origin;
    glm::vec2 half;
    float height, low, apron, entryHeight, lip = 0.0f;

    Lot(const town::Plot& p, const town::Plan& plan, grid::CellCoord cell, bool matchRoad)
        : plot(p), origin(grid::cellOrigin(cell)), half(town::parkingHalf(p)), apron(float(p.size.y * 0.5 + 2.05)) {
        const auto [bottom, top] = town::parkingHeights(plan.island(), p);
        height = float(top) + 0.055f;
        low = float(bottom) - 0.15f;
        entryHeight = float(plan.island().ground(p.centre + p.front * double(apron))) + 0.045f;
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
                entryHeight = float(road.grade.empty() ? town::roadHeight(plan.island(), contact)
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

    void entrance() const {
        const auto ramp = [&](float z0, float h0, float z1, float h1) {
            const auto a = lot.at({-kEntrance, h0, z0}), b = lot.at({kEntrance, h0, z0});
            const auto c = lot.at({kEntrance, h1, z1}), d = lot.at({-kEntrance, h1, z1});
            if (mesh) {
                mesh->surface = kPaving;
                mesh->quad(a, d, c, b, {-kEntrance, z0}, {-kEntrance, z1}, {kEntrance, z1}, {kEntrance, z0});
            }
            if (collision) collision->triangles.insert(collision->triangles.end(), {a, d, c, a, c, b});
        };
        if (lot.lip > 0) {
            const float lipHeight = lot.entryHeight + 0.17f;
            ramp(lot.half.y - 0.06f, lot.height, lot.lip, lipHeight);
            ramp(lot.lip, lipHeight, lot.apron, lot.entryHeight);
        } else ramp(lot.half.y - 0.06f, lot.height, lot.apron, lot.entryHeight);
    }
};

template <class Fn>
void eachLot(const town::Plan& plan, grid::CellCoord cell, Fn&& f, bool matchRoad = false) {
    const auto plots = plan.plotsAt(cell);
    for (const auto& ref : plots.plots)
        if (ref.plot->parking != town::ParkingUse::None) f(Lot(*ref.plot, plan, cell, matchRoad));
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

}  // namespace

void addParkingLots(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    MeshBuilder mesh(out);
    eachLot(plan, cell, [&](const Lot& l) { surface({l, &mesh, nullptr}, lod); }, true);
}

void parkingColliders(CellColliders& out, const town::Plan& plan) {
    eachLot(plan, out.cell, [&](const Lot& l) { surface({l, nullptr, &out}, 0); }, true);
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
            });
    eachLot(plan, cell, [&](const Lot& l) {
        Rng r(rng::hash(l.plot.seed, 0x5E71));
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
            });
    eachLot(plan, cell, [&](const Lot& l) {
        for (float side : {-1.0f, 1.0f})
            plants.push_back({Model::LiveOakA, l.at({side * (l.half.x - 0.8f), l.height, -0.5f}),
                0.5f * side, 0.46f, {0.88f, 0.93f, 0.84f}});
    });
}

}  // namespace gen
