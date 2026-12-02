// Neighbourhood streets: downtown's irregular grid and the grown streets of the others; a
// neighbourhood with a small centre has a small grid of its own there, its collector grown out
// from the ends of the grid row through the middle. Squares (SquareSite): a centre's middle
// block; elsewhere a spot on the collector near the middle, framed by three new streets (two
// legs and a back street), branches kept out of it and of the civic lot behind.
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
Style styleOf(grid::Zone z, bool village, bool dense) {
    if (village) return {6.5, 1.5, 55.0, 100.0, 70.0, 220.0, 0.1, 0.45f, 0.4f};  // narrow lanes
    if (dense && z == grid::Zone::Residential) return {6.5, 2.0, 45.0, 80.0, 80.0, 240.0, 0.06, 0.6f, 0.45f};
    switch (z) {
        case grid::Zone::Office: return {12.0, 3.0, 110.0, 170.0, 80.0, 220.0, 0.04, 0.3f, 0.2f};
        case grid::Zone::Industrial: return {12.0, 1.5, 150.0, 230.0, 120.0, 320.0, 0.012, 0.4f, 0.15f};
        default: return {9.0, 2.0, 60.0, 115.0, 90.0, 300.0, 0.08, 0.55f, 0.5f};
    }
}

constexpr double kCivicDepth = 30.0, kCivicWidth = 36.0;  // m, the civic lot
constexpr double kLotGap = 0.8;  // m from a street's corridor to a lot

struct Box {  // a turned rectangle
    glm::dvec2 centre, u, half;
    bool contains(glm::dvec2 p, double margin = 0.0) const {
        const glm::dvec2 d = p - centre;
        return std::abs(glm::dot(d, u)) < half.x + margin && std::abs(d.x * u.y - d.y * u.x) < half.y + margin;
    }
};

struct Ctx {
    const terrain::Island& island;
    const std::vector<Neighbourhood>& hoods;
    int hood;
    Rng r;
    std::vector<Road> streets;
    std::vector<Box> keepOut;  // the square and the civic lot: no street grows into them

    bool ok(glm::dvec2 p) const {
        for (const Box& b : keepOut)
            if (b.contains(p, 4.0)) return false;
        const Region g = regionAt(island, hoods, p);
        if (g.hood != hood || g.green) return false;
        if (hood != 0) return true;
        // Downtown's grid: off the plaza and inside the ring road (plots line its outside).
        const double r = glm::length(p - grid::kTownCentre);
        const double deg = std::clamp(ringDegrees(island, p), kRingArc0, kRingArc1);
        return r >= kPlazaClear && r < ringRadius(island, hoods, deg) - kRingInside;
    }
};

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
            const auto x = segmentCross(p, q, rs[i].pts[k - 1], rs[i].pts[k]);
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

