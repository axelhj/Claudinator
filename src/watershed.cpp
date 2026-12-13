#include "watershed.hpp"

#include "drainage.hpp"
#include "grid.hpp"
#include "rng.hpp"
#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace terrain {
namespace {

glm::ivec2 bucket(glm::dvec2 position) {
    return glm::ivec2(glm::floor(position / Watershed::kLookupPitch));
}

double bedDepth(double halfWidth) {
    return 0.65 + 0.045 * halfWidth;
}

struct ProfileBlock {
    std::size_t first, past;
    double sum, weight;
    double mean() const { return sum / weight; }
};

void fitWaterLevels(std::vector<RiverPoint>& points, const Island& land) {
    // Pool ascending stretches into a single grade. This balances excavation
    // and fill rather than backing water up to the highest downstream bank.
    constexpr double grade = 0.00055;
    std::vector<double> distance(points.size());
    std::vector<ProfileBlock> blocks;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const double segment = glm::distance(points[i].position, points[i + 1].position);
        distance[i + 1] = distance[i] + segment;
        const double target = land.height(points[i].position) - 0.65 + grade * distance[i];
        blocks.push_back({i, i + 1, target * segment, segment});
        while (blocks.size() > 1 && blocks[blocks.size() - 2].mean() < blocks.back().mean()) {
            const auto upper = blocks.back();
            blocks.pop_back();
            auto& lower = blocks.back();
            lower.past = upper.past;
            lower.sum += upper.sum;
            lower.weight += upper.weight;
        }
    }
    const double outlet = grade * distance.back();
    for (const auto& block : blocks)
        for (auto i = block.first; i < block.past; ++i)
            points[i].surface = std::max(outlet, block.mean()) - grade * distance[i];
    points.back().surface = 0.0;
}

std::optional<RiverSample> sampleReach(const RiverReach& reach, glm::dvec2 point) {
    const auto along = reach.to.position - reach.from.position;
    const double length2 = glm::dot(along, along);
    if (length2 <= 0.0) return std::nullopt;
    const double t = std::clamp(glm::dot(point - reach.from.position, along) / length2, 0.0, 1.0);
    const double halfWidth = glm::mix(reach.from.halfWidth, reach.to.halfWidth, t);
    const double distance = glm::distance(point, reach.from.position + t * along) - halfWidth;
    if (distance >= Watershed::kMaxBankReach) return std::nullopt;
    const double scale = reach.kind == Watercourse::Wetland ? 0.32 : 1.0;
    const double depth = scale * bedDepth(halfWidth) * glm::smoothstep(0.0, 0.6 * halfWidth, -distance);
    return RiverSample{reach.id, glm::mix(reach.from.surface, reach.to.surface, t), distance, depth,
                       halfWidth, along / std::sqrt(length2)};
}

}  // namespace

Watershed::Watershed(std::vector<RiverReach> reaches) : reaches_(std::move(reaches)) {
    for (std::size_t i = 0; i < reaches_.size(); ++i) {
        const auto& r = reaches_[i];
        const double radius = std::max(r.from.halfWidth, r.to.halfWidth) + kMaxBankReach;
        const auto low = glm::min(r.from.position, r.to.position) - radius;
        const auto high = glm::max(r.from.position, r.to.position) + radius;
        lo_ = i == 0 ? low : glm::min(lo_, low);
        hi_ = i == 0 ? high : glm::max(hi_, high);
        const auto lo = bucket(low), hi = bucket(high);
        for (int z = lo.y; z <= hi.y; ++z)
            for (int x = lo.x; x <= hi.x; ++x) index_[grid::pack(x, z)].push_back(i);
    }
}

std::span<const std::size_t> Watershed::reachesNear(glm::dvec2 point) const {
    if (reaches_.empty() || glm::any(glm::lessThan(point, lo_)) || glm::any(glm::greaterThan(point, hi_))) return {};
    const auto p = bucket(point);
    const auto it = index_.find(grid::pack(p.x, p.y));
    return it == index_.end() ? std::span<const std::size_t>() : it->second;
}

std::optional<RiverSample> Watershed::sample(glm::dvec2 point) const {
    std::optional<RiverSample> best;
    for (const auto i : reachesNear(point)) {
        const auto hit = sampleReach(reaches_[i], point);
        if (!hit) continue;
        if (!best || hit->signedBankDistance < best->signedBankDistance) best = hit;
    }
    return best;
}

