#include "gen/railway.hpp"

#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {

using town::kRailFloor;
using town::kRailHalf;
using town::kRailTrack;

const Surface kBank{Material::Ground};
const Surface kFormation{Material::Rock, {0.5f, 0.47f, 0.42f}};
const Surface kBallast{Material::Rock, {0.6f, 0.57f, 0.52f}};
const Surface kSleeper{Material::Concrete, {0.72f, 0.71f, 0.68f}};
const Surface kRail{Material::Aluminum, {0.42f, 0.4f, 0.38f}};
const Surface kDeck{Material::Concrete, {0.8f, 0.79f, 0.76f}};
const Surface kPier{Material::Concrete, {0.74f, 0.73f, 0.7f}};
const Surface kMast{Material::Aluminum, {0.55f, 0.57f, 0.58f}};
const Surface kWire{Material::Rubber, {0.15f, 0.15f, 0.15f}};
const Surface kDark{Material::Rubber, {0.02f, 0.02f, 0.02f}};

constexpr float kBallastTop = 0.1f;    // m under the sleepers' top
constexpr float kRailTop = 0.16f;      // m over it
constexpr float kRailGauge = 1.435f;
constexpr float kDeckDepth = 2.2f;
constexpr float kWireHeight = 5.6f;
constexpr int kMastEvery = 3;          // points (60 m)

struct Ctx {
    const town::Plan& plan;
    const town::Railway& rail;
    glm::dvec2 origin;
    MeshBuilder& m;
    int lod;
    bool collide;  // only what is walked on, for the colliders
    // The point i's left normal, mitred: across the chord through its neighbours.
    glm::dvec2 normal(std::size_t i) const {
        const std::size_t n = rail.pts.size();
        const glm::dvec2 d = glm::normalize(rail.pts[rail.next(i)] - rail.pts[(i + n - 1) % n]);
        return {-d.y, d.x};
    }
    // Cell-local: `off` to the left of point i, `up` over its sleepers' top.
    glm::vec3 at(std::size_t i, double off, double up) const {
        const glm::dvec2 p = rail.pts[i] + normal(i) * off - origin;
        return {float(p.x), float(double(rail.height[i]) + up), float(p.y)};
    }
    double groundAt(std::size_t i, double off) const { return plan.island().ground(rail.pts[i] + normal(i) * off); }
};

// A quad facing `out` (any winding), uv from the positions; on the ground material (a bank)
// uv.x is its steepness, as the terrain's (grass, rock when steep).
void face(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out) {
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::dot(n, out) < 0.0f) std::swap(b, d), n = -n;
    const bool flat = std::abs(out.y) > 0.7f, ground = m.surface.material == Material::Ground;
    const float steep = glm::length(n) > 1e-9f ? 1.0f - glm::normalize(n).y : 0.0f;
    const auto uv = [&](glm::vec3 p) {
        return ground ? glm::vec2(steep, 0.0f) : flat ? glm::vec2(p.x, p.z) : glm::vec2(p.x + p.z, p.y);
    };
    m.quad(a, b, c, d, uv(a), uv(b), uv(c), uv(d));
}

// A strip between points i and j from (off0, up0) to (off1, up1) across, facing `out` (in the
// point's frame: x left, y up).
void strip(const Ctx& c, std::size_t i, std::size_t j, glm::dvec2 p0, glm::dvec2 p1, glm::dvec2 out) {
    const glm::dvec2 n = c.normal(i);
    const glm::vec3 o(float(n.x * out.x), float(out.y), float(n.y * out.x));
    face(c.m, c.at(i, p0.x, p0.y), c.at(j, p0.x, p0.y), c.at(j, p1.x, p1.y), c.at(i, p1.x, p1.y), o);
}

// A box in segment i's frame (x left, y up, z along from point i), its centre's height over
// the sleepers' top there.
void boxAt(const Ctx& c, std::size_t i, glm::vec3 centre, glm::vec3 half, unsigned faces = kAllFaces) {
    const std::size_t first = c.m.size();
    c.m.box(centre, half, faces);
    const glm::dvec2 d = glm::normalize(c.rail.pts[c.rail.next(i)] - c.rail.pts[i]), n(-d.y, d.x);
    const glm::dvec2 o = c.rail.pts[i] - c.origin;
    std::vector<Vertex>& v = c.m.vertices();
    for (std::size_t k = first; k < v.size(); ++k) {  // x -> n, z -> d: a mirror (n = d turned left), so flip the winding
        const glm::vec3 p = v[k].pos, q = v[k].normal;
        const glm::dvec2 w = o + n * double(p.x) + d * double(p.z);
        v[k].pos = {float(w.x), p.y + c.rail.height[i], float(w.y)};
        const glm::dvec2 wn = n * double(q.x) + d * double(q.z);
        v[k].normal = {float(wn.x), q.y, float(wn.y)};
    }
    for (std::size_t k = first; k + 2 < v.size(); k += 3) std::swap(v[k + 1], v[k + 2]);
}

