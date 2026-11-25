#include "gen/road_mesh.hpp"

#include "mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace gen {
namespace {

using town::RoadKind;
using town::StreetGrid;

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

// A straight piece of road: from o along a (unit) for len metres; b = left of a.
struct Strip {
    glm::dvec2 o, a;
    double len;
    std::vector<double> offsets;  // across, ascending
    std::vector<Band> bands;      // offsets.size() - 1
    double lift = 0.0;
    bool caps = false;  // walls across both ends (sidewalk corners and ends)
    glm::dvec2 b() const { return {-a.y, a.x}; }
    glm::dvec2 at(double t, double s) const { return o + a * t + b() * s; }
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
            if (t > 1e-6 && t < s.len - 1e-6) continue;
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

// A flat patch (rectangle in a frame u, v round centre) draped on the road height.
void patch(Ctx& c, glm::dvec2 centre, glm::dvec2 u, glm::dvec2 v, glm::dvec2 mn, glm::dvec2 mx,
           double lift, const Surface& surface, int div) {
    c.m.surface = surface;
    const auto p = [&](int i, int j) {
        const glm::dvec2 q(glm::mix(mn.x, mx.x, double(i) / div), glm::mix(mn.y, mx.y, double(j) / div));
        const glm::dvec2 w = centre + u * q.x + v * q.y;
        return std::pair{c.local(w, roadHeight(c.island, w) + lift + c.lodLift()), glm::vec2(q)};
    };
    for (int j = 0; j < div; ++j)
        for (int i = 0; i < div; ++i) {
            const auto [a, ta] = p(i, j);
            const auto [b, tb] = p(i + 1, j);
            const auto [d, td] = p(i + 1, j + 1);
            const auto [e, te] = p(i, j + 1);
            c.quad(a, b, d, e, ta, tb, td, te, {0, 1, 0});
        }
}

void addGrid(Ctx& c, const StreetGrid& g, grid::Zone zone) {
    const double hw = g.width * 0.5, sw = g.sidewalk;
    // Grid coordinates of the cell's corners, widened by one node.
    glm::dvec2 lo(1e9), hi(-1e9);
    for (int k = 0; k < 4; ++k) {
        const glm::dvec2 l = g.local(c.origin + glm::dvec2(k & 1, k >> 1) * grid::kCellSize);
        lo = glm::min(lo, l), hi = glm::max(hi, l);
    }
    const bool painted = zone == grid::Zone::Downtown || zone == grid::Zone::Office;
    const int i0 = std::max(-g.n, int(std::floor(lo.x)) - 1), i1 = std::min(g.n, int(std::ceil(hi.x)) + 1);
    const int j0 = std::max(-g.n, int(std::floor(lo.y)) - 1), j1 = std::min(g.n, int(std::ceil(hi.y)) + 1);
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            if (!g.node(i, j)) continue;
            const glm::dvec2 n = g.pos(i, j);
            for (const bool alongU : {true, false}) {
                if (!(alongU ? g.streetU(i, j) : g.streetV(i, j))) continue;
                const glm::dvec2 a = alongU ? g.u : g.v;
                const double len = alongU ? g.pitch.x : g.pitch.y;
                std::vector<Line> lines;
                if (painted) lines.push_back({0.0, &kYellow, 3.0, 9.0});
                emitStrip(c, {n + a * hw, a, len - 2 * hw, {-hw, 0.0, hw}, {Band::Road, Band::Road}}, lines);
                if (c.lod < 2 && sw > 0.0)
                    emitStrip(c, {n + a * (hw + sw), a, len - 2 * (hw + sw), {-hw - sw, -hw, hw, hw + sw},
                                  {Band::Walk, Band::None, Band::Walk}});
            }
            if (c.owns(n))
                patch(c, n, g.u, g.v, glm::dvec2(-hw), glm::dvec2(hw), 0.0, kAsphalt, c.lod == 0 ? 2 : 1);
            if (c.lod == 2 || sw <= 0.0) continue;
            // Sidewalk corners, and a sidewalk across each side without a street.
            const bool street[4] = {g.streetU(i, j), g.streetV(i, j), g.streetU(i - 1, j), g.streetV(i, j - 1)};
            for (int q = 0; q < 4; ++q) {
                const glm::dvec2 d = q == 0 ? g.u : q == 1 ? g.v : q == 2 ? -g.u : -g.v;
                const glm::dvec2 side(-d.y, d.x);
                const glm::dvec2 corner = n + (d + side) * (hw + sw * 0.5);
                emitStrip(c, {corner - d * (sw * 0.5), d, sw, {-sw * 0.5, sw * 0.5}, {Band::Walk}, 0.0, true});
                if (!street[q]) emitStrip(c, {n + d * hw, d, sw, {-hw, hw}, {Band::Walk}, 0.0, true});
            }
        }
}

void addPolyline(Ctx& c, const town::Road& r) {
    const double hw = r.width * 0.5;
    const double lift = r.kind == RoadKind::Ring ? 0.06 : 0.04;
    const glm::dvec2 mn = c.origin - glm::dvec2(r.width), mx = c.origin + grid::kCellSize + r.width;
    std::vector<Line> lines;
    if (r.kind == RoadKind::Ring) {
        lines = {{-0.2, &kYellow, 1.0, 1.0}, {0.2, &kYellow, 1.0, 1.0}};
    } else {
        lines = {{0.0, &kYellow, 3.0, 9.0}};
    }
    lines.push_back({-hw + 0.4, &kWhite, 1.0, 1.0});
    lines.push_back({hw - 0.4, &kWhite, 1.0, 1.0});
    for (std::size_t i = 0; i < r.pts.size(); ++i) {
        const glm::dvec2 p = r.pts[i];
        if (c.owns(p)) {  // round joint (and end): a fan, flat at the joint's height
            c.m.surface = kAsphalt;
            const int seg = c.lod == 0 ? 16 : 8;
            const glm::vec3 centre = c.local(p, roadHeight(c.island, p) + lift - 0.01 + c.lodLift());
            for (int k = 0; k < seg; ++k) {
                const double a0 = 2.0 * kPi * k / seg, a1 = 2.0 * kPi * (k + 1) / seg;
                const glm::dvec2 e0 = p + hw * glm::dvec2(std::cos(a0), std::sin(a0));
                const glm::dvec2 e1 = p + hw * glm::dvec2(std::cos(a1), std::sin(a1));
                const glm::vec3 v0 = c.local(e0, centre.y), v1 = c.local(e1, centre.y);
                c.m.tri(centre, v1, v0, {0, 0}, {1, 1}, {1, 0});
            }
        }
        if (i + 1 == r.pts.size()) continue;
        const glm::dvec2 q = r.pts[i + 1];
        if (std::max(p.x, q.x) < mn.x || std::min(p.x, q.x) > mx.x || std::max(p.y, q.y) < mn.y ||
            std::min(p.y, q.y) > mx.y)
            continue;
        const double len = glm::length(q - p);
        Strip s{p, (q - p) / len, len, {-hw, 0.0, hw}, {Band::Road, Band::Road}, lift};
        emitStrip(c, s, lines);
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
    for (const StreetGrid& g : plan.roads().grids)
        addGrid(c, g, plan.hoods()[std::size_t(g.hood)].zone);
    for (const town::Road& r : plan.roads().roads) addPolyline(c, r);
}

}  // namespace gen