double Watershed::shapeGround(glm::dvec2 point, double original) const {
    double weightedBank = 0.0, sum = 0.0, influence = 0.0;
    double wetBed = std::numeric_limits<double>::infinity();
    for (const auto i : reachesNear(point)) {
        const auto hit = sampleReach(reaches_[i], point);
        if (!hit) continue;
        // Leave a shallow gravel shelf beside the visible channel. It gives
        // the terrain lattice room to sample below the water along both banks.
        const double bank = hit->signedBankDistance - 6.0;
        const double reach = std::min(kMaxBankReach - 6.0, 26.0 + 1.6 * hit->halfWidth);
        const double blend = 1.0 - glm::smoothstep(0.0, reach, bank);
        const double profile = hit->surface - std::max(0.48, hit->depth) + 0.19 * std::max(bank, 0.0);
        if (bank <= 0.0) wetBed = std::min(wetBed, profile);
        const double weight = blend * blend / (2.0 + std::max(bank, 0.0));
        weightedBank += weight * profile;
        sum += weight;
        influence = std::max(influence, blend);
    }
    if (sum <= 0.0) return original;
    const double shaped = std::min(wetBed, glm::mix(original, weightedBank / sum, influence));
    return original <= 0.0 ? std::min(original, shaped) : shaped;
}

Watershed buildWatershed(const Island& land) {
    constexpr int side = 169;
    const double step = 2.64 * land.mainlandRadius() / (side - 1);
    const auto at = [&](std::size_t i) {
        return land.mainCentre() + (glm::dvec2(i % side, i / side) - double(side / 2)) * step;
    };
    std::vector<float> heights(std::size_t(side) * side);
    for (std::size_t i = 0; i < heights.size(); ++i) heights[i] = float(land.height(at(i)));
    const auto flow = town::drainHeightfield({side, side}, heights);
    std::vector<std::size_t> best;
    double bestScore = -std::numeric_limits<double>::infinity();
    for (std::size_t source = 0; source < heights.size(); ++source) {
        if (heights[source] < 60.0f || heights[source] > 420.0f ||
            flow.catchment[source] < 3 || flow.catchment[source] > 18 || glm::length(at(source)) < 11000.0)
            continue;
        std::vector<std::size_t> route;
        auto i = source;
        double climb = 0.0;
        for (; i != town::Drainage::kOutlet && heights[i] > 0.0f && route.size() < 100; i = flow.downstream[i]) {
            if (glm::length(at(i)) < 11000.0) break;
            if (!route.empty()) climb += std::max(0.0f, heights[i] - heights[route.back()]);
            route.push_back(i);
        }
        if (i == town::Drainage::kOutlet || heights[i] > 0.0f || route.size() < 18 || climb > 24.0) continue;
        const double score = double(route.size()) + 8.0 * std::log(double(flow.catchment[route.back()])) - 2.0 * climb;
        if (score <= bestScore) continue;
        bestScore = score;
        route.push_back(i);
        best = std::move(route);
    }
    if (best.empty()) return Watershed{};

    // The outlet is the shared sea datum. Work upstream to give even the
    // flattest reach a downstream grade and carry flow into the estuary.
    const std::size_t n = best.size();
    std::vector<RiverPoint> nodes(n);
    auto dry = at(best[n - 2]), wet = at(best.back());
    for (int k = 0; k < 18; ++k) {
        const auto mid = glm::mix(dry, wet, 0.5);
        (land.shore(mid) > 0.0 ? dry : wet) = mid;
    }
    const auto outletDirection = glm::normalize(at(best.back()) - at(best[n - 2]));
    nodes.back() = {wet + 18.0 * outletDirection, 0.0, 24.0};
    for (std::size_t k = n - 1; k-- > 0;) {
        const auto p = at(best[k]);
        const double width = std::clamp(4.0 + 1.45 * std::sqrt(double(flow.catchment[best[k]])), 7.0, 24.0);
        const double distance = glm::distance(p, nodes[k + 1].position);
        const double height = std::max(nodes[k + 1].surface + distance * 0.00055, double(heights[best[k]]) - 0.7);
        nodes[k] = {p, height, width};
    }

    std::vector<RiverReach> river;
    // Cut the corners of the coarse drainage path without changing its outlet
    // or the order of water levels. Consecutive reaches literally share nodes.
    const auto interpolate = [](const RiverPoint& a, const RiverPoint& b, double t) {
        return RiverPoint{glm::mix(a.position, b.position, t), glm::mix(a.surface, b.surface, t),
                          a.halfWidth + t * (b.halfWidth - a.halfWidth)};
    };
    auto previous = nodes.front();
    const auto append = [&](const RiverPoint& next, std::size_t key, int section) {
        river.push_back({rng::hash(land.seed(), 0x99C, key, section), previous, next});
        previous = next;
    };
    for (std::size_t k = 1; k + 1 < nodes.size(); ++k) {
        append(interpolate(nodes[k - 1], nodes[k], 0.86), best[k], 0);
        append(interpolate(nodes[k], nodes[k + 1], 0.14), best[k], 1);
    }
    append(nodes.back(), best.back(), 2);
    std::vector<RiverPoint> refined{river.front().from};
    std::vector<std::uint64_t> ids;
    for (const auto& r : river) {
        const auto axis = r.to.position - r.from.position;
        const double length = glm::length(axis);
        const glm::dvec2 side(-axis.y / length, axis.x / length);
        const int parts = std::max(1, int(std::ceil(length / 106.0)));
        for (int k = 1; k <= parts; ++k) {
            const double t = double(k) / parts;
            RiverPoint p = interpolate(r.from, r.to, t);
            if (k < parts && land.shore(p.position) > 160.0) {
                const auto centre = p.position;
                double bestHeight = land.height(centre);
                for (const double offset : {-24.0, -12.0, 12.0, 24.0}) {
                    const auto q = centre + side * offset;
                    const double score = land.height(q) + 0.05 * std::abs(offset);
                    if (score < bestHeight) bestHeight = score, p.position = q;
                }
            }
            refined.push_back(p);
            ids.push_back(rng::hash(r.id, k));
        }
    }
    fitWaterLevels(refined, land);
    river.clear();
    for (std::size_t i = 1; i < refined.size(); ++i)
        river.push_back({ids[i - 1], refined[i - 1], refined[i]});
    return Watershed(std::move(river));
}

