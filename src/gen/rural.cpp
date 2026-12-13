#include "gen/rural.hpp"

#include "gen/fence.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

using town::Farm;

constexpr double kRoadFence = 3.0;                                             
constexpr double kPiece = 8.0;                                               

FenceSpec roadside(std::uint64_t seed) {
    Rng r(seed);
    FenceSpec s;
    s.style = FenceStyle::PostRail;
    s.height = r.uniform(1.1f, 1.3f);
    s.color = glm::vec3(0.55f, 0.5f, 0.44f) * r.uniform(0.85f, 1.1f);
    s.missing = 0.04f;
    s.lean = 0.05f;
    s.seed = r.next();
    return s;
}

                                                  
template <typename F>
void forFarmsNear(const town::Plan& plan, grid::CellCoord cell, F&& f) {
    const glm::dvec2 o = grid::cellOrigin(cell), mx = o + grid::kCellSize;
    const int i0 = int(std::floor(o.x / town::kFarmPitch)) - 1, i1 = int(std::floor(mx.x / town::kFarmPitch)) + 1;
    const int j0 = int(std::floor(o.y / town::kFarmPitch)) - 1, j1 = int(std::floor(mx.y / town::kFarmPitch)) + 1;
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) f(town::farm(plan.island(), i, j));
}

}              

std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell) {
    std::vector<Farmstead> out;
    forFarmsNear(plan, cell, [&](const Farm& f) {
        if (grid::cellAt(f.site.x, f.site.y) != cell) return;
        if (!plan.farmstead(f)) return;
        const auto townCell = town::layoutAt(f.site);
        if (plan.metro().tile(townCell)) return;
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto* neighbour = plan.metro().tile(townCell + d);
            if (neighbour && plan.cityPlan().adjacency(town::District::Farmstead, neighbour->use) <= 0.0f) return;
        }
        out.push_back({f.site, f.v, f.u, f.seed});
    });
    return out;
}

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                    std::vector<FencePanel>* panels) {
    if (lod >= 2) return;
    const glm::dvec2 o = grid::cellOrigin(cell);
    const GroundFn ground = [&](glm::vec2 xz) { return float(plan.island().ground(o + glm::dvec2(xz))); };
    const auto local = [&](glm::dvec2 p) { return glm::vec2(p - o); };

                                                                              
    const glm::dvec2 mn = o - 30.0, mx = o + grid::kCellSize + 30.0;
    for (const town::Road& road : plan.roads().roads) {
        if (road.kind != town::RoadKind::Arterial && road.kind != town::RoadKind::Highway) continue;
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
                    if (grid::cellAt(c.x, c.y) != cell || !plan.farmland(c, false)) return false;
                    const auto f = plan.farmAt(c);
                    return town::cropOf(f, f.fieldOf(c)) == town::Crop::Pasture &&
                           town::trackDistance(plan.tracks(), c, 10.0) > kPiece * 0.5 + town::kTrackHalf + 0.5;
                };
                for (int k = 1; k < pieces - 1; ++k) {                                      
                    if (!owned(k)) continue;
                    int e = k;
                    while (e < pieces - 1 && owned(e)) ++e;
                    const glm::dvec2 a0 = start + a * (k * kPiece), a1 = start + a * (e * kPiece);
                    const Farm f = plan.farmAt((a0 + a1) * 0.5);
                    fenceRun(m, {local(a0), local(a1)}, roadside(rng::hash(f.seed, i, k, int(s))), ground, lod, panels);
                    k = e;
                }
            }
        }
    }
}

}                  
