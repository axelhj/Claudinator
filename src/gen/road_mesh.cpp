#include "gen/road_mesh.hpp"

#include "mesh.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <cmath>
#include <tuple>

namespace gen {
namespace {

using town::RoadKind;

constexpr double kPi = 3.14159265358979323846;
constexpr float kSkirtDepth = 1.2f;
constexpr double kLineWidth = 0.14, kMarkLift = 0.03;

const Surface kAsphalt{Material::Asphalt};
const Surface kWalk{Material::Concrete, {0.86f, 0.84f, 0.8f}};
const Surface kKerb{Material::Concrete, {1.0f, 1.0f, 0.97f}};
const Surface kYellow{Material::TrimPaint, {0.8f, 0.55f, 0.08f}};
const Surface kWhite{Material::TrimPaint, {0.85f, 0.85f, 0.85f}};

enum class Band : std::uint8_t { None, Road, Walk };

struct Ctx {
    const terrain::Island& island;
    grid::CellCoord cell;
    glm::dvec2 origin;  // cell's minimum corner
    int lod;
    MeshBuilder m;
    std::function<bool(glm::dvec2)> hideLine = nullptr;  // where painted lines stop (junctions)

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

// A straight piece of road: from o along a (unit) for len metres; b = left of a. Its ends may
// be mitred: at offset s across, the start lies at t = mitre[0] * s and the end at
// len + mitre[1] * s, so two strips meet exactly on the bisector of a bend.
struct Strip {
    glm::dvec2 o, a;
    double len;
    std::vector<double> offsets;  // across, ascending
    std::vector<Band> bands;      // offsets.size() - 1
    double lift = 0.0;
    bool caps = false;  // walls across both ends (sidewalk corners and ends), unless joined
    std::array<double, 2> mitre{};
    std::array<bool, 2> joined{};  // the end meets the next strip of the same road: no cap
    glm::dvec2 b() const { return {-a.y, a.x}; }
    glm::dvec2 at(double t, double s) const {
        if (t <= 1e-9) t += mitre[0] * s;
        else if (t >= len - 1e-9) t += mitre[1] * s;
        return o + a * t + b() * s;
    }
};

struct Line {
    double offset;
    const Surface* surface;
    double dash, period;  // dash == period: solid
};

void emitSection(Ctx& c, const Strip& s, double t0, double t1, const std::vector<double>& h0,
                 const std::vector<double>& h1, const std::vector<Line>& lines) {
    const std::size_t n = s.offsets.size();
    const glm::vec3 up(0, 1, 0);
    const auto top = [&](std::size_t band, std::size_t k, double t, const std::vector<double>& h) {
        const double kerb = s.bands[band] == Band::Walk ? kKerbHeight : 0.0;
        return c.local(s.at(t, s.offsets[k]), h[k] + kerb);
    };
    for (std::size_t i = 0; i + 1 < n; ++i) {
        if (s.bands[i] == Band::None || (s.bands[i] == Band::Walk && c.lod == 2)) continue;
        c.m.surface = s.bands[i] == Band::Walk ? kWalk : kAsphalt;
        const float s0 = float(s.offsets[i]), s1 = float(s.offsets[i + 1]);
        c.quad(top(i, i, t0, h0), top(i, i + 1, t0, h0), top(i, i + 1, t1, h1), top(i, i, t1, h1),
               {s0, t0}, {s1, t0}, {s1, t1}, {s0, t1}, up);
    }
    if (c.lod == 2) return;
    // Kerb faces where a sidewalk meets the carriageway; skirts on the two outer edges.
    for (std::size_t k = 0; k < n; ++k) {
        const bool walkL = k > 0 && s.bands[k - 1] == Band::Walk;
        const bool walkR = k + 1 < n && s.bands[k] == Band::Walk;
        const glm::dvec2 p0 = s.at(t0, s.offsets[k]), p1 = s.at(t1, s.offsets[k]);
        const glm::vec3 side(float(s.b().x), 0.0f, float(s.b().y));
        const auto wall = [&](double y00, double y01, double y10, double y11, glm::vec3 facing) {
            c.quad(c.local(p0, y00), c.local(p1, y10), c.local(p1, y11), c.local(p0, y01),
                   {float(t0), 0}, {float(t1), 0}, {float(t1), 1}, {float(t0), 1}, facing);
        };
        if (walkL != walkR) {
            c.m.surface = kKerb;
            wall(h0[k], h0[k] + kKerbHeight, h1[k], h1[k] + kKerbHeight, walkL ? side : -side);
        }
        if (k == 0 || k + 1 == n) {
            c.m.surface = s.bands[k == 0 ? 0 : n - 2] == Band::Walk ? kKerb : kWalk;
            const double kerb = s.bands[k == 0 ? 0 : n - 2] == Band::Walk ? kKerbHeight : 0.0;
            wall(h0[k] - kSkirtDepth, h0[k] + kerb, h1[k] - kSkirtDepth, h1[k] + kerb,
                 k == 0 ? -side : side);
        }
    }
    if (s.caps)
        for (const auto& [t, h, facing] : {std::tuple{t0, &h0, -s.a}, std::tuple{t1, &h1, s.a}}) {
            if ((t > 1e-6 && t < s.len - 1e-6) || s.joined[t > 1e-6]) continue;
            c.m.surface = kKerb;
            const glm::vec3 f(float(facing.x), 0.0f, float(facing.y));
            for (std::size_t i = 0; i + 1 < n; ++i) {
                const double kerb = s.bands[i] == Band::Walk ? kKerbHeight : 0.0;
                const glm::dvec2 a = s.at(t, s.offsets[i]), b = s.at(t, s.offsets[i + 1]);
                const double ya = (*h)[i], yb = (*h)[i + 1];
                c.quad(c.local(a, ya - kSkirtDepth), c.local(b, yb - kSkirtDepth),
                       c.local(b, yb + kerb), c.local(a, ya + kerb), {0, 0}, {1, 0}, {1, 1},
                       {0, 1}, f);
            }
        }
    if (c.lod != 0) return;
    // Painted lines: linear across between the section heights, a little above.
    const auto height = [&](const std::vector<double>& h, double off) {
        std::size_t k = 0;
        while (k + 2 < n && s.offsets[k + 1] < off) ++k;
        const double f = (off - s.offsets[k]) / (s.offsets[k + 1] - s.offsets[k]);
        return glm::mix(h[k], h[k + 1], std::clamp(f, 0.0, 1.0)) + kMarkLift;
    };
    for (const Line& l : lines) {
        c.m.surface = *l.surface;
        const double first = std::floor(t0 / l.period) * l.period;
        for (double d = first; d < t1; d += l.period) {
            const double a = std::max(t0, d), e = std::min(t1, d + l.dash);
            if (e <= a) continue;
            const double fa = (a - t0) / (t1 - t0), fe = (e - t0) / (t1 - t0);
            const auto pt = [&](double t, double f, double off) {
                return c.local(s.at(t, off), glm::mix(height(h0, off), height(h1, off), f));
            };
            if (c.hideLine && c.hideLine(s.at((a + e) * 0.5, l.offset))) continue;
            const double l0 = l.offset - kLineWidth * 0.5, l1 = l.offset + kLineWidth * 0.5;
            c.quad(pt(a, fa, l0), pt(a, fa, l1), pt(e, fe, l1), pt(e, fe, l0), {0, 0}, {1, 0},
                   {1, 1}, {0, 1}, up);
        }
    }
}

// Emits the 8 m pieces of the strip whose middle lies in the cell, merged into runs and
// re-cut at the LOD's step.
void emitStrip(Ctx& c, const Strip& s, const std::vector<Line>& lines = {}) {
    if (s.len <= 0.0) return;
    const int pieces = int(std::ceil(s.len / kRoadPiece - 1e-9));
    const auto section = [&](double t) {
        std::vector<double> h(s.offsets.size());
        for (std::size_t k = 0; k < h.size(); ++k)
            h[k] = roadHeight(c.island, s.at(t, s.offsets[k])) + s.lift + c.lodLift();
        return h;
    };
    int k = 0;
    while (k < pieces) {
        const auto owned = [&](int i) {
            return c.owns(s.at(std::min((i + 0.5) * kRoadPiece, s.len), 0.0));
        };
        if (!owned(k)) {
            ++k;
            continue;
        }
        int end = k;
        while (end < pieces && owned(end)) ++end;
        const double runEnd = std::min(end * kRoadPiece, s.len);
        double t0 = k * kRoadPiece;
        std::vector<double> h0 = section(t0);
        while (t0 < runEnd - 1e-6) {
            const double t1 = std::min(t0 + c.step(), runEnd);
            std::vector<double> h1 = section(t1);
            emitSection(c, s, t0, t1, h0, h1, lines);
            t0 = t1, h0 = std::move(h1);
        }
        k = end;
    }
}

double liftOf(RoadKind k) {
    switch (k) {
        case RoadKind::Ring: return 0.06;
        case RoadKind::Arterial: return 0.045;
        case RoadKind::Collector: return 0.03;
        default: return 0.015;
    }
}

// A flat disc of asphalt (radius r) at p, as a fan at its own height.
void disc(Ctx& c, glm::dvec2 p, double r, double lift) {
    c.m.surface = kAsphalt;
    constexpr int kSeg = 12;  // the same at every LOD, so the area doesn't change
    double h = roadHeight(c.island, p);
    if (r > 4.0)  // wider than roadHeight's own footprint: the rim too
        for (int k = 0; k < kSeg; k += 2)
            h = std::max(h, roadHeight(c.island, p + (r - 4.0) * glm::dvec2(std::cos(2.0 * kPi * k / kSeg),
                                                                              std::sin(2.0 * kPi * k / kSeg))));
    const glm::vec3 centre = c.local(p, h + lift + c.lodLift());
    for (int k = 0; k < kSeg; ++k) {
        const double a0 = 2.0 * kPi * k / kSeg, a1 = 2.0 * kPi * (k + 1) / kSeg;
        const glm::vec3 v0 = c.local(p + r * glm::dvec2(std::cos(a0), std::sin(a0)), centre.y);
        const glm::vec3 v1 = c.local(p + r * glm::dvec2(std::cos(a1), std::sin(a1)), centre.y);
        c.m.tri(centre, v1, v0, {0, 0}, {1, 1}, {1, 0});
    }
}

double bulbRadius(const town::Road& r) { return r.width * 0.5 + 3.5; }

// Roads near the cell (for cutting sidewalks where another road meets this one).
struct Near {
    std::vector<const town::Road*> roads;
    // True if p is on another road's carriageway (plus `margin`) or in a cul-de-sac bulb.
    bool blocked(glm::dvec2 p, const town::Road* self, double margin) const {
        for (const town::Road* r : roads) {
            if (r->deadEnd && glm::length(p - r->pts.back()) < bulbRadius(*r) + margin) return true;
            if (r == self) continue;
            for (std::size_t k = 1; k < r->pts.size(); ++k)
                if (town::segmentDistance(p, r->pts[k - 1], r->pts[k]) < r->width * 0.5 + margin) return true;
        }
        return false;
    }
};

// tan of half the signed turn at r.pts[i] (positive = towards the left); 0 at the ends.
double halfTurn(const town::Road& r, std::size_t i) {
    if (i == 0 || i + 1 >= r.pts.size()) return 0.0;
    const glm::dvec2 a = glm::normalize(r.pts[i] - r.pts[i - 1]);
    const glm::dvec2 b = glm::normalize(r.pts[i + 1] - r.pts[i]);
    const double turn = std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
    return std::clamp(std::tan(turn * 0.5), -1.0, 1.0);  // sharper than 90°: mitre capped
}

// Sidewalks along both sides of segment i (pts[i] to pts[i + 1]), cut where other roads cross
// them (1 m steps), mitred to the neighbouring segments at bends.
void sidewalks(Ctx& c, const Near& near, const town::Road& r, std::size_t i) {
    const glm::dvec2 p = r.pts[i], q = r.pts[i + 1];
    const double hw = r.width * 0.5, sw = r.sidewalk, len = glm::length(q - p);
    // The inside of a bend starts later / ends sooner: t shifts by -tan(turn / 2) * s.
    const double m0 = halfTurn(r, i), m1 = -halfTurn(r, i + 1);
    const bool in0 = i > 0, in1 = i + 2 < r.pts.size();  // a segment of this road continues
    const glm::dvec2 a = (q - p) / len, b(-a.y, a.x);
    for (const double s : {-1.0, 1.0}) {
        const auto free = [&](double t) {
            return !near.blocked(p + a * t + b * (s * (hw + sw * 0.5)), &r, sw * 0.5 + 0.3);
        };
        const int n = int(std::ceil(len));
        int k = 0;
        while (k < n) {
            if (!free(k + 0.5)) {
                ++k;
                continue;
            }
            int e = k;
            while (e < n && free(e + 0.5)) ++e;
            const double t0 = k, t1 = std::min(double(e), len);
            const std::vector<double> offs = s < 0 ? std::vector<double>{-hw - sw, -hw}
                                                   : std::vector<double>{hw, hw + sw};
            Strip w{p + a * t0, a, t1 - t0, offs, {Band::Walk}, 0.0, true};
            if (k == 0 && in0) w.mitre[0] = m0, w.joined[0] = true;
            if (e == n && in1) w.mitre[1] = m1, w.joined[1] = true;
            emitStrip(c, w);
            k = e;
        }
    }
}

// A ring of sidewalk round a cul-de-sac bulb, open where the street comes in.
void bulbWalk(Ctx& c, const town::Road& r) {
    const glm::dvec2 e = r.pts.back(), in = glm::normalize(r.pts[r.pts.size() - 2] - e);
    const double r0 = bulbRadius(r), sw = r.sidewalk;
    constexpr int kSeg = 16;
    for (int k = 0; k < kSeg; ++k) {
        const double a0 = 2.0 * kPi * k / kSeg, a1 = 2.0 * kPi * (k + 1) / kSeg;
        const glm::dvec2 d((std::cos(a0) + std::cos(a1)) * 0.5, (std::sin(a0) + std::sin(a1)) * 0.5);
        if (glm::dot(d, in) > 0.0 && std::abs(d.x * in.y - d.y * in.x) * r0 < r.width * 0.5 + sw) continue;
        const glm::dvec2 d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
        // A short straight strip along the chord, outward of the bulb.
        const glm::dvec2 m0 = e + d0 * (r0 + sw * 0.5), m1 = e + d1 * (r0 + sw * 0.5);
        const double len = glm::length(m1 - m0);
        const glm::dvec2 a = (m1 - m0) / len;
        emitStrip(c, {m0 - a * 0.3, a, len + 0.6, {-sw * 0.5, sw * 0.5}, {Band::Walk}, 0.0, false});
    }
}

void addPolyline(Ctx& c, const Near& near, const town::Road& r) {
    const double hw = r.width * 0.5;
    const double lift = liftOf(r.kind);
    const double reach = r.halfCorridor() + 12.0;
    const glm::dvec2 mn = c.origin - reach, mx = c.origin + grid::kCellSize + reach;
    std::vector<Line> lines;
    if (r.kind == RoadKind::Ring) lines = {{-0.2, &kYellow, 1.0, 1.0}, {0.2, &kYellow, 1.0, 1.0}};
    else if (r.width >= 11.0) lines = {{0.0, &kYellow, 3.0, 9.0}};
    if (r.hood < 0) {
        lines.push_back({-hw + 0.4, &kWhite, 1.0, 1.0});
        lines.push_back({hw - 0.4, &kWhite, 1.0, 1.0});
    }
    c.hideLine = [&](glm::dvec2 p) { return near.blocked(p, &r, 0.0); };
    for (std::size_t i = 0; i < r.pts.size(); ++i) {
        const glm::dvec2 p = r.pts[i];
        if (c.owns(p)) disc(c, p, hw, lift - 0.01);  // round joints and ends
        if (i + 1 == r.pts.size()) continue;
        const glm::dvec2 q = r.pts[i + 1];
        if (std::max(p.x, q.x) < mn.x || std::min(p.x, q.x) > mx.x || std::max(p.y, q.y) < mn.y ||
            std::min(p.y, q.y) > mx.y)
            continue;
        const double len = glm::length(q - p);
        emitStrip(c, {p, (q - p) / len, len, {-hw, 0.0, hw}, {Band::Road, Band::Road}, lift}, lines);
        if (r.sidewalk > 0.0 && c.lod < 2) sidewalks(c, near, r, i);
    }
    if (r.deadEnd && c.owns(r.pts.back())) {
        disc(c, r.pts.back(), bulbRadius(r), lift - 0.005);
        if (r.sidewalk > 0.0 && c.lod < 2) bulbWalk(c, r);
    }
}

}  // namespace

double roadHeight(const terrain::Island& island, glm::dvec2 p) {
    double h = island.ground(p);
    for (const glm::dvec2 d : {glm::dvec2(4, 0), glm::dvec2(-4, 0), glm::dvec2(0, 4), glm::dvec2(0, -4)})
        h = std::max(h, island.ground(p + d));
    return h + 0.12;
}

void addRoads(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    Ctx c{plan.island(), cell, grid::cellOrigin(cell), lod, MeshBuilder(out)};
    Near near;
    const glm::dvec2 mn = c.origin - 40.0, mx = c.origin + grid::kCellSize + 40.0;
    for (const town::Road& r : plan.roads().roads)
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 a = glm::min(r.pts[k - 1], r.pts[k]), b = glm::max(r.pts[k - 1], r.pts[k]);
            if (b.x >= mn.x && a.x <= mx.x && b.y >= mn.y && a.y <= mx.y) {
                near.roads.push_back(&r);
                break;
            }
        }
    for (const town::Road* r : near.roads) addPolyline(c, near, *r);
}

}  // namespace gen
