// Neighbourhood streets: downtown's irregular grid and the grown streets of the others.
#include "roads.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kStep = 16.0;  // m per grown street segment
constexpr double kJoin = 22.0;  // m: a growing street this close to another one joins it
constexpr double kRingInside = 40.0;  // m: downtown grid nodes stay this far inside the ring

struct Style {
    double width, sidewalk;
    double spacing0, spacing1;  // m between branch points along a street
    double length0, length1;    // m, a branch's longest run
    double drift;               // radians the turn may change per step
    float both;                 // chance a branch point sends a street to both sides
    float sub;                  // chance a branch gets branches of its own
};
Style styleOf(grid::Zone z) {
    switch (z) {
        case grid::Zone::Office: return {12.0, 3.0, 110.0, 170.0, 80.0, 220.0, 0.04, 0.3f, 0.2f};
        case grid::Zone::Industrial: return {12.0, 1.5, 150.0, 230.0, 120.0, 320.0, 0.012, 0.4f, 0.15f};
        default: return {9.0, 2.0, 60.0, 115.0, 90.0, 300.0, 0.08, 0.55f, 0.5f};
    }
}

struct Ctx {
    const terrain::Island& island;
    const std::vector<Neighbourhood>& hoods;
    int hood;
    Rng r;
    std::vector<Road> streets;

    bool ok(glm::dvec2 p) const {
        const Region g = regionAt(island, hoods, p);
        if (g.hood != hood || g.green) return false;
        if (hood != 0) return true;
        // Downtown's grid: off the plaza and inside the ring road (plots line its outside).
        const double r = glm::length(p - grid::kTownCentre);
        const double deg = std::clamp(ringDegrees(island, p), kRingArc0, kRingArc1);
        return r >= kPlazaClear && r < ringRadius(island, hoods, deg) - kRingInside;
    }
};

// Where p-q crosses a-b: t along p-q and s along a-b, both in [0, 1].
std::optional<glm::dvec2> intersect(glm::dvec2 p, glm::dvec2 q, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 r = q - p, s = b - a;
    const double den = r.x * s.y - r.y * s.x;
    if (std::abs(den) < 1e-9) return std::nullopt;
    const glm::dvec2 ap = a - p;
    const double t = (ap.x * s.y - ap.y * s.x) / den, u = (ap.x * r.y - ap.y * r.x) / den;
    if (t < 0.0 || t > 1.0 || u < 0.0 || u > 1.0) return std::nullopt;
    return glm::dvec2(t, u);
}

struct Hit {
    std::size_t road, seg;
    glm::dvec2 at;
};

// The first street crossed by p-q (skipping crossings right at p when `fresh`).
std::optional<Hit> crossing(const std::vector<Road>& rs, glm::dvec2 p, glm::dvec2 q, bool fresh) {
    std::optional<Hit> best;
    double bestT = 2.0;
    for (std::size_t i = 0; i < rs.size(); ++i)
        for (std::size_t k = 1; k < rs[i].pts.size(); ++k) {
            const auto x = intersect(p, q, rs[i].pts[k - 1], rs[i].pts[k]);
            if (!x || (fresh && x->x < 1e-3) || x->x >= bestT) continue;
            bestT = x->x;
            best = Hit{i, k - 1, p + (q - p) * x->x};
        }
    return best;
}

// Makes `at` (on segment seg of the road) a vertex of it; returns the exact vertex.
glm::dvec2 insertPoint(Road& road, std::size_t seg, glm::dvec2 at) {
    for (const std::size_t k : {seg, seg + 1})
        if (glm::length(road.pts[k] - at) < 2.0) return road.pts[k];
    road.pts.insert(road.pts.begin() + std::ptrdiff_t(seg + 1), at);
    return at;
}