// The other towns' streets wind up hills: where the way ahead would climb (or fall) more than
// kStreetGrade, it turns toward the contour on the side it leans to, just that steep.
constexpr double kStreetGrade = 0.07;
double contour(const terrain::Island& island, glm::dvec2 p, double heading) {
    constexpr double e = 6.0;
    const glm::dvec2 g((island.height(p + glm::dvec2(e, 0.0)) - island.height(p - glm::dvec2(e, 0.0))) / (2.0 * e),
                       (island.height(p + glm::dvec2(0.0, e)) - island.height(p - glm::dvec2(0.0, e))) / (2.0 * e));
    const double steep = glm::length(g);
    const glm::dvec2 dir(std::cos(heading), std::sin(heading));
    const double grade = glm::dot(g, dir);
    if (steep <= kStreetGrade || std::abs(grade) <= kStreetGrade) return heading;
    const glm::dvec2 u = g / steep, t(-u.y, u.x);
    const double s = (grade > 0.0 ? 1.0 : -1.0) * kStreetGrade / steep;
    const glm::dvec2 d = t * ((glm::dot(dir, t) >= 0.0 ? 1.0 : -1.0) * std::sqrt(1.0 - s * s)) + u * s;
    return std::atan2(d.y, d.x);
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
        if (c.hoods[std::size_t(c.hood)].town > 0) heading = contour(c.island, p, heading);
        const glm::dvec2 q = p + kStep * glm::dvec2(std::cos(heading), std::sin(heading));
        if (const auto hit = crossing(c.streets, p, q, len == 0.0)) {
            road.pts.push_back(insertPoint(c.streets[hit->road], hit->seg, hit->at));
            joined = true;
            break;
        }
        // Close to another street: run on to it and join (not across a square or civic lot).
        const auto joinNear = [&] {
            std::optional<Hit> near;
            double nearD = kJoin;
            for (std::size_t i = 0; i < c.streets.size(); ++i)
                for (std::size_t k = 1; k < c.streets[i].pts.size(); ++k) {
                    const glm::dvec2 a = c.streets[i].pts[k - 1], b = c.streets[i].pts[k];
                    const glm::dvec2 x = closestOnSegment(p, a, b);
                    if (glm::length(x - p) < nearD) nearD = glm::length(x - p), near = Hit{i, k - 1, x};
                }
            if (!near || crossing(c.streets, p, near->at + (near->at - p) * 1e-6, false)) return false;
            for (double t = 0.0; t <= 1.0; t += 0.1)
                for (const Box& b : c.keepOut)
                    if (b.contains(glm::mix(p, near->at, t))) return false;
            road.pts.push_back(insertPoint(c.streets[near->road], near->seg, near->at));
            return true;
        };
        if (!c.ok(q)) {  // stopped by a square: join the street round it if near
            if (len >= kStep && !c.keepOut.empty()) joined = joinNear();
            break;
        }
        road.pts.push_back(q);
        p = q, len += kStep;
        if (len < 2.0 * kStep) continue;
        joined = joinNear();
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

// A grid's sizes: the middle block, then the pitch of the others (m); its streets' width and
// sidewalk; how far out its lines go.
struct GridStyle {
    float block0, block1, pitch0, pitch1;
    double width, sidewalk, extent;
};

// Offsets of grid lines: a block centred on 0, then random pitches out to ±extent.
std::vector<double> gridLines(Rng& r, const GridStyle& g) {
    const double h = r.uniform(g.block0, g.block1) * 0.5;
    std::vector<double> o{-h, h};
    while (o.front() > -g.extent) o.insert(o.begin(), o.front() - r.uniform(g.pitch0, g.pitch1));
    while (o.back() < g.extent) o.push_back(o.back() + r.uniform(g.pitch0, g.pitch1));
    return o;
}

// A grid whose rows and columns are unevenly spaced, nodes jittered by a few metres; nodes and
// links only where `inside` (and c.ok). Downtown's, or a small centre's.
template <typename Inside>
std::vector<Road> cityGrid(Ctx& c, const GridStyle& g, Inside inside, std::array<glm::dvec2, 4>* middle = nullptr,
                           bool* hasMiddle = nullptr) {
    const Neighbourhood& h = c.hoods[std::size_t(c.hood)];
    const std::vector<double> us = gridLines(c.r, g), vs = gridLines(c.r, g);
    const int nu = int(us.size()), nv = int(vs.size());
    std::vector<glm::dvec2> pos(std::size_t(nu * nv));
    std::vector<int> comp(pos.size(), -2);  // -2 dead, -1 alive and unvisited
    const auto at = [&](int i, int j) { return std::size_t(j * nu + i); };
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            Rng jr(rng::hash(c.island.seed(), 0x5D07 + std::uint64_t(c.hood), i, j));
            pos[at(i, j)] = h.centre + h.u() * us[std::size_t(i)] + h.v() * vs[std::size_t(j)] +
                            glm::dvec2(jr.uniform(-2.5f, 2.5f), jr.uniform(-2.5f, 2.5f));
            if (inside(pos[at(i, j)]) && c.ok(pos[at(i, j)])) comp[at(i, j)] = -1;
        }
    const auto link = [&](int i, int j, bool alongU) {
        const int i2 = alongU ? i + 1 : i, j2 = alongU ? j : j + 1;
        if (i2 >= nu || j2 >= nv || comp[at(i, j)] == -2 || comp[at(i2, j2)] == -2) return false;
        const glm::dvec2 mid = (pos[at(i, j)] + pos[at(i2, j2)]) * 0.5;
        return inside(mid) && c.ok(mid);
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
    if (middle && hasMiddle) {  // the middle block (between the lines either side of 0), if all four sides are streets
        const auto mid = [](const std::vector<double>& o) {
            return int(std::find_if(o.begin(), o.end(), [](double x) { return x > 0.0; }) - o.begin()) - 1;
        };
        const int i = mid(us), j = mid(vs);
        const auto live = [&](int a, int b, bool alongU) { return comp[at(a, b)] == best && link(a, b, alongU); };
        *hasMiddle = live(i, j, true) && live(i, j + 1, true) && live(i, j, false) && live(i + 1, j, false);
        *middle = {pos[at(i, j)], pos[at(i + 1, j)], pos[at(i + 1, j + 1)], pos[at(i, j + 1)]};
    }
    // Runs of linked nodes become polylines: rows (along u) rank above columns.
    for (const bool alongU : {true, false})
        for (int a = 0; a < (alongU ? nv : nu); ++a) {
            Road road{alongU ? RoadKind::Collector : RoadKind::Street, g.width, g.sidewalk, c.hood, false, {}};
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

// The square on the collector (c.streets[0]), as near the middle as there is room (steps of
// 15 m either way, out to 120 m, either side): where the collector runs straight past and the
// square, its three streets and the civic lot behind lie in the neighbourhood, clear of the
// collector. Adds the legs and the back street and keeps branches out of the square and lot.
std::optional<SquareSite> squareOnCollector(Ctx& c, const Style& st) {
    Road& col = c.streets[0];
    const Neighbourhood& h = c.hoods[std::size_t(c.hood)];
    std::vector<double> arc{0.0};
    double centreT = 0.0, best = 1e18;
    for (std::size_t k = 1; k < col.pts.size(); ++k) {
        const glm::dvec2 a = col.pts[k - 1], b = col.pts[k], x = closestOnSegment(h.centre, a, b);
        if (const double d = glm::length(x - h.centre); d < best) best = d, centreT = arc.back() + glm::length(x - a);
        arc.push_back(arc.back() + glm::length(b - a));
    }
    const auto segAt = [&](double t) {
        std::size_t k = 1;
        while (k + 1 < col.pts.size() && arc[k] < t) ++k;
        return k - 1;
    };
    const auto pointAt = [&](double t) {
        const std::size_t k = segAt(t);
        return glm::mix(col.pts[k], col.pts[k + 1], std::clamp((t - arc[k]) / (arc[k + 1] - arc[k]), 0.0, 1.0));
    };
    const double hw = st.width * 0.5 + st.sidewalk;
    const glm::dvec2 size(c.r.uniform(38.0f, 48.0f), c.r.uniform(34.0f, 42.0f));
    const double first = c.r.chance(0.5f) ? 1.0 : -1.0, legs = size.x * 0.5 + kLotGap + hw;
    const double front = hw + kLotGap, back = front + size.y, D = back + kLotGap + hw, far = D + hw + kLotGap + kCivicDepth;
    for (int step = 0; step <= 16; ++step)
        for (const double s : {first, -first}) {
            const double t = centreT + 15.0 * double((step + 1) / 2) * (step % 2 ? 1.0 : -1.0);
            if (t - legs - 10.0 < 0.0 || t + legs + 10.0 > arc.back()) continue;
            const glm::dvec2 mid = pointAt(t), dir = glm::normalize(pointAt(t + 4.0) - pointAt(t - 4.0));
            const glm::dvec2 side = glm::dvec2(-dir.y, dir.x) * s;
            const glm::dvec2 p0 = pointAt(t - legs), p1 = pointAt(t + legs);
            if (glm::length(p0 - (mid - dir * legs)) > 1.5 || glm::length(p1 - (mid + dir * legs)) > 1.5) continue;
            bool room = true;
            for (double y = front; y <= far && room; y += 10.0)
                for (double x = -legs - hw; x <= legs + hw && room; x += 10.0) {
                    const glm::dvec2 q = mid + dir * x + side * y;
                    room = c.ok(q);
                    for (std::size_t k = 1; k < col.pts.size() && room; ++k)
                        room = segmentDistance(q, col.pts[k - 1], col.pts[k]) > hw + 0.5;
                }
            if (!room) continue;
            // p1 first: inserting p0 would shift the later segment.
            const glm::dvec2 a1 = insertPoint(col, segAt(t + legs), p1), a0 = insertPoint(col, segAt(t - legs), p0);
            const glm::dvec2 b0 = mid - dir * legs + side * D, b1 = mid + dir * legs + side * D;
            for (const std::vector<glm::dvec2>& pts : {std::vector{a0, b0}, std::vector{b0, b1}, std::vector{b1, a1}})
                c.streets.push_back({RoadKind::Street, st.width, st.sidewalk, c.hood, false, pts});
            SquareSite site;
            site.hood = c.hood;
            site.centre = mid + side * ((front + back) * 0.5);
            site.front = -side;
            site.size = size;
            site.civic = mid + side * (far - kCivicDepth * 0.5);
            site.civicSize = {kCivicWidth, kCivicDepth};
            c.keepOut.push_back({site.centre, dir, size * 0.5});
            c.keepOut.push_back({site.civic, dir, site.civicSize * 0.5});
            return site;
        }
    return std::nullopt;
}

// A small centre: its grid (short blocks, all inside centreReach), then the collector grown on
// out from both ends of the row nearest the middle, then branches off the collector as
// elsewhere. The collector comes first (the square goes on it), then the grid.
std::vector<Road> centreStreets(Ctx& c, const Style& st, std::optional<SquareSite>& square) {
    const Neighbourhood& h = c.hoods[std::size_t(c.hood)];
    std::array<glm::dvec2, 4> block;
    bool hasBlock = false;
    const std::vector<Road> grid = cityGrid(c, {64.0f, 80.0f, 52.0f, 80.0f, kCentreStreet, 3.0, h.centreReach},
                                            [&](glm::dvec2 p) { return h.inCentre(p); }, &block, &hasBlock);
    if (hasBlock) {  // the middle block is the square; the civic lot across the row behind it
        const double half = kCentreStreet * 0.5 + 3.0 + kLotGap + 1.0;  // corridor, gap, jitter
        const double du = glm::dot((block[1] + block[2] - block[0] - block[3]) * 0.5, h.u());
        const double dv = glm::dot((block[2] + block[3] - block[0] - block[1]) * 0.5, h.v());
        SquareSite s;
        s.hood = c.hood;
        s.centre = (block[0] + block[1] + block[2] + block[3]) * 0.25;
        s.front = h.v();
        s.size = {du - 2.0 * half, dv - 2.0 * half};
        s.civicSize = {std::min(kCivicWidth, s.size.x), kCivicDepth};
        s.civic = s.centre - h.v() * (dv * 0.5 + half + kCivicDepth * 0.5);
        if (s.size.x > 30.0 && s.size.y > 30.0) square = s;
    }
    const Road* middle = nullptr;
    double best = 1e18;
    for (const Road& r : grid) {
        if (r.kind != RoadKind::Collector) continue;
        for (std::size_t k = 1; k < r.pts.size(); ++k)
            if (const double d = segmentDistance(h.centre, r.pts[k - 1], r.pts[k]); d < best) best = d, middle = &r;
    }
    if (!middle) return {};
    c.streets = grid;
    const std::size_t first = c.streets.size();
    for (const bool front : {false, true}) {
        const std::vector<glm::dvec2>& p = middle->pts;
        const glm::dvec2 end = front ? p.front() : p.back(), before = front ? p[1] : p[p.size() - 2];
        const glm::dvec2 d = end - before;
        Road out = grow(c, end, std::atan2(d.y, d.x), h.reach * 1.3, st, RoadKind::Collector, st.drift * 0.6);
        if (out.pts.empty()) continue;
        c.streets.push_back(std::move(out));
    }
    for (std::size_t i = first, n = c.streets.size(); i < n; ++i) branchOff(c, i, 0, st);
    std::rotate(c.streets.begin(), c.streets.begin() + std::ptrdiff_t(first), c.streets.end());
    return std::move(c.streets);
}

}  // namespace

std::vector<Road> buildStreets(const terrain::Island& island, const std::vector<Neighbourhood>& hoods, int hood,
                               std::optional<SquareSite>& square, std::uint64_t layoutSalt) {
    const std::uint64_t seed = layoutSalt == 0 ? island.seed() : layoutSalt;
    Ctx c{island, hoods, hood, Rng(rng::hash(seed, 0x57EE7, hood)), {}, {}};
    const Neighbourhood& h = hoods[std::size_t(hood)];
    if (hood == 0) return cityGrid(c, {80.0f, 120.0f, 75.0f, 130.0f, 14.0, 3.0, h.reach * 1.3}, [](glm::dvec2) { return true; });
    const Style st = layoutSalt != 0 && h.zone == grid::Zone::Office
                   ? Style{12.0, 3.0, 65.0, 110.0, 75.0, 235.0, 0.04, 0.55f, 0.45f}
                   : styleOf(h.zone, h.village, h.dense);
    const bool squared = (h.zone == grid::Zone::Residential || h.zone == grid::Zone::Office) && !h.suburb && !h.village;
    if (h.centreReach > 0.0) return centreStreets(c, st, square);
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
    if (squared) square = squareOnCollector(c, st);
    branchOff(c, 0, 0, st);
    return std::move(c.streets);
}

}  // namespace town
