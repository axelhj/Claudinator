// Internal parts shared by the road mesh files (road_mesh.cpp, road_corner.cpp): the per-cell
// context, nearby roads, surfaces and heights. Not for use outside src/gen/road_*.cpp.
#pragma once

#include "gen/city_ground.hpp"
#include "gen/road_mesh.hpp"
#include "mesh.hpp"

#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace gen::roadparts {

using town::RoadKind;

constexpr double kPi = 3.14159265358979323846;
constexpr float kSkirtDepth = 1.2f;
constexpr double kLineWidth = 0.14, kMarkLift = 0.03;

const Surface kAsphalt{Material::Asphalt};
const Surface kWalk{Material::Concrete, {0.86f, 0.84f, 0.8f}};
const Surface kKerb{Material::Concrete, {1.0f, 1.0f, 0.97f}};
const Surface kYellow{Material::TrimPaint, {0.8f, 0.55f, 0.08f}};
const Surface kWhite{Material::TrimPaint, {0.85f, 0.85f, 0.85f}};
// A road's outer edge slopes down to the ground in a bank this wide, of the terrain's own
// material (uv.x = slope 0, uv.y = paved): roads stand on the highest ground within 4 m
// (roadHeight), so on a slope a vertical edge showed as a wall up to half a metre high.
const Surface kBankSurface{Material::Ground};
constexpr double kBank = 1.6;

struct Ctx {
    const terrain::Island& island;
    grid::CellCoord cell;
    glm::dvec2 origin;  // cell's minimum corner
    int lod;
    MeshBuilder m;
    std::function<bool(glm::dvec2)> hideLine = nullptr;  // where painted lines stop (junctions)
    const CityGround* city = nullptr;  // downtown paving, for the banks

    glm::vec3 local(glm::dvec2 p, double y) const {
        return {float(p.x - origin.x), float(y), float(p.y - origin.y)};
    }
    bool owns(glm::dvec2 p) const { return grid::cellAt(p.x, p.y) == cell; }
    // Lift against coarse terrain: 16 / 32 m triangles can bulge above the true ground.
    double lodLift() const { return lod == 0 ? 0.0 : lod == 1 ? 0.25 : 0.9; }
    double step() const { return kRoadPiece * double(1 << lod); }

    // Quad a-b-c-d (a convex loop) turned to face `facing`.
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta, glm::vec2 tb,
              glm::vec2 tc, glm::vec2 td, glm::vec3 facing) {
        if (glm::dot(glm::cross(b - a, c - a), facing) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
        else m.quad(a, d, c, b, ta, td, tc, tb);
    }
};

inline double liftOf(RoadKind k) {
    switch (k) {
        case RoadKind::Highway: return 0.075;
        case RoadKind::Ring: return 0.06;
        case RoadKind::Arterial: return 0.045;
        case RoadKind::Collector: return 0.03;
        default: return 0.015;
    }
}

inline double bulbRadius(const town::Road& r) { return r.width * 0.5 + 3.5; }

// Roads near the cell (for cutting sidewalks where another road meets this one).
struct Near {
    std::vector<const town::Road*> roads;
    const town::RoadNet* net = nullptr;  // for the viaducts

    const town::Viaduct* deckOf(const town::Road* r) const {
        for (const town::Viaduct& v : net->viaducts)
            if (&net->roads[v.road] == r) return &v;
        return nullptr;
    }
    // Over p, road r is up on its viaduct.
    bool raisedAt(const town::Road* r, glm::dvec2 p) const {
        const town::Viaduct* v = deckOf(r);
        return v && v->over(town::arcLength(*r, p));
    }
    // True if p is on another road's carriageway (plus `margin`) or in a cul-de-sac bulb (plus
    // `bulbMargin`, by default the same). Roads apart (one up on a viaduct) don't block.
    bool blocked(glm::dvec2 p, const town::Road* self, double margin, double bulbMargin = -1.0) const {
        if (bulbMargin < 0.0) bulbMargin = margin;
        if (self && raisedAt(self, p)) return false;
        for (const town::Road* r : roads) {
            if (r->deadEnd && glm::length(p - r->pts.back()) < bulbRadius(*r) + bulbMargin) return true;
            if (r == self) continue;
            for (std::size_t k = 1; k < r->pts.size(); ++k)
                if (town::segmentDistance(p, r->pts[k - 1], r->pts[k]) < r->width * 0.5 + margin) {
                    if (raisedAt(r, p)) break;
                    return true;
                }
        }
        return false;
    }
};

// tan of half the signed turn at r.pts[i] (positive = towards the left); 0 at the ends.
inline double halfTurn(const town::Road& r, std::size_t i) {
    if (i == 0 || i + 1 >= r.pts.size()) return 0.0;
    const glm::dvec2 a = glm::normalize(r.pts[i] - r.pts[i - 1]);
    const glm::dvec2 b = glm::normalize(r.pts[i + 1] - r.pts[i]);
    const double turn = std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
    return std::clamp(std::tan(turn * 0.5), -1.0, 1.0);  // sharper than 90°: mitre capped
}

// Runs [t0, t1] of segment i's sidewalk on side s (+1 left, -1 right of pts[i] -> pts[i + 1]),
// in 1 m steps, cut where other roads' carriageways come within a sidewalk width (+0.8 m), so
// junction corners (road_corner.cpp) have room for their rounded kerb.
inline std::vector<std::pair<double, double>> sidewalkRuns(const Near& near, const town::Road& r,
                                                           std::size_t i, double s) {
    const glm::dvec2 p = r.pts[i], q = r.pts[i + 1];
    const double hw = r.width * 0.5, sw = r.sidewalk, len = glm::length(q - p);
    const glm::dvec2 a = (q - p) / len, b(-a.y, a.x);
    const auto free = [&](double t) {
        // The bulb's own sidewalk ring meets the straight one half a sidewalk out.
        return !near.blocked(p + a * t + b * (s * (hw + sw * 0.5)), &r, sw + 0.8, sw * 0.5 + 0.3);
    };
    std::vector<std::pair<double, double>> out;
    const int n = int(std::ceil(len));
    int k = 0;
    while (k < n) {
        if (!free(k + 0.5)) {
            ++k;
            continue;
        }
        int e = k;
        while (e < n && free(e + 0.5)) ++e;
        out.push_back({double(k), std::min(double(e), len)});
        k = e;
    }
    return out;
}

// Rounded sidewalk corners between neighbouring roads at shared junction vertices the cell
// owns (road_corner.cpp).
void addCorners(Ctx& c, const Near& near);

}  // namespace gen::roadparts
