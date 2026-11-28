#include "gen/square.hpp"

#include "gen/road_mesh.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

const Surface kPaving{Material::Ground};  // uv.y = 1: the terrain shader's concrete slabs
const Surface kEdge{Material::Concrete, {0.8f, 0.78f, 0.74f}};
const Surface kSeat{Material::TrimPaint, {0.45f, 0.3f, 0.18f}};
const Surface kIron{Material::Aluminum, {0.12f, 0.13f, 0.12f}};
constexpr double kReach = 1.0;  // m the paving runs on toward the street, under the sidewalk

// A bench at b, facing `dir` (unit xz): two cast-iron ends, a slatted seat and back.
void bench(MeshBuilder& m, glm::vec3 b, glm::vec2 dir, int lod) {
    const glm::vec3 f(dir.x, 0.0f, dir.y), r(dir.y, 0.0f, -dir.x), up(0, 1, 0);
    const Frame fr{b, r, up, f};
    const auto box = [&](glm::vec3 lo, glm::vec3 hi) {  // in (right, up, forward)
        m.block(fr, {{lo.x, lo.y}, {hi.x, hi.y}}, lo.z, hi.z, kAllFaces);
    };
    m.surface = kIron;
    for (const float x : {-0.8f, 0.8f}) box({x - 0.04f, 0.0f, -0.25f}, {x + 0.04f, 0.45f, 0.25f});
    m.surface = kSeat;
    box({-0.95f, 0.42f, -0.22f}, {0.95f, 0.47f, 0.22f});
    box({-0.95f, 0.55f, -0.3f}, {0.95f, 0.85f, -0.25f});
    if (lod > 0) return;
    m.surface = kIron;
    for (const float x : {-0.8f, 0.8f}) box({x - 0.03f, 0.45f, -0.3f}, {x + 0.03f, 0.88f, -0.24f});
}

}  // namespace

SquareLayout squareLayout(const town::Plot& plot) {
    SquareLayout l;
    const glm::dvec2 h = plot.size * 0.5;
    const double cw = std::min(h.x - 2.0, 19.0);
    l.civicMin = {-cw, -h.y + 0.5};
    l.civicMax = {cw, -h.y + kCivicDepth};
    l.open = l.civicMax.y;
    l.rowX = h.x - 2.5;
    const int n = int((2.0 * h.y - 6.0) / kTreePitch);
    for (int i = 0; i <= n; ++i) l.treeY.push_back(h.y - 3.0 - double(i) * kTreePitch);
    for (int i = 0; i < n; ++i) {
        const double y = l.treeY[std::size_t(i)] - kTreePitch * 0.5;
        if (y < l.open + 1.0) break;
        for (const double s : {-1.0, 1.0}) l.benches.push_back({{s * l.rowX, y}, -s});
    }
    for (int k = 0; k < 2; ++k) {
        const double s = k == 0 ? -1.0 : 1.0, side = std::min(h.x - 7.0, 16.0);
        l.loops[k] = {{0.0, h.y}, {s * 1.0, l.open + 2.5}, {s * side, l.open + 4.0},
                      {s * side, h.y - 5.0}, {s * 2.0, h.y - 2.0}, {0.0, h.y}};
    }
    return l;
}

void addSquares(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    MeshBuilder m(out);
    for (const std::uint32_t i : plan.plotsIn(cell)) {
        const town::Plot& plot = plan.plots()[i];
        if (!plot.square) continue;
        const glm::dvec2 h = plot.size * 0.5;
        const glm::dvec2 lo(-h.x, -h.y), hi(h.x, h.y + kReach);
        // Heights on a grid, at sidewalk height (roadHeight: the highest ground within 4 m).
        const double step = 4.0 * double(1 << lod);
        const int nx = std::max(2, int(std::ceil((hi.x - lo.x) / step))), ny = std::max(2, int(std::ceil((hi.y - lo.y) / step)));
        const auto q = [&](int a, int b) { return glm::mix(lo, hi, glm::dvec2(a, b) / glm::dvec2(nx, ny)); };
        const auto top = [&](glm::dvec2 l) {
            const glm::dvec2 p = onPlot(plot, l);
            return glm::vec3(float(p.x - origin.x), float(roadHeight(plan.island(), p) + kKerbHeight + 0.01), float(p.y - origin.y));
        };
        const auto low = [&](glm::dvec2 l) {
            const glm::dvec2 p = onPlot(plot, l);
            return glm::vec3(float(p.x - origin.x), float(plan.island().ground(p) - 0.3), float(p.y - origin.y));
        };
        m.surface = kPaving;
        for (int b = 0; b < ny; ++b)
            for (int a = 0; a < nx; ++a) {
                const glm::vec3 p00 = top(q(a, b)), p10 = top(q(a + 1, b)), p11 = top(q(a + 1, b + 1)), p01 = top(q(a, b + 1));
                const glm::vec2 one(0.0f, 1.0f);
                if (glm::cross(p10 - p00, p11 - p00).y > 0.0f) m.quad(p00, p10, p11, p01, one, one, one, one);
                else m.quad(p00, p01, p11, p10, one, one, one, one);
            }
        // The stone edge: walls down into the ground on the three sides off the street.
        m.surface = kEdge;
        const auto wall = [&](glm::dvec2 a, glm::dvec2 b, int n) {
            for (int k = 0; k < n; ++k) {
                const glm::dvec2 u = glm::mix(a, b, double(k) / n), v = glm::mix(a, b, double(k + 1) / n);
                const glm::vec3 t0 = top(u), t1 = top(v), b0 = low(u), b1 = low(v);
                const glm::vec2 l0(0.0f), l1(float(glm::length(v - u)), 0.0f);
                const glm::vec3 outward = glm::cross(t1 - t0, glm::vec3(0, 1, 0));
                const glm::dvec2 mid = onPlot(plot, (u + v) * 0.5) - origin;
                const glm::vec3 toMid = glm::vec3(float(mid.x), 0.0f, float(mid.y)) - glm::vec3(float(plot.centre.x - origin.x), 0.0f, float(plot.centre.y - origin.y));
                if (glm::dot(outward, toMid) > 0.0f) m.quad(b0, b1, t1, t0, l0, l1, l1, l0);
                else m.quad(b1, b0, t0, t1, l0, l1, l1, l0);
            }
        };
        wall(q(0, 0), q(nx, 0), nx);
        wall(q(0, 0), q(0, ny), ny);
        wall(q(nx, 0), q(nx, ny), ny);
        if (lod == 2) continue;
        const SquareLayout l = squareLayout(plot);
        for (const SquareLayout::Bench& b : l.benches) {
            const glm::vec3 at = top(b.at);
            const glm::dvec2 d = plot.right() * b.facing;
            bench(m, at - glm::vec3(0.0f, 0.01f, 0.0f), glm::vec2(d), lod);
        }
    }
}

}  // namespace gen
