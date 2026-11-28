#include "gen/viaduct.hpp"

#include "gen/road_mesh.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

const Surface kWall{Material::Concrete, {0.78f, 0.77f, 0.74f}};
const Surface kSoffit{Material::Concrete, {0.62f, 0.62f, 0.6f}};
constexpr double kSink = 0.3;  // walls run this far into the ground

// A road vertex on the stretch: arc length, centre and left normal mitred at bends (so the
// edges meet like the road strips').
struct Section {
    double s;
    glm::dvec2 c, n;
};

std::vector<Section> sections(const town::Road& r, const town::Viaduct& v) {
    std::vector<Section> out;
    double at = 0.0;
    for (std::size_t i = 0; i < r.pts.size(); ++i) {
        if (i > 0) at += glm::length(r.pts[i] - r.pts[i - 1]);
        if (at < v.s0 - 1e-6 || at > v.s1 + 1e-6) continue;
        const glm::dvec2 a = glm::normalize(r.pts[std::min(i + 1, r.pts.size() - 1)] - r.pts[i == 0 ? 0 : i - 1]);
        const glm::dvec2 in = glm::normalize(r.pts[std::max<std::size_t>(i, 1)] - r.pts[std::max<std::size_t>(i, 1) - 1]);
        const glm::dvec2 left(-in.y, in.x);
        const glm::dvec2 bis(-a.y, a.x);
        out.push_back({at, r.pts[i], bis / std::max(glm::dot(bis, left), 0.5)});
    }
    return out;
}

struct Builder {
    const town::Plan& plan;
    const town::Viaduct& v;
    grid::CellCoord cell;
    glm::dvec2 origin;
    int lod;
    MeshBuilder m;

    glm::vec3 local(glm::dvec2 p, double y) const { return {float(p.x - origin.x), float(y), float(p.y - origin.y)}; }
    double lodLift() const { return lod == 0 ? 0.0 : lod == 1 ? 0.25 : 0.9; }
    double top(const Section& q, double off) const { return deckHeight(plan.island(), v, q.s, q.c + q.n * off) + lodLift(); }
    double ground(glm::dvec2 p) const { return plan.island().ground(p) - kSink; }
    // Quad a-b-c-d turned to face `facing`.
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta, glm::vec2 tb, glm::vec2 tc, glm::vec2 td, glm::vec3 facing) {
        if (glm::dot(glm::cross(b - a, c - a), facing) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
        else m.quad(a, d, c, b, ta, td, tc, tb);
    }
    // A vertical face along an edge from (p, y0 .. y1) to (q, z0 .. z1), facing `out`.
    void wall(glm::dvec2 p, double pb, double pt, glm::dvec2 q, double qb, double qt, double s0, double s1, glm::dvec2 out) {
        quad(local(p, pb), local(q, qb), local(q, qt), local(p, pt), {float(s0), float(pb)}, {float(s1), float(qb)},
             {float(s1), float(qt)}, {float(s0), float(pt)}, {float(out.x), 0.0f, float(out.y)});
    }

    void piece(const Section& a, const Section& b) {
        const double hw = town::kHighwayWidth * 0.5, mid = (a.s + b.s) * 0.5;
        const bool open = mid > v.a0 && mid < v.a1;
        for (const double side : {-1.0, 1.0}) {
            const glm::dvec2 p = a.c + a.n * (side * hw), q = b.c + b.n * (side * hw);
            const glm::dvec2 out = glm::normalize(a.n + b.n) * side;
            const double pt = top(a, side * hw), qt = top(b, side * hw);
            m.surface = kWall;
            if (open) wall(p, pt - town::kDeckDepth, pt + 0.02, q, qt - town::kDeckDepth, qt + 0.02, a.s, b.s, out);
            else wall(p, ground(p), pt + 0.02, q, ground(q), qt + 0.02, a.s, b.s, out);
        }
        if (open) {  // the soffit
            m.surface = kSoffit;
            const auto at = [&](const Section& q, double side) { return local(q.c + q.n * (side * hw), top(q, side * hw) - town::kDeckDepth); };
            quad(at(a, -1.0), at(a, 1.0), at(b, 1.0), at(b, -1.0), {0, float(a.s)}, {float(2 * hw), float(a.s)},
                 {float(2 * hw), float(b.s)}, {0, float(b.s)}, {0.0f, -1.0f, 0.0f});
        }
    }

    // An abutment: a wall across the road at q from the ground to the deck, facing the span.
    void abutment(const Section& q, double toward) {
        const double hw = town::kHighwayWidth * 0.5;
        const glm::dvec2 l = q.c - q.n * hw, r = q.c + q.n * hw;
        const glm::dvec2 dir(q.n.y, -q.n.x);  // along the road (n is its left)
        m.surface = kWall;
        wall(l, ground(l), top(q, -hw), r, ground(r), top(q, hw), 0.0, 2.0 * hw, glm::normalize(dir) * toward);
    }
};

}  // namespace

void addViaducts(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    for (const town::Viaduct& v : plan.roads().viaducts) {
        const town::Road& r = plan.roads().roads[v.road];
        const std::vector<Section> secs = sections(r, v);
        Builder b{plan, v, cell, grid::cellOrigin(cell), lod, MeshBuilder(out)};
        const auto owns = [&](glm::dvec2 p) { return grid::cellAt(p.x, p.y) == cell; };
        for (std::size_t k = 1; k < secs.size(); ++k)
            if (owns((secs[k - 1].c + secs[k].c) * 0.5)) b.piece(secs[k - 1], secs[k]);
        for (const Section& q : secs) {
            if (!owns(q.c)) continue;
            if (std::abs(q.s - v.a0) < 1e-6) b.abutment(q, 1.0);
            if (std::abs(q.s - v.a1) < 1e-6) b.abutment(q, -1.0);
        }
    }
}

}  // namespace gen
