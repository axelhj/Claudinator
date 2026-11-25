#include "gen/rural.hpp"

#include "gen/fence.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

using town::Farm;

constexpr double kEdgeSample = 12.0;  // m between farmland checks along a field edge
constexpr double kRoadFence = 3.0;    // m from an arterial's edge to its fence
constexpr double kPiece = 8.0;        // m, the ownership lattice along roads

FenceSpec boundary(bool stone, std::uint64_t seed) {
    Rng r(seed);
    FenceSpec s;
    s.style = stone ? FenceStyle::DryStone : FenceStyle::PostRail;
    s.height = stone ? r.uniform(0.85f, 1.1f) : r.uniform(1.1f, 1.3f);
    s.color = stone ? glm::vec3(r.uniform(0.9f, 1.2f)) : glm::vec3(0.55f, 0.5f, 0.44f) * r.uniform(0.85f, 1.1f);
    s.missing = 0.04f;
    s.lean = 0.05f;
    s.seed = r.next();
    return s;
}

// The farms whose fields can reach into the cell.
template <typename F>
void forFarmsNear(const town::Plan& plan, grid::CellCoord cell, F&& f) {
    const glm::dvec2 o = grid::cellOrigin(cell), mx = o + grid::kCellSize;
    const int i0 = int(std::floor(o.x / town::kFarmPitch)) - 1, i1 = int(std::floor(mx.x / town::kFarmPitch)) + 1;
    const int j0 = int(std::floor(o.y / town::kFarmPitch)) - 1, j1 = int(std::floor(mx.y / town::kFarmPitch)) + 1;
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) f(town::farm(plan.seed(), i, j));
}

}  // namespace

glm::vec4 cropAt(const town::Plan& plan, glm::dvec2 p) {
    if (!plan.farmland(p)) return glm::vec4(0.0f);
    const Farm f = plan.farmAt(p);
    const town::Crop c = town::cropOf(f, f.fieldOf(p));
    if (c == town::Crop::Pasture) return glm::vec4(0.0f);
    return glm::vec4(town::cropColour(c), 1.0f);
}

std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell) {
    std::vector<Farmstead> out;
    forFarmsNear(plan, cell, [&](const Farm& f) {
        if (grid::cellAt(f.site.x, f.site.y) != cell || !plan.farmland(f.site)) return;
        if (town::distanceToMainRoad(plan.roads(), f.site) < 40.0) return;
        out.push_back({f.site, f.v, f.u, f.seed});
    });
    return out;
}

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod) {
    if (lod >= 2) return;
    const glm::dvec2 o = grid::cellOrigin(cell);
    const GroundFn ground = [&](glm::vec2 xz) { return float(plan.island().ground(o + glm::dvec2(xz))); };
    const auto local = [&](glm::dvec2 p) { return glm::vec2(p - o); };

    // Field edges: whole edges inside one farm's farmland, off the main roads.
    forFarmsNear(plan, cell, [&](const Farm& f) {
        glm::dvec2 lo(1e9), hi(-1e9);
        for (int k = 0; k < 4; ++k) {
            const glm::dvec2 l = f.local(o + glm::dvec2(k & 1, k >> 1) * grid::kCellSize);
            lo = glm::min(lo, l), hi = glm::max(hi, l);
        }
        for (int b = int(std::floor(lo.y)); b <= int(std::ceil(hi.y)); ++b)
            for (int a = int(std::floor(lo.x)); a <= int(std::ceil(hi.x)); ++a)
                for (int dir = 0; dir < 2; ++dir) {
                    const glm::dvec2 pa = f.pos(a, b), pb = dir == 0 ? f.pos(a + 1, b) : f.pos(a, b + 1);
                    const glm::dvec2 mid = (pa + pb) * 0.5;
                    if (grid::cellAt(mid.x, mid.y) != cell) continue;
                    Rng r(rng::hash(f.seed, a, b, dir));
                    if (r.chance(0.25f)) continue;  // some edges stay open
                    const double len = glm::length(pb - pa);
                    const int n = int(std::ceil(len / kEdgeSample));
                    bool ok = plan.farmland(mid);
                    for (int k = 0; k <= n && ok; ++k) {
                        const glm::dvec2 q = glm::mix(pa, pb, double(k) / n);
                        ok = plan.farmAt(q) == f && plan.farmland(q, false) &&
                             town::distanceToMainRoad(plan.roads(), q) > town::kArterialWidth;
                    }
                    if (ok) fenceRun(m, {local(pa), local(pb)}, boundary(f.stone, f.seed ^ r.next()), ground, lod);
                }
    });

    // Both sides of the arterials through farmland: runs of owned 8 m pieces.
    const glm::dvec2 mn = o - 30.0, mx = o + grid::kCellSize + 30.0;
    for (const town::Road& road : plan.roads().roads) {
        if (road.kind != town::RoadKind::Arterial) continue;
        for (std::size_t i = 1; i < road.pts.size(); ++i) {
            const glm::dvec2 p = road.pts[i - 1], q = road.pts[i];
            if (std::max(p.x, q.x) < mn.x || std::min(p.x, q.x) > mx.x || std::max(p.y, q.y) < mn.y ||
                std::min(p.y, q.y) > mx.y)
                continue;
            const double len = glm::length(q - p);
            const glm::dvec2 a = (q - p) / len, side(-a.y, a.x);
            const int pieces = int(len / kPiece);
            for (const double s : {-1.0, 1.0}) {
                const glm::dvec2 start = p + side * (s * (road.width * 0.5 + kRoadFence));
                const auto owned = [&](int k) {
                    const glm::dvec2 c = start + a * ((k + 0.5) * kPiece);
                    return grid::cellAt(c.x, c.y) == cell && plan.farmland(c, false);
                };
                for (int k = 1; k < pieces - 1; ++k) {  // not right at the ends (junctions)
                    if (!owned(k)) continue;
                    int e = k;
                    while (e < pieces - 1 && owned(e)) ++e;
                    const glm::dvec2 a0 = start + a * (k * kPiece), a1 = start + a * (e * kPiece);
                    const Farm f = plan.farmAt((a0 + a1) * 0.5);
                    fenceRun(m, {local(a0), local(a1)}, boundary(false, rng::hash(f.seed, i, k, int(s))), ground, lod);
                    k = e;
                }
            }
        }
    }
}

}  // namespace gen
