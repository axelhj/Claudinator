#include "gen/square.hpp"
#include "gen/public_space.hpp"

#include "gen/road_mesh.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

const Surface kPaving{Material::Ground};                                                  
const Surface kEdge{Material::Concrete, {0.8f, 0.78f, 0.74f}};
const Surface kSeat{Material::TrimPaint, {0.45f, 0.3f, 0.18f}};
const Surface kIron{Material::Aluminum, {0.12f, 0.13f, 0.12f}};
constexpr double kReach = 1.0;                                                               

}              

                                                                                     
void bench(MeshBuilder& m, glm::vec3 b, glm::vec2 dir, int lod) {
    const glm::vec3 f(dir.x, 0.0f, dir.y), r(dir.y, 0.0f, -dir.x), up(0, 1, 0);
    const Frame fr{b, r, up, f};
    const auto box = [&](glm::vec3 lo, glm::vec3 hi) {                            
        m.block(fr, {{lo.x, lo.y}, {hi.x, hi.y}}, lo.z, hi.z, kAllFaces);
    };
    m.surface = kIron;
    // Extend the feet into sloping paving while the seat remains level.
    for (const float x : {-0.8f, 0.8f}) {
        box({x-.035f,-.13f,-.21f},{x+.035f,.43f,-.14f});
        box({x-.035f,-.13f,.14f},{x+.035f,.43f,.21f});
        box({x-.04f,.36f,-.27f},{x+.04f,.42f,.22f});
        box({x-.03f,.42f,-.3f},{x+.03f,.88f,-.24f});
        if (!lod) {
            box({x-.03f,.47f,.12f},{x+.03f,.68f,.18f});
            box({x-.04f,.65f,-.24f},{x+.04f,.70f,.21f});
        }
    }
    m.surface = kSeat;
    if (lod) {
        box({-.95f,.42f,-.22f},{.95f,.47f,.22f});
        box({-.95f,.55f,-.255f},{.95f,.86f,-.21f});
        return;
    }
    for (int i=0; i<4; ++i) {
        const float z = -.22f+i*.113f;
        box({-.95f,.42f,z},{.95f,.47f,z+.101f});
    }
    for (int i=0; i<3; ++i) {
        const float y = .55f+i*.11f;
        box({-.95f,y,-.255f},{.95f,y+.09f,-.21f});
    }
}

SquareLayout squareLayout(const town::Plot& plot) {
    SquareLayout l;
    const glm::dvec2 h = plot.size * 0.5;
    if (plot.site!=town::PublicSite::None) {
        // Leave the central fountain free and return on a parallel path.
        for (int k=0;k<2;++k) {
            const double s=k ? 1. : -1.;
            auto& loop=l.loops[k];
            if (plot.site==town::PublicSite::Paseo) {
                const double x=s*(h.x-4.);
                loop={{0,h.y},{s*1.5,1.3},{x,1.3},{x,-1.3},{s*3.,-1.3},{0,h.y}};
            } else if (plot.site==town::PublicSite::Garden) {
                const double x=s*(h.x-3.);
                loop={{0,h.y},{s*.85,.85},{x,.85},{x,-.85},{s*1.7,-.85},{0,h.y}};
            } else {
                const bool mall=plot.site==town::PublicSite::Mall;
                const double x=s*(mall ? 8. : std::clamp(h.x*.32,4.2,7.));
                const double z=mall ? 5. : std::min(5.,h.y-5.);
                loop={{0,h.y},{s*1.4,z},{x,z},{x,-z},{s*3.7,-z},{s*3.7,z},{0,h.y}};
            }
        }
        return l;
    }
    l.open = -h.y + 1.5;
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
    const auto plots=plan.plotsAt(cell);
    for (const auto& ref : plots.plots)
        if (ref.plot->site!=town::PublicSite::None)
            addPublicSpace(m,plan.island(),*ref.plot,origin,lod);
    for (const std::uint32_t i : plan.plotsIn(cell)) {
        const town::Plot& plot = plan.plots()[i];
        if (!plot.square) continue;
        const glm::dvec2 h = plot.size * 0.5;
        const glm::dvec2 lo(-h.x - kReach, -h.y - kReach), hi(h.x + kReach, h.y + kReach);                                 
                                                                                             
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

}                  
