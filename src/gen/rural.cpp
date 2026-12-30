#include "gen/stop_clearance.hpp"
#include "gen/embankment.hpp"
#include "gen/rural.hpp"

#include "gen/fence.hpp"
#include "gen/hedge.hpp"
#include "gen/field_mesh.hpp"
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

std::vector<Farmstead> farmsteadsIn(const town::Plan& plan, grid::CellCoord cell, double margin) {
    const auto origin = grid::cellOrigin(cell);
    std::vector<Farmstead> out;
    forFarmsNear(plan, cell, [&](const Farm& f) {
        if (glm::any(glm::lessThan(f.site,origin-margin)) ||
            glm::any(glm::greaterThanEqual(f.site,origin+grid::kCellSize+margin))) return;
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

std::vector<FarmLane> farmLanesNear(const town::Plan& plan, grid::CellCoord cell,
                                    const std::vector<Placement>& buildings) {
    std::vector<FarmLane> result;
    const auto origin = grid::cellOrigin(cell);
    // The rotated far corner is 28 m from the site. Include spreading scrub
    // rooted across a cell seam, even when a steep lot lost its building.
    for (const auto& farm : farmsteadsIn(plan,cell,36.))
        for (auto pad : farm.pads()) {
            pad.centre -= origin;
            result.push_back(pad);
        }
    for (const auto& b : buildings) {
        if (b.plot >= 0 || b.walk.verge != 0 || b.walk.width <= 0 ||
            (b.type != BuildingType::Barn && b.type != BuildingType::Victorian)) continue;
        result.push_back({b.centre,b.walk});
        if (b.drive.width > 0) result.push_back({b.centre,b.drive});
    }
    return result;
}

void addRuralFences(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod,
                    std::vector<FencePanel>* panels, const fire::Cell* damage) {
    if (lod >= 2) return;
    const glm::dvec2 o = grid::cellOrigin(cell);
    const GroundFn ground = [&](glm::vec2 xz) { return float(plan.island().ground(o + glm::dvec2(xz))); };
    const auto local = [&](glm::dvec2 p) { return glm::vec2(p - o); };
    const auto links=plan.roadsNear(cell,88.);
    const Banks banks(plan,cell,links);
    const auto stops=activeStops(plan,cell,70.);
    forEachField(plan, cell, [&](const CropField& field) {
        Rng layout(field.seed);
        if (!layout.chance(.36f)) return;
        auto spec = roadside(field.seed);
        spec.style = field.stone ? FenceStyle::DryStone : FenceStyle::PostRail;
        if (field.stone) spec.height *= .7f;
        spec.lean = spec.missing = 0.0f;
        if (!plan.island().desert()) hedges::fieldBoundary(spec,field.seed);
        const auto edge = layout.below(static_cast<std::uint32_t>(field.poly.size()));
        const auto a = field.poly[edge], b = field.poly[(edge + 1) % field.poly.size()];
        const auto ray = b - a;
        const double len = glm::length(ray);
        if (len < 14.0) return;
        const double gate = len * layout.uniform(.32f, .68f);
        const auto& nearby = links;
        const auto run = [&](double start, double stop) {
            const int count = std::max(1, int(std::ceil((stop - start) / kPiece)));
            for (int i = 0; i < count; ++i) {
                const auto p = a + ray * (glm::mix(start, stop, double(i) / count) / len);
                const auto q = a + ray * (glm::mix(start, stop, double(i + 1) / count) / len);
                const auto centre = (p + q) * .5;
                if (grid::cellAt(centre.x, centre.y) != cell) continue;
                bool clear = true;
                for (const auto& road : nearby.roads)
                    for (std::size_t k = 1; k < road.road->pts.size() && clear; ++k)
                        clear = town::segmentDistance(centre, road.road->pts[k - 1], road.road->pts[k]) >
                            road.road->halfCorridor() + glm::length(q - p) * .5 + .6;
                if (!clear || banks.covers(centre,.5*glm::distance(p,q)+.3)) continue;
                if (spec.style!=FenceStyle::Hedge) spec.seed = rng::hash(field.seed, int(start), i);
                fenceRun(m, {local(p), local(q)}, spec, ground, lod, panels, damage);
            }
        };
        run(.6, gate - 2.4);
        run(gate + 2.4, len - .6);
    });

                                                                              
    const glm::dvec2 mn = o - 30.0, mx = o + grid::kCellSize + 30.0;
    for (const auto& item : links.roads) {
        if(item.seedId>=plan.roads().roads.size()) continue;
        const auto& road=*item.road;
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
                    if (grid::cellAt(c.x, c.y) != cell || banks.covers(c,kPiece*.5+.3) || !plan.farmland(c, false)) return false;
                    for(const auto* stop:stops) if(stop->contains(c,kPiece*.5+7.)) return false;
                    for (const auto& ref : links.roads)
                        for (std::size_t j = 1; ref.road != &road && j < ref.road->pts.size(); ++j)
                            if (town::segmentDistance(c, ref.road->pts[j - 1], ref.road->pts[j]) <
                                ref.road->halfCorridor() + kPiece * 0.5 + 1.0) return false;
                    const auto f = plan.farmAt(c);
                    return town::cropOf(f, f.fieldOf(c)) == town::Crop::Pasture &&
                           plan.trackDistance(c, 10.0) > kPiece * 0.5 + town::kTrackHalf + 0.5;
                };
                for (int k = 1; k < pieces - 1; ++k) {                                      
                    if (!owned(k)) continue;
                    int e = k;
                    while (e < pieces - 1 && owned(e)) ++e;
                    const glm::dvec2 a0 = start + a * (k * kPiece), a1 = start + a * (e * kPiece);
                    const Farm f = plan.farmAt((a0 + a1) * 0.5);
                    auto spec=roadside(rng::hash(f.seed, i, k, int(s)));
                    if (!plan.island().desert()) hedges::fieldBoundary(spec,rng::hash(f.seed,0xEDF1,int(s)));
                    fenceRun(m, {local(a0), local(a1)}, spec, ground, lod, panels, damage);
                    k = e;
                }
            }
        }
    }
}

}                  