// Grows a street from `start` (a vertex of an existing street, or the centre) along `heading`.
Road grow(Ctx& c, glm::dvec2 start, double heading, double maxLen, const Style& st,
          RoadKind kind, double drift) {
    Road road{kind, st.width, st.sidewalk, c.hood, false, {start}};
    glm::dvec2 p = start;
    double len = 0.0, turn = 0.0;
    bool joined = false;
    while (len < maxLen && !joined) {
        turn = std::clamp(turn * 0.8 + c.r.uniform(-1.0f, 1.0f) * drift, -2.0 * drift, 2.0 * drift);
        heading += turn;
        const glm::dvec2 q = p + kStep * glm::dvec2(std::cos(heading), std::sin(heading));
        if (const auto hit = crossing(c.streets, p, q, len == 0.0)) {
            road.pts.push_back(insertPoint(c.streets[hit->road], hit->seg, hit->at));
            joined = true;
            break;
        }
        if (!c.ok(q)) break;
        road.pts.push_back(q);
        p = q, len += kStep;
        if (len < 2.0 * kStep) continue;
        // Close to another street: run on to it and join.
        std::optional<Hit> near;
        double nearD = kJoin;
        for (std::size_t i = 0; i < c.streets.size(); ++i)
            for (std::size_t k = 1; k < c.streets[i].pts.size(); ++k) {
                const glm::dvec2 a = c.streets[i].pts[k - 1], b = c.streets[i].pts[k];
                const glm::dvec2 x = closestOnSegment(p, a, b);
                if (glm::length(x - p) < nearD) nearD = glm::length(x - p), near = Hit{i, k - 1, x};
            }
        if (near && !crossing(c.streets, p, near->at + (near->at - p) * 1e-6, false)) {
            road.pts.push_back(insertPoint(c.streets[near->road], near->seg, near->at));
            joined = true;
        }
    }
    road.deadEnd = !joined;
    if (len + (joined ? kStep : 0.0) < 40.0) road.pts.clear();
    return road;
}

// Branches off street i, every spacing metres, to one side or both.
void branchOff(Ctx& c, std::size_t i, int gen, const Style& st) {
    const std::vector<glm::dvec2> pts = c.streets[i].pts;  // a copy: streets grows below
    double arc = 0.0, next = c.r.uniform(0.4f, 0.9f) * st.spacing0;
    for (std::size_t k = 1; k + 1 < pts.size(); ++k) {
        arc += glm::length(pts[k] - pts[k - 1]);
        if (arc < next) continue;
        next = arc + c.r.uniform(float(st.spacing0), float(st.spacing1));
        const glm::dvec2 d = pts[k + 1] - pts[k - 1];
        const double heading = std::atan2(d.y, d.x);
        const bool both = c.r.chance(st.both);
        const double first = c.r.chance(0.5f) ? 1.0 : -1.0;
        for (const double s : {first, -first}) {
            if (s != first && !both) break;
            const double h = heading + s * (kPi * 0.5 + c.r.uniform(-0.4f, 0.4f));
            const double len = c.r.uniform(float(st.length0), float(st.length1)) * (gen ? 0.6 : 1.0);
            Road b = grow(c, pts[k], h, len, st, RoadKind::Street, st.drift);
            if (b.pts.empty()) continue;
            c.streets.push_back(std::move(b));
            if (gen == 0 && c.r.chance(st.sub)) branchOff(c, c.streets.size() - 1, gen + 1, st);
        }
    }
}

// Offsets of grid lines: a block centred on 0, then random pitches out to ±extent.
std::vector<double> gridLines(Rng& r, double extent) {
    const double h = r.uniform(80.0f, 120.0f) * 0.5;
    std::vector<double> o{-h, h};
    while (o.front() > -extent) o.insert(o.begin(), o.front() - r.uniform(75.0f, 130.0f));
    while (o.back() < extent) o.push_back(o.back() + r.uniform(75.0f, 130.0f));
    return o;
}