void segment(const Ctx& c, std::size_t i) {
    const town::Railway& r = c.rail;
    const std::size_t j = r.next(i);
    const float floor = -float(kRailFloor);
    const bool bridge = r.bridge[i] != 0;
    // The formation: a bank's top down to the ground, or a bridge's deck.
    c.m.surface = bridge ? kDeck : kFormation;
    strip(c, i, j, {-kRailHalf, floor}, {kRailHalf, floor}, {0.0, 1.0});
    if (!bridge) {
        c.m.surface = kBank;
        for (const double side : {-1.0, 1.0}) {
            double dropI = 0.0, dropJ = 0.0;
            const auto foot = [&](std::size_t k, double& drop) {
                drop = std::max(0.0, double(r.height[k]) + floor - c.groundAt(k, side * kRailHalf));
                const double off = side * (kRailHalf + 1.5 * drop + 0.4);
                return glm::dvec2(off, c.groundAt(k, off) - 0.3 - double(r.height[k]));
            };
            const glm::dvec2 fi = foot(i, dropI), fj = foot(j, dropJ);
            if (dropI < 0.05 && dropJ < 0.05) continue;  // in a cutting
            const glm::dvec2 ni = c.normal(i), nj = c.normal(j);
            const glm::vec3 o(float(ni.x * side), 0.6f, float(ni.y * side));
            const glm::vec3 a = c.at(i, side * kRailHalf, floor), b = c.at(j, side * kRailHalf, floor);
            const glm::dvec2 pi = r.pts[i] + ni * fi.x - c.origin, pj = r.pts[j] + nj * fj.x - c.origin;
            face(c.m, a, b, {float(pj.x), float(double(r.height[j]) + fj.y), float(pj.y)}, {float(pi.x), float(double(r.height[i]) + fi.y), float(pi.y)}, o);
        }
    } else if (!c.collide) {
        c.m.surface = kDeck;  // the girder's sides and soffit, the parapets
        for (const double side : {-1.0, 1.0}) {
            strip(c, i, j, {side * kRailHalf, floor}, {side * kRailHalf * 0.8, floor - kDeckDepth}, {side, 0.0});
            strip(c, i, j, {side * kRailHalf, floor}, {side * kRailHalf, floor + 1.0}, {side, 0.0});
            strip(c, i, j, {side * (kRailHalf - 0.25), floor}, {side * (kRailHalf - 0.25), floor + 1.0}, {-side, 0.0});
            strip(c, i, j, {side * kRailHalf, floor + 1.0}, {side * (kRailHalf - 0.25), floor + 1.0}, {0.0, 1.0});
        }
        strip(c, i, j, {-kRailHalf * 0.8, floor - kDeckDepth}, {kRailHalf * 0.8, floor - kDeckDepth}, {0.0, -1.0});
    }
    // The ballast under each track.
    c.m.surface = kBallast;
    for (const double t : {-kRailTrack, kRailTrack}) {
        strip(c, i, j, {t - 1.45, -kBallastTop}, {t + 1.45, -kBallastTop}, {0.0, 1.0});
        if (c.collide) continue;
        for (const double side : {-1.0, 1.0}) strip(c, i, j, {t + side * 1.45, -kBallastTop}, {t + side * 2.0, floor}, {side, 0.6});
    }
    if (c.collide || c.lod >= 2) return;
    // Rails (and at LOD 0 the sleepers under them).
    c.m.surface = kRail;
    for (const double t : {-kRailTrack, kRailTrack})
        for (const double side : {-1.0, 1.0}) {
            const double x = t + side * (kRailGauge * 0.5 + 0.035);
            strip(c, i, j, {x - 0.035, kRailTop}, {x + 0.035, kRailTop}, {0.0, 1.0});
            strip(c, i, j, {x - 0.035, 0.0}, {x - 0.035, kRailTop}, {-1.0, 0.0});
            strip(c, i, j, {x + 0.035, 0.0}, {x + 0.035, kRailTop}, {1.0, 0.0});
        }
    if (c.lod == 0) {
        c.m.surface = kSleeper;
        const float len = float(glm::length(r.pts[j] - r.pts[i])), rise = r.height[j] - r.height[i];
        for (const float t : {-float(kRailTrack), float(kRailTrack)})
            for (float z = 0.3f; z < len; z += 0.65f)
                boxAt(c, i, {t, -0.12f + rise * z / len, z}, {1.3f, 0.12f, 0.12f}, kAllFaces & ~kBottom);
    }
    // Overhead line masts (every kMastEvery points) and the contact wires.
    c.m.surface = kWire;
    for (const double t : {-kRailTrack, kRailTrack}) {
        strip(c, i, j, {t - 0.02, kWireHeight}, {t + 0.02, kWireHeight}, {0.0, -1.0});
        strip(c, i, j, {t - 0.02, kWireHeight + 1.1}, {t + 0.02, kWireHeight + 1.1}, {0.0, -1.0});
    }
    if (i % kMastEvery == 0) {
        c.m.surface = kMast;
        for (const float side : {-1.0f, 1.0f}) {
            const float x = side * float(kRailHalf - 0.6);
            boxAt(c, i, {x, (floor + kWireHeight + 1.6f) * 0.5f, 0.0f}, {0.12f, (kWireHeight + 1.6f - floor) * 0.5f, 0.12f});
            boxAt(c, i, {side * float(kRailHalf - 0.6) * 0.5f, kWireHeight + 1.4f, 0.0f}, {float(kRailHalf - 0.6) * 0.5f, 0.06f, 0.06f});
        }
    }
}

