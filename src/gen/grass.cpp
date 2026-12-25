#include "gen/trails.hpp"
#include "gen/grass.hpp"
#include "gen/river_surface.hpp"
#include "gen/city_ground.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gen {

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kTiles = grid::kCellTiles;                                 
constexpr int kBlocks = 64;                                         
static_assert(int(grid::kCellSize / kGrassPitch + 0.5) == 320);
}              

void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings) {
    const terrain::Island& island = plan.island();
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const double tile = grid::kTileSize, block = grid::kCellSize / kBlocks;

                                                                                           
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

    std::vector<std::pair<glm::dvec2, glm::dvec2>> tracks;
    const auto nearCell = [&](glm::dvec2 lo, glm::dvec2 hi) {
        const double pad = block + town::kTrackHalf;
        return glm::all(glm::greaterThanEqual(hi + pad, origin)) &&
               glm::all(glm::lessThanEqual(lo - pad, origin + grid::kCellSize));
    };
    for (const auto& track : plan.tracks()) {
        if (!nearCell(track.lo, track.hi)) continue;
        for (std::size_t k = 1; k < track.pts.size(); ++k) {
            const auto a = track.pts[k - 1], b = track.pts[k];
            if (nearCell(glm::min(a, b), glm::max(a, b))) tracks.emplace_back(a, b);
        }
    }

                                                                                      
    std::vector<std::uint8_t> mask(kBlocks * kBlocks, 1);
    const CityGround city(plan, cell);
    const auto* trail = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    const double reach = block * 0.75;                                             
    for (int j = 0; j < kBlocks; ++j)
        for (int i = 0; i < kBlocks; ++i) {
            const glm::dvec2 p = origin + (glm::dvec2(i, j) + 0.5) * block;
            std::uint8_t& m = mask[std::size_t(j * kBlocks + i)];
            for (const town::Road* road : roads)
                for (std::size_t k = 1; k < road->pts.size() && m != 0; ++k) {
                    const double d = town::segmentDistance(p, road->pts[k - 1], road->pts[k]) - road->halfCorridor();
                    if (d < -reach) m = 0;
                    else if (d < reach + 0.3) m |= 2;
                }
            if (m != 0 && (city.paved(p) > 0.5f || plan.onRunway(p, reach) || plan.onHarbour(p, reach) || plan.nearRail(p, reach + 6.0))) m = 0;
            if (m == 0 || plan.waterReserved(p)) { m = 0; continue; }
            if (std::any_of(tracks.begin(), tracks.end(), [&](const auto& segment) {
                    return town::segmentDistance(p, segment.first, segment.second) < reach + town::kTrackHalf + kGrassPitch * 0.6;
                })) m |= 4;
            if (!plan.farmland(p, false)) continue;
            const town::Farm f = plan.farmAt(p);
            const auto field = f.fieldOf(p);
            if (town::cropOf(f, field) != town::Crop::Pasture && f.contains(field, p)) m = 0;
        }

    const std::uint64_t seed = plan.seed();
    const int n = 320;
    const glm::ivec2 base = glm::ivec2(cell.x, cell.z) * n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const glm::dvec2 local = (glm::dvec2(i, j) + 0.5) * kGrassPitch;
            const std::uint8_t m = mask[std::size_t(int(local.y / block) * kBlocks + int(local.x / block))];
            if (m == 0) continue;
            Rng r(rng::hash(seed, 0x6A55, base.x + i, base.y + j));
            const glm::dvec2 q = local + glm::dvec2(r.uniform(-0.49f, 0.49f), r.uniform(-0.49f, 0.49f)) * kGrassPitch;
            const glm::dvec2 p = origin + q;
            if (onTrail(trail, p, 1.95)) continue;
            float slope = 0.0f;
            const float y = heightAt(q, slope);
            if (slope > 0.32f || y < 3.4f || y >= terrain::kAlpineGrassLimit) continue;
                                                 
            const double patch = noise::fbm(seed + 0x6A, p / 23.0, 2);
            const float meadow = float(noise::fbm(seed + 0x6B, p / 88.0, 2));
            const float worn = (m & 2) != 0 ? 0.12f : 0.0f;
            const float clumps = float(noise::gradient(seed + 0x6C, p / 4.5));
            if (r.uniform() > std::clamp(.53f + .27f * clumps + float(.23 * patch) + .1f * meadow - worn, .16f, .79f))
                continue;
            if ((m & 2) != 0) {
                bool clear = true;
                for (const town::Road* road : roads)
                    for (std::size_t k = 1; k < road->pts.size() && clear; ++k)
                        clear = town::segmentDistance(p, road->pts[k - 1], road->pts[k]) > road->halfCorridor() + 0.3;
                if (!clear) continue;
            }
            if ((m & 4) != 0) {
                double d = 1e6;
                for (const auto& [a, b] : tracks) d = std::min(d, town::segmentDistance(p, a, b));
                if (d > 0.54 && d < 1.22) continue;                                                               
            }
            const glm::vec2 f(q);
            bool inside = false;
            for (const Placement& b : buildings) {
                const glm::vec2 d = f - b.centre, right(b.forward.y, -b.forward.x);
                const glm::vec2 l(glm::dot(d, right), glm::dot(d, b.forward));
                inside = inside || b.walk.covers(d,.20f) || b.drive.covers(d,.20f) || (glm::all(glm::greaterThan(l, b.footprint.min - 0.3f)) &&
                                    glm::all(glm::lessThan(l, b.footprint.max + 0.3f)));
            }
            if (inside) continue;
            const auto river = island.watershed().sample(p);
            const float damp = river ? riverMoisture(*river, y) : 0.0f;
            if (river && m == 1 && river->signedBankDistance >= 0.0 && river->signedBankDistance < 8.0 &&
                damp > 0.65f && r.chance(std::clamp(float(patch) * 1.6f - 0.03f, 0.0f, 0.63f))) {
                out.push_back({Model::Reeds, {f.x, y, f.y}, r.uniform(0.0f, 2.0f * kPi),
                               r.uniform(0.85f, 1.35f), {1.0f, 1.0f, 1.0f}});
                continue;
            }
            if (river && river->signedBankDistance < 6. && damp > .72f && patch < .43) continue;
            const float dry = std::clamp(float(0.50 - 1.0 * patch) - 0.55f * meadow - 0.70f * damp +
                                         0.7f * slope + r.uniform(-0.15f, 0.15f), 0.0f, 1.0f);
            out.push_back({r.chance(0.5f) ? Model::GrassA : Model::GrassB, {f.x, y, f.y},
                           r.uniform(0.0f, 2.0f * kPi), r.uniform(0.72f, 1.4f) * (1.15f - 0.38f * dry - worn),
                           glm::mix(glm::vec3(0.83f, 1.05f, 0.73f), glm::vec3(1.27f, 1.08f, 0.76f), dry) *
                               r.uniform(0.9f, 1.1f)});
        }
}

}                  