// Downtown: a grid whose rows and columns are unevenly spaced, nodes jittered by a few metres.
std::vector<Road> downtownGrid(Ctx& c) {
    const Neighbourhood& h = c.hoods[std::size_t(c.hood)];
    const std::vector<double> us = gridLines(c.r, h.reach * 1.3), vs = gridLines(c.r, h.reach * 1.3);
    const int nu = int(us.size()), nv = int(vs.size());
    std::vector<glm::dvec2> pos(std::size_t(nu * nv));
    std::vector<int> comp(pos.size(), -2);  // -2 dead, -1 alive and unvisited
    const auto at = [&](int i, int j) { return std::size_t(j * nu + i); };
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            Rng jr(rng::hash(c.island.seed(), 0x5D07, i, j));
            pos[at(i, j)] = h.centre + h.u() * us[std::size_t(i)] + h.v() * vs[std::size_t(j)] +
                            glm::dvec2(jr.uniform(-2.5f, 2.5f), jr.uniform(-2.5f, 2.5f));
            if (c.ok(pos[at(i, j)])) comp[at(i, j)] = -1;
        }
    const auto link = [&](int i, int j, bool alongU) {
        const int i2 = alongU ? i + 1 : i, j2 = alongU ? j : j + 1;
        if (i2 >= nu || j2 >= nv || comp[at(i, j)] == -2 || comp[at(i2, j2)] == -2) return false;
        return c.ok((pos[at(i, j)] + pos[at(i2, j2)]) * 0.5);
    };
    // Largest connected piece only.
    int best = -1;
    std::size_t bestSize = 0;
    for (std::size_t s = 0; s < pos.size(); ++s) {
        if (comp[s] != -1) continue;
        std::vector<std::size_t> todo{s};
        comp[s] = int(s);
        std::size_t size = 0;
        while (!todo.empty()) {
            const std::size_t k = todo.back();
            todo.pop_back();
            ++size;
            const int i = int(k) % nu, j = int(k) / nu;
            const auto visit = [&](bool linked, int ni, int nj) {
                if (linked && comp[at(ni, nj)] == -1) comp[at(ni, nj)] = int(s), todo.push_back(at(ni, nj));
            };
            visit(link(i, j, true), i + 1, j);
            visit(link(i, j, false), i, j + 1);
            visit(i > 0 && link(i - 1, j, true), i - 1, j);
            visit(j > 0 && link(i, j - 1, false), i, j - 1);
        }
        if (size > bestSize) bestSize = size, best = int(s);
    }
    std::vector<Road> out;
    if (bestSize < 2) return out;
    // Runs of linked nodes become polylines: rows (along u) rank above columns.
    for (const bool alongU : {true, false})
        for (int a = 0; a < (alongU ? nv : nu); ++a) {
            Road road{alongU ? RoadKind::Collector : RoadKind::Street, 14.0, 3.0, c.hood, false, {}};
            for (int b = 0; b < (alongU ? nu : nv); ++b) {
                const int i = alongU ? b : a, j = alongU ? a : b;
                const bool live = comp[at(i, j)] == best && link(i, j, alongU);
                if (live && road.pts.empty()) road.pts.push_back(pos[at(i, j)]);
                if (live) road.pts.push_back(pos[at(alongU ? i + 1 : i, alongU ? j : j + 1)]);
                if (!live && road.pts.size() >= 2) out.push_back(road);
                if (!live) road.pts.clear();
            }
            if (road.pts.size() >= 2) out.push_back(road);
        }
    return out;
}

}  // namespace

std::vector<Road> buildStreets(const terrain::Island& island,
                               const std::vector<Neighbourhood>& hoods, int hood) {
    Ctx c{island, hoods, hood, Rng(rng::hash(island.seed(), 0x57EE7, hood)), {}};
    const Neighbourhood& h = hoods[std::size_t(hood)];
    if (hood == 0) return downtownGrid(c);
    const Style st = styleOf(h.zone);
    // The collector: both ways from the centre along the frame's u, then stitched.
    const double heading = h.angle + c.r.uniform(-0.2f, 0.2f);
    Road a = grow(c, h.centre, heading, h.reach * 1.6, st, RoadKind::Collector, st.drift * 0.6);
    if (!a.pts.empty()) c.streets.push_back(a);
    Road b = grow(c, h.centre, heading + kPi, h.reach * 1.6, st, RoadKind::Collector, st.drift * 0.6);
    if (!b.pts.empty()) {
        if (c.streets.empty()) c.streets.push_back(b);
        else c.streets[0].pts.insert(c.streets[0].pts.begin(), b.pts.rbegin(), b.pts.rend() - 1);
    }
    if (c.streets.empty()) return {};
    c.streets[0].deadEnd = false;
    branchOff(c, 0, 0, st);
    return std::move(c.streets);
}

}  // namespace town