Watershed addInlandWater(const Island& land) {
    const auto main = land.watershed().reaches();
    std::vector<RiverReach> reaches(main.begin(), main.end());
    if (const auto& lake = land.inlandLake(); lake && lake->outflow.size() > 1) {
        RiverPoint from{lake->outflow.front(), lake->surface, 3.8};
        for (std::size_t i = 1; i < lake->outflow.size(); ++i) {
            const auto at = lake->outflow[i];
            const double length = glm::distance(at, from.position);
            const auto receiving = land.watershed().sample(at);
            const bool joins = receiving && receiving->signedBankDistance <= 0.0 && receiving->surface < from.surface;
            const double height = joins ? receiving->surface : std::min(from.surface - 0.001 * length, land.height(at) - 0.25);
            if (height <= 0.0) break;
            const RiverPoint to{at, height, std::min(5.5, 3.8 + 0.11 * double(i))};
            const auto key = grid::cellAt(at.x, at.y);
            reaches.push_back({rng::hash(land.seed(), 0x99C1, key.x, key.z, i), from, to, Watercourse::LakeOutlet});
            from = to;
            if (joins) break;
        }
    }

    // Shallow side pools keep their sill at the connected reach's elevation.
    // Only low-gradient floodplains with room beside the channel take one.
    std::size_t pools = 0, last = 0;
    for (std::size_t i = main.size() / 2; i < main.size() && pools < 4; ++i) {
        if (pools > 0 && i < last + 8) continue;
        const auto& r = main[i];
        const auto along = r.to.position - r.from.position;
        const double length = glm::length(along);
        if (length < 70.0 || (r.from.surface - r.to.surface) / length > 0.008) continue;
        const auto centre = glm::mix(r.from.position, r.to.position, 0.5);
        const double surface = glm::mix(r.from.surface, r.to.surface, 0.5);
        if (surface < 3.0 || surface > 65.0) continue;
        const double width = glm::mix(r.from.halfWidth, r.to.halfWidth, 0.5);
        const glm::dvec2 side(-along.y / length, along.x / length);
        const auto p = centre + side * (width + 26.0);
        const auto q = centre - side * (width + 26.0);
        const double hp = land.height(p), hq = land.height(q);
        const auto bank = hp < hq ? p : q;
        const double floor = std::min(hp, hq);
        if (floor < surface - 1.0 || floor > surface + 3.8 || land.lakeDepth(bank) > 0.0) continue;
        reaches.push_back({rng::hash(land.seed(), 0x99C2, r.id), {centre, surface, 6.5},
                           {bank, surface, 17.0}, Watercourse::Wetland});
        last = i;
        ++pools;
    }
    return Watershed(std::move(reaches));
}

}  // namespace terrain
