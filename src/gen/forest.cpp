#include "gen/forest.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr float kPi = 3.14159265f;
static_assert(int(grid::kCellSize) % int(kForestPitch) == 0);

Model pick(Rng& r, Model first, int count) { return Model(int(first) + int(r.below(std::uint32_t(count)))); }

// The tree at p: by the coast, up the mountains, or from the local species mix.
Model forestTree(const town::Plan& plan, glm::dvec2 p, double height, Rng& r) {
    const terrain::Island& island = plan.island();
    const double shore = island.shore(p);
    if (shore < 220.0 && height < 12.0) {
        const float u = r.uniform();
        return u < 0.55f ? pick(r, Model::PalmA, 3) : u < 0.85f ? pick(r, Model::LiveOakA, 2)
                                                                : pick(r, Model::BroadleafA, 3);
    }
    const double mountain = island.sample(p).weight[std::size_t(terrain::Landscape::Mountains)];
    if (height > 90.0 || mountain > 0.5) return r.chance(0.85f) ? pick(r, Model::PineA, 3) : pick(r, Model::BroadleafA, 3);
    // Patches a few hundred metres across lean to pine, to broadleaf or to live oak.
    const double n = noise::fbm(rng::hash(plan.seed(), 0xF0E5), p / 350.0, 2);
    const float pine = float(std::clamp(0.2 + n, 0.05, 0.7)), oak = float(std::clamp(0.15 - n, 0.05, 0.4));
    const float u = r.uniform();
    return u < pine ? pick(r, Model::PineA, 3) : u < pine + oak ? pick(r, Model::LiveOakA, 2)
                                                                : pick(r, Model::BroadleafA, 3);
}

}  // namespace

float forestDensity(const town::Plan& plan, glm::dvec2 p) {
    const terrain::Island& island = plan.island();
    const double h = island.ground(p);
    if (h < 2.5 || h > 300.0) return 0.0f;  // beach, sea, bare peaks
    if (town::slopeAt(island, p) > 0.6) return 0.0f;  // cliffs
    const town::Region r = plan.region(p);
    if (r.hood >= 0 && !r.green) return 0.0f;  // built land
    if (r.hood < 0 && !r.green) return 0.0f;   // farmland
    if (r.hood == 0 && glm::length(p - grid::kTownCentre) < town::kPlazaClear + 30.0) return 0.0f;
    // Clearings and thinner stands: noise a few hundred metres across, warped by a finer one.
    const std::uint64_t s = rng::hash(plan.seed(), 0xF0E);
    const double n = noise::fbm(s, p / 260.0, 3) + 0.35 * noise::fbm(s + 1, p / 60.0, 2);
    return float(std::clamp((n + 0.25) * 1.6, 0.0, 0.85));
}

void addForest(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    // Roads and plots that could reach into the cell.
    const glm::dvec2 mn = origin - 40.0, mx = origin + grid::kCellSize + 40.0;
    std::vector<const town::Road*> roads;
    for (const town::Road& road : plan.roads().roads) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const glm::dvec2& q : road.pts) lo = glm::min(lo, q), hi = glm::max(hi, q);
        if (lo.x <= mx.x && hi.x >= mn.x && lo.y <= mx.y && hi.y >= mn.y) roads.push_back(&road);
    }
    std::vector<const town::Plot*> plots;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (const std::uint32_t i : plan.plotsIn({cell.x + dx, cell.z + dz})) plots.push_back(&plan.plots()[i]);
    const auto clear = [&](glm::dvec2 p) {
        for (const town::Road* road : roads)
            for (std::size_t k = 1; k < road->pts.size(); ++k)
                if (town::segmentDistance(p, road->pts[k - 1], road->pts[k]) < road->halfCorridor() + 3.0)
                    return false;
        for (const town::Plot* q : plots) {
            const glm::dvec2 d = p - q->centre;
            if (std::abs(glm::dot(d, q->right())) < q->size.x * 0.5 + 2.0 &&
                std::abs(glm::dot(d, q->front)) < q->size.y * 0.5 + 2.0)
                return false;
        }
        return true;
    };

    const int n = int(grid::kCellSize / kForestPitch);
    const glm::ivec2 base = glm::ivec2(cell.x, cell.z) * n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const glm::ivec2 g = base + glm::ivec2(i, j);
            Rng r(rng::hash(plan.seed(), 0xF0, g.x, g.y));
            const float u = r.uniform();
            if (u > 0.85f) continue;  // cheap early out before any terrain sampling
            const glm::dvec2 p = (glm::dvec2(g) + glm::dvec2(r.uniform(0.1f, 0.9f), r.uniform(0.1f, 0.9f))) * kForestPitch;
            if (u > forestDensity(plan, p) || !clear(p)) continue;
            const double h = plan.island().ground(p);
            const Model m = forestTree(plan, p, h, r);
            const float tone = r.uniform(0.85f, 1.1f);
            out.push_back({m, {float(p.x - origin.x), float(h), float(p.y - origin.y)},
                           r.uniform(0.0f, 2.0f * kPi), r.uniform(0.8f, 1.25f),
                           glm::vec3(tone * r.uniform(0.9f, 1.05f), tone, tone * r.uniform(0.85f, 1.0f))});
            if (lod > 0 || !r.chance(0.3f)) continue;
            // Understorey: a bush beside the tree (palmettos by the coast and under pines).
            const float a = r.uniform(0.0f, 2.0f * kPi);
            const glm::dvec2 q = p + glm::dvec2(std::cos(a), std::sin(a)) * double(r.uniform(2.0f, 3.5f));
            if (!clear(q) || grid::cellAt(q.x, q.y) != cell) continue;
            const bool palmetto = m >= Model::PalmA && m <= Model::PineC && r.chance(0.6f);
            const Model b = palmetto ? pick(r, Model::PalmettoA, 2) : pick(r, Model::BushA, 3);
            out.push_back({b, {float(q.x - origin.x), float(plan.island().ground(q)), float(q.y - origin.y)},
                           r.uniform(0.0f, 2.0f * kPi), r.uniform(0.9f, 1.4f), glm::vec3(tone)});
        }
}

}  // namespace gen