// A pier under a bridge's point i (not over a road), down into the ground.
void pier(const Ctx& c, std::size_t i) {
    const town::Railway& r = c.rail;
    const double g = c.groundAt(i, 0.0);
    const float top = -float(kRailFloor) - kDeckDepth, bottom = float(std::min(g, 0.0) - 1.0 - double(r.height[i]));
    if (top - bottom < 1.0f) return;
    c.m.surface = kPier;
    boxAt(c, i, {0.0f, (top + bottom) * 0.5f, 0.0f}, {3.2f, (top - bottom) * 0.5f, 1.1f}, kAllFaces & ~kBottom & ~kTop);
}

// A tunnel's portal at point i, facing the open line on `side` (+1: towards the next point).
void portal(const Ctx& c, std::size_t i, float side) {
    c.m.surface = kDeck;
    const float floor = -float(kRailFloor);
    for (const float x : {-1.0f, 1.0f}) boxAt(c, i, {x * 6.8f, floor + 5.0f, side * 0.8f}, {1.2f, 5.6f, 0.8f});
    boxAt(c, i, {0.0f, floor + 9.5f, side * 0.8f}, {8.0f, 1.2f, 0.8f});
    c.m.surface = kDark;  // the bore, dark, a little in
    boxAt(c, i, {0.0f, floor + 4.2f, -side * 3.0f}, {5.6f, 4.4f, 2.5f});
}

}  // namespace

void addRailway(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool collide) {
    const town::Railway& rail = plan.railway();
    if (rail.empty()) return;
    MeshBuilder m(out);
    const Ctx c{plan, rail, grid::cellOrigin(cell), m, lod, collide};
    const std::size_t n = rail.pts.size();
    for (const std::uint32_t i : rail.segmentsIn(cell)) {
        if (grid::cellAt(rail.pts[i].x, rail.pts[i].y) != cell) continue;  // a piece's cell: its first point's
        const std::size_t j = rail.next(i);
        // A tunnel's mouth: its portal at the last open point (the cutting stops there).
        if (!collide && rail.tunnel[j] && !rail.tunnel[i]) portal(c, i, -1.0f);
        if (!collide && rail.tunnel[i] && !rail.tunnel[j]) portal(c, j, 1.0f);
        if (rail.tunnel[i] || rail.tunnel[j]) continue;
        segment(c, i);
        if (!collide && rail.bridge[i] == 1 && rail.bridge[(i + n - 1) % n] == 1 && i % 2 == 0) pier(c, i);
    }
}

}  // namespace gen
