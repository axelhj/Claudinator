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

// A carriageway's uv (asphalt.glsl): x = metres across from the centre, or from the median's
// edge on a highway; y = metres along the road. Junction pieces have x >= kJunctionUv (no lane
// wear there).
const Surface kAsphalt{Material::Asphalt};
constexpr float kJunctionUv = 1000.0f;
const Surface kWalk{Material::Paving};  // tops only: uv x = metres from the kerb (paving.glsl)
const Surface kKerb{Material::Kerb};
const Surface kRoadEdge{Material::Concrete, {0.86f, 0.84f, 0.8f}};  // a carriageway's bare edge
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
    Surface asphalt = kAsphalt;        // the road being built: its own tone (addPolyline)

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

// The bulb's asphalt is a 16-gon: the radius its chords keep to.
inline double bulbInscribed(const town::Road& r) { return bulbRadius(r) * std::cos(kPi / 16.0); }

// The sidewalk ring round a cul-de-sac bulb: n pieces of `step` radians from angle a0 round the
// back, starting and ending where its middle line meets the straight sidewalks' middle lines.
// Each piece is a straight strip along the chord of its middle line, sw / 2 out and sw / 2 +
// grow in, so its inner edge keeps inside the asphalt's chords.
struct BulbRing {
    double a0, step, grow;
    int n;
    // The ring's end edge at piece boundary k (0 or n): inner and outer points.
    std::pair<glm::dvec2, glm::dvec2> edge(const town::Road& r, int k) const {
        const double a = a0 + step * k, mid = bulbRadius(r) + r.sidewalk * 0.5, c = std::cos(step * 0.5);
        const glm::dvec2 u(std::cos(a), std::sin(a)), e = r.pts.back();
        return {e + u * (mid - (r.sidewalk * 0.5 + grow) / c), e + u * (mid + r.sidewalk * 0.5 / c)};
    }
};
inline BulbRing bulbRing(const town::Road& r) {
    const glm::dvec2 in = glm::normalize(r.pts[r.pts.size() - 2] - r.pts.back());
    const double phi = std::asin(std::min((r.width * 0.5 + r.sidewalk * 0.5) / (bulbRadius(r) + r.sidewalk * 0.5), 1.0));
    const double sweep = 2.0 * kPi - 2.0 * phi;
    const int n = std::max(2, int(std::ceil(sweep / (2.0 * kPi / 16.0))));
    const double step = sweep / n, c = std::cos(step * 0.5), mid = bulbRadius(r) + r.sidewalk * 0.5;
    const double grow = std::max(0.0, (mid - r.sidewalk * 0.5 / c - bulbInscribed(r)) * c) + 0.02;
    return {std::atan2(in.y, in.x) + phi, step, grow, n};
}

// Roads near the cell (for cutting sidewalks where another road meets this one).
struct Near {
    std::vector<const town::Road*> roads;
    const town::RoadNet* net = nullptr;  // for the viaducts

    const town::Viaduct* deckOf(const town::Road* r) const {
        for (const town::Viaduct& v : net->viaducts)
            if (&net->roads[v.road] == r) return &v;
        return nullptr;
    }
    // Another road passes through p (a junction there).
    bool meets(glm::dvec2 p, const town::Road* self) const {
        for (const town::Road* o : roads)
            for (std::size_t k = 1; o != self && k < o->pts.size(); ++k)
                if (town::segmentDistance(p, o->pts[k - 1], o->pts[k]) < 0.01) return true;
        return false;
    }
    // Over p, road r is up on its viaduct.
    bool raisedAt(const town::Road* r, glm::dvec2 p) const {
        const town::Viaduct* v = deckOf(r);
        return v && v->over(town::arcLength(*r, p));
    }
    // True if p is on another road's carriageway (plus `margin`) or in a cul-de-sac bulb (plus
    // `bulbMargin`, by default the same). Roads apart (one up on a viaduct) don't block.
    // `flat`: a road ending at one of self's vertices (a junction) ends flat there, not in a
    // round cap, so it blocks only ahead of its end and on its own side of self: the sidewalk
    // across a T-junction's mouth (also one met at a shallow angle) and the outside of a bend
    // between two roads stay whole.
    bool blocked(glm::dvec2 p, const town::Road* self, double margin, double bulbMargin = -1.0,
                 bool flat = false) const {
        if (bulbMargin < 0.0) bulbMargin = margin;
        if (self && raisedAt(self, p)) return false;
        for (const town::Road* r : roads) {
            if (r->deadEnd && glm::length(p - r->pts.back()) < bulbRadius(*r) + bulbMargin) return true;
            if (r == self) continue;
            const std::size_t n = r->pts.size();
            for (std::size_t k = 1; k < n; ++k) {
                if (town::segmentDistance(p, r->pts[k - 1], r->pts[k]) >= r->width * 0.5 + margin) continue;
                // Its end segment, or one starting within 4 m of the end (ends can be stubs).
                const bool front = k == 1 || glm::length(r->pts[k - 1] - r->pts[0]) < 4.0;
                const bool back = k + 1 == n || glm::length(r->pts[k] - r->pts[n - 1]) < 4.0;
                if (flat && self && ((front && apart(p, *self, *r, true)) || (back && apart(p, *self, *r, false))))
                    continue;
                if (raisedAt(r, p)) break;
                return true;
            }
        }
        return false;
    }
    // Road o's front or back end e is self's vertex j, and p lies behind e (beyond o's end) or
    // across self from o (judged by o's first point 4 m or more from e: ends can be stubs).
    static bool apart(glm::dvec2 p, const town::Road& self, const town::Road& o, bool front) {
        const std::size_t m = o.pts.size();
        const glm::dvec2 e = front ? o.pts[0] : o.pts[m - 1];
        glm::dvec2 in = front ? o.pts[1] : o.pts[m - 2];
        for (std::size_t k = 1; k < m && glm::length(in - e) < 4.0; ++k) in = front ? o.pts[k] : o.pts[m - 1 - k];
        const std::size_t n = self.pts.size();
        for (std::size_t j = 0; j < n; ++j) {
            if (glm::length(self.pts[j] - e) >= 1e-6) continue;
            if (glm::dot(p - e, in - e) < 0.0) return true;
            const glm::dvec2 d = self.pts[std::min(j + 1, n - 1)] - self.pts[j > 0 ? j - 1 : 0];
            const auto side = [&](glm::dvec2 q) { return d.x * (q.y - e.y) - d.y * (q.x - e.x); };
            return side(p) * side(in) < 0.0;
        }
        return false;
    }
};

// tan of half the signed turn at r.pts[i] (positive = towards the left); 0 at the ends.
inline double halfTurn(const town::Road& r, std::size_t i) {
    const glm::dvec2 p = r.pts[i];
    std::size_t before = i, after = i;
    while (before > 0 && r.pts[before] == p) --before;
    while (after + 1 < r.pts.size() && r.pts[after] == p) ++after;
    if (r.pts[before] == p || r.pts[after] == p) return 0.0;
    const glm::dvec2 a = glm::normalize(p - r.pts[before]);
    const glm::dvec2 b = glm::normalize(r.pts[after] - p);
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
        return !near.blocked(p + a * t + b * (s * (hw + sw * 0.5)), &r, sw + 0.8, sw * 0.5 + 0.3, true);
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
// Pieces joining a dead end's straight sidewalks, where they were cut, to its bulb's ring.
void bulbJoins(Ctx& c, const Near& near, const town::Road& r);

}  // namespace gen::roadparts
