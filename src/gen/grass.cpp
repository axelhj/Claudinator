#include "gen/grass.hpp"
#include "gen/city_ground.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kTiles = grid::kCellTiles;  // LOD 0 terrain quads per side
constexpr int kBlocks = 64;              // 4 m mask blocks per side
static_assert(int(grid::kCellSize / kGrassPitch + 0.5) == 200);
}  // namespace

void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings) {
    const terrain::Island& island = plan.island();
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const double tile = grid::kTileSize, block = grid::kCellSize / kBlocks;

    // The LOD 0 terrain: corner heights, split along the (i + 1, j) - (i, j + 1) diagonal.
    std::vector<float> h((kTiles + 1) * (kTiles + 1));
    for (int j = 0; j <= kTiles; ++j)
        for (int i = 0; i <= kTiles; ++i)
            h[std::size_t(j * (kTiles + 1) + i)] = float(island.ground(origin + glm::dvec2(i, j) * tile));
    const auto H = [&](int i, int j) { return h[std::size_t(j * (kTiles + 1) + i)]; };
    const auto heightAt = [&](glm::dvec2 local, float& slope) {
        const int i = std::clamp(int(local.x / tile), 0, kTiles - 1), j = std::clamp(int(local.y / tile), 0, kTiles - 1);
        const float fx = float(local.x / tile - i), fy = float(local.y / tile - j);
        const float a = H(i, j), b = H(i + 1, j), c = H(i + 1, j + 1), d = H(i, j + 1);
        slope = std::max({std::abs(b - a), std::abs(c - d), std::abs(d - a), std::abs(c - b)}) / float(tile);
        return fx + fy <= 1.0f ? a + (b - a) * fx + (d - a) * fy
                               : c + (d - c) * (1.0f - fx) + (b - c) * (1.0f - fy);
    };

    // 4 m mask blocks: 0 = no grass, 1 = grass, 2 = grass but test the roads per tuft.
    std::vector<std::uint8_t> mask(kBlocks * kBlocks, 1);
    const CityGround city(plan, cell);
    const double reach = block * 0.75;  // block centre to its corner, and a little
    for (int j = 0; j < kBlocks; ++j)
        for (int i = 0; i < kBlocks; ++i) {
            const glm::dvec2 p = origin + (glm::dvec2(i, j) + 0.5) * block;
            std::uint8_t& m = mask[std::size_t(j * kBlocks + i)];
            for (const town::Road* road : roads)
                for (std::size_t k = 1; k < road->pts.size() && m != 0; ++k) {
                    const double d = town::segmentDistance(p, road->pts[k - 1], road->pts[k]) - road->halfCorridor();
                    if (d < -reach) m = 0;
                    else if (d < reach + 0.3) m = 2;
                }
            if (m != 0 && (city.paved(p) > 0.5f || plan.onRunway(p, reach) || plan.onHarbour(p, reach) || plan.nearRail(p, reach + 6.0))) m = 0;
            if (m == 0 || !plan.farmland(p, false)) continue;
            const town::Farm f = plan.farmAt(p);
            if (town::cropOf(f, f.fieldOf(p)) != town::Crop::Pasture) m = 0;
        }

    const std::uint64_t seed = plan.seed();
    const int n = 200;
    const glm::ivec2 base = glm::ivec2(cell.x, cell.z) * n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const glm::dvec2 local = (glm::dvec2(i, j) + 0.5) * kGrassPitch;
            const std::uint8_t m = mask[std::size_t(int(local.y / block) * kBlocks + int(local.x / block))];
            if (m == 0) continue;
            Rng r(rng::hash(seed, 0x6A55, base.x + i, base.y + j));
            const glm::dvec2 q = local + glm::dvec2(r.uniform(-0.4f, 0.4f), r.uniform(-0.4f, 0.4f)) * kGrassPitch;
            const glm::dvec2 p = origin + q;
            float slope = 0.0f;
            const float y = heightAt(q, slope);
            if (slope > 0.32f || y < 3.4f) continue;  // rock, sand
            // Patches: lush meadow to thin lawn.
            const double patch = noise::fbm(seed + 0x6A, p / 23.0, 2);
            if (r.uniform() > float(0.8 + 0.5 * patch)) continue;
            if (m == 2) {
                bool clear = true;
                for (const town::Road* road : roads)
                    for (std::size_t k = 1; k < road->pts.size() && clear; ++k)
                        clear = town::segmentDistance(p, road->pts[k - 1], road->pts[k]) > road->halfCorridor() + 0.3;
                if (!clear) continue;
            }
            const glm::vec2 f(q);
            bool inside = false;
            for (const Placement& b : buildings) {
                const glm::vec2 d = f - b.centre, right(b.forward.y, -b.forward.x);
                const glm::vec2 l(glm::dot(d, right), glm::dot(d, b.forward));
                inside = inside || (glm::all(glm::greaterThan(l, b.footprint.min - 0.3f)) &&
                                    glm::all(glm::lessThan(l, b.footprint.max + 0.3f)));
            }
            if (inside) continue;
            const float dry = r.uniform(0.0f, 1.0f) * float(0.5 + 0.5 * patch);
            out.push_back({r.chance(0.5f) ? Model::GrassA : Model::GrassB, {f.x, y, f.y},
                           r.uniform(0.0f, 2.0f * kPi), r.uniform(0.7f, 1.3f),
                           glm::vec3(1.0f + 0.25f * dry, 1.0f + 0.1f * dry, 0.9f) * r.uniform(0.9f, 1.1f)});
        }
}

}  // namespace gen
