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

glm::dvec2 joinedBank(glm::dvec2 incoming, glm::dvec2 outgoing, double width) {
    const auto normal = glm::normalize(glm::dvec2(-incoming.y, incoming.x));
    const auto next = glm::normalize(glm::dvec2(-outgoing.y, outgoing.x));
    const auto sum = normal + next;
    const auto bisector = glm::dot(sum, sum) > 0.001 ? glm::normalize(sum) : normal;
    return bisector * (width / std::max(0.65, glm::dot(normal, bisector)));
}

struct ProfileBlock {
    std::size_t first, past;
    double sum, weight;
    double mean() const { return sum / weight; }
};

void fitWaterLevels(std::vector<RiverPoint>& points, const Island& land) {
                                                                             
                                                                            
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
    const double outlet = points.back().surface + grade * distance.back();
    for (const auto& block : blocks)
        for (auto i = block.first; i < block.past; ++i)
            points[i].surface = std::max(outlet, block.mean()) - grade * distance[i];
}

std::optional<RiverSample> sampleReach(const RiverReach& reach, const std::array<glm::dvec2, 2>& edges, glm::dvec2 point) {
    const auto along = reach.to.position - reach.from.position;
    const double length = glm::length(along);
    if (length <= 0.0) return std::nullopt;
    const auto axis = along / length;
    const glm::dvec2 normal(-axis.y, axis.x);
    const auto delta = point - reach.from.position;
    const double y = glm::dot(delta, axis), x = glm::dot(delta, normal);
    double arc = y;
    // Undo the mitre's longitudinal displacement before sampling its bank and bed.
    for (int k = 0; k < 2; ++k) {
        const auto edge = glm::mix(edges[0], edges[1], std::clamp(arc / length, 0.0, 1.0));
        arc = y - glm::dot(edge, axis) * x / std::max(0.1, glm::dot(edge, normal));
    }
    const double t = std::clamp(arc / length, 0.0, 1.0);
    const auto edge = glm::mix(edges[0], edges[1], t);
    const double width = glm::dot(edge, normal);
    const double overflow = std::abs(arc - t * length);
    const double distance = glm::length(glm::dvec2(x, overflow)) - width;
    if (distance >= Watershed::kMaxBankReach) return std::nullopt;
    return RiverSample{reach.id, glm::mix(reach.from.surface, reach.to.surface, t), distance,
                       Watershed::channelDepth(reach.kind, width, distance), width, axis};
}

}              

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
    banks_.resize(reaches_.size());
    for (std::size_t i = 0; i < reaches_.size(); ++i) {
        const auto& r = reaches_[i];
        const auto axis = r.to.position - r.from.position;
        if (glm::dot(axis, axis) <= 1e-8) continue;
        const auto incoming = [&](glm::dvec2 p) {
            for (const auto j : reachesNear(p)) {
                const auto& other = reaches_[j];
                if (other.kind == r.kind && other.to.position == p && other.from.position != p)
                    return other.to.position - other.from.position;
            }
            return axis;
        };
        auto after = axis;
        if (incoming(r.to.position) == axis)
            for (const auto j : reachesNear(r.to.position)) {
                const auto& other = reaches_[j];
                if (other.kind != r.kind || other.from.position != r.to.position || other.from.position == other.to.position) continue;
                after = other.to.position - other.from.position;
                break;
            }
        banks_[i] = {joinedBank(incoming(r.from.position), axis, r.from.halfWidth), joinedBank(axis, after, r.to.halfWidth)};
    }
}

std::span<const std::size_t> Watershed::reachesNear(glm::dvec2 point) const {
    if (reaches_.empty() || glm::any(glm::lessThan(point, lo_)) || glm::any(glm::greaterThan(point, hi_))) return {};
    const auto p = bucket(point);
    const auto it = index_.find(grid::pack(p.x, p.y));
    return it == index_.end() ? std::span<const std::size_t>() : it->second;
}

glm::dvec2 Watershed::bankOffset(std::size_t reach, double t) const {
    return glm::mix(banks_[reach][0], banks_[reach][1], t);
}

double Watershed::channelDepth(Watercourse kind, double width, double signedBankDistance) {
    const double scale = kind == Watercourse::Wetland ? 0.32 : 1.0;
    return scale * (0.65 + 0.045 * width) * glm::smoothstep(0.0, 0.6 * width, -signedBankDistance);
}

std::optional<RiverSample> Watershed::sample(glm::dvec2 point) const {
    std::optional<RiverSample> best;
    for (const auto i : reachesNear(point)) {
        const auto hit = sampleReach(reaches_[i], banks_[i], point);
        if (!hit) continue;
        if (!best || hit->signedBankDistance < best->signedBankDistance) best = hit;
    }
    return best;
}

double Watershed::shapeGround(glm::dvec2 point, double original) const {
    double weightedBank = 0.0, sum = 0.0, influence = 0.0;
    double wetBed = std::numeric_limits<double>::infinity();
    for (const auto i : reachesNear(point)) {
        const auto hit = sampleReach(reaches_[i], banks_[i], point);
        if (!hit) continue;
                                                                            
                                                                               
        const double bank = hit->signedBankDistance;
        const double reach = std::min(kMaxBankReach, 26.0 + 1.6 * hit->halfWidth);
        const double blend = 1.0 - glm::smoothstep(0.0, reach, bank);
        const double profile = hit->surface - hit->depth + 0.19 * std::max(bank, 0.0);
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

namespace {

struct DrainageGrid {
    static constexpr int side = 169;
    glm::dvec2 centre;
    double step;
    std::vector<float> heights;
    town::Drainage flow;

    glm::dvec2 at(std::size_t i) const {
        return centre + (glm::dvec2(i % side, i / side) - double(side / 2)) * step;
    }
};

struct Candidate {
    double score;
    std::vector<std::size_t> route;
};

std::vector<Candidate> coastalRoutes(const DrainageGrid& grid) {
    const auto& heights = grid.heights;
    const auto& flow = grid.flow;
    std::vector<Candidate> candidates;
    for (std::size_t source = 0; source < heights.size(); ++source) {
        if (heights[source] < 60.0f || heights[source] > 420.0f || flow.catchment[source] < 3 ||
            flow.catchment[source] > 18 || glm::length(grid.at(source)) < 11000.0) continue;
        std::vector<std::size_t> route;
        auto i = source;
        double climb = 0.0;
        for (; i != town::Drainage::kOutlet && heights[i] > 0.0f && route.size() < 100; i = flow.downstream[i]) {
            if (glm::length(grid.at(i)) < 11000.0 || flow.spill[i] - heights[i] > 11.0f) break;
            if (!route.empty()) climb += std::max(0.0f, heights[i] - heights[route.back()]);
            route.push_back(i);
        }
        if (i == town::Drainage::kOutlet || heights[i] > 0.0f || route.size() < 18 || climb > 24.0) continue;
        const double score = double(route.size()) + 8.0 * std::log(double(flow.catchment[route.back()])) - 2.0 * climb;
        route.push_back(i);
        candidates.push_back({score, std::move(route)});
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a.score > b.score; });
    return candidates;
}

std::optional<RiverPoint> seaOutlet(const Island& land, glm::dvec2 from, glm::dvec2 to, double width) {
    if (land.shore(from) <= 0.0) return std::nullopt;
    const auto direction = glm::normalize(to - from);
    const int steps = std::max(1, int(std::ceil(glm::distance(from, to) / 16.0)));
    auto dry = from;
    // A coastal grid segment can cross water and land more than once.
    for (int k = 1; k <= steps; ++k) {
        auto wet = glm::mix(from, to, double(k) / steps);
        if (land.shore(wet) > 0.0) {
            dry = wet;
            continue;
        }
        for (int i = 0; i < 18; ++i) {
            const auto mid = glm::mix(dry, wet, 0.5);
            (land.shore(mid) > 0.0 ? dry : wet) = mid;
        }
        const auto sea = wet + 18.0 * direction;
        return RiverPoint{land.shore(sea) < 0.0 ? sea : wet, 0.0, width};
    }
    return std::nullopt;
}

void addChannel(std::vector<RiverReach>& network, std::vector<std::optional<RiverPoint>>& joins,
                const Island& land, const DrainageGrid& grid, std::span<const std::size_t> route, RiverPoint outlet) {
    const bool mainChannel = network.empty();
    const auto& heights = grid.heights;
    const auto& flow = grid.flow;
    std::vector<RiverPoint> nodes(route.size());
    nodes.back() = outlet;
    for (std::size_t k = nodes.size() - 1; k-- > 0;) {
        const auto p = grid.at(route[k]);
        const double width = std::clamp(4.0 + 1.45 * std::sqrt(double(flow.catchment[route[k]])), 7.0, outlet.halfWidth);
        const double distance = glm::distance(p, nodes[k + 1].position);
        const double height = std::max(nodes[k + 1].surface + distance * 0.00055, double(heights[route[k]]) - 0.7);
        nodes[k] = {p, height, width};
    }

    std::vector<RiverReach> river;
                                                                              
                                                                               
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
        append(interpolate(nodes[k - 1], nodes[k], 0.86), route[k], 0);
        append(interpolate(nodes[k], nodes[k + 1], 0.14), route[k], 1);
    }
    append(nodes.back(), route.back(), 2);
    std::vector<RiverPoint> refined{river.front().from};
    std::vector<std::uint64_t> ids;
    double arc = 0.0;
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
                const double grade = std::abs(r.from.surface - r.to.surface) / length;
                const double room = mainChannel ? 0.0 : 1.0 - glm::smoothstep(0.005, 0.035, grade);
                const double swing = 15.0 * room * std::sin((arc + t * length) / 170.0);
                double bestHeight = land.height(centre) + 0.06 * std::abs(swing);
                for (const double offset : {-36.0, -24.0, -12.0, 12.0, 24.0, 36.0}) {
                    if (std::abs(offset) > 24.0 + 12.0 * room) continue;
                    const auto q = centre + side * offset;
                    const double score = land.height(q) + 0.05 * std::abs(offset) + 0.06 * room * std::abs(offset - swing);
                    if (score < bestHeight) bestHeight = score, p.position = q;
                }
            }
            refined.push_back(p);
            ids.push_back(rng::hash(r.id, k));
        }
        arc += length;
    }
    fitWaterLevels(refined, land);
    for (std::size_t i = 1; i < refined.size(); ++i)
        network.push_back({ids[i - 1], refined[i - 1], refined[i]});

    // Attach tributaries to a vertex of the rounded channel and reuse its exact water level.
    std::size_t nearest = 0;
    for (std::size_t k = 0; k + 1 < route.size(); ++k) {
        const auto p = grid.at(route[k]);
        while (nearest + 2 < refined.size() &&
               glm::distance(p, refined[nearest + 1].position) < glm::distance(p, refined[nearest].position)) ++nearest;
        joins[route[k]] = refined[nearest];
    }
}

} // namespace

Watershed buildWatershed(const Island& land) {
    constexpr int side = DrainageGrid::side;
    DrainageGrid grid{land.mainCentre(), 2.64 * land.mainlandRadius() / (side - 1),
                      std::vector<float>(std::size_t(side) * side), {}};
    for (std::size_t i = 0; i < grid.heights.size(); ++i) grid.heights[i] = float(land.height(grid.at(i)));
    grid.flow = town::drainHeightfield({side, side}, grid.heights);
    const auto candidates = coastalRoutes(grid);
    std::vector<RiverReach> reaches;
    std::vector<std::optional<RiverPoint>> joins(grid.heights.size());
    std::vector<glm::dvec2> mouths;
    std::size_t tributaries = 0;
    for (const auto& candidate : candidates) {
        auto route = std::span(candidate.route);
        const auto shared = std::find_if(route.begin(), route.end() - 1, [&](auto cell) { return joins[cell].has_value(); });
        if (shared != route.end() - 1) {
            const auto length = std::size_t(shared - route.begin());
            if (length < 8 || tributaries >= 10 || grid.heights[route.front()] < joins[*shared]->surface + 3.0) continue;
            addChannel(reaches, joins, land, grid, route.first(length + 1), *joins[*shared]);
            ++tributaries;
            continue;
        }
        if (mouths.size() >= 5) continue;
        const double area = double(grid.flow.catchment[route[route.size() - 2]]);
        const double width = reaches.empty() ? 24.0 : std::clamp(4.0 + 1.45 * std::sqrt(area), 7.0, 24.0);
        std::optional<RiverPoint> outlet;
        std::size_t end = 1;
        for (; end < route.size() && !outlet; ++end)
            outlet = seaOutlet(land, grid.at(route[end - 1]), grid.at(route[end]), width);
        if (!outlet || std::any_of(mouths.begin(), mouths.end(), [&](auto at) { return glm::distance(at, outlet->position) < 4200.0; })) continue;
        addChannel(reaches, joins, land, grid, route.first(end), *outlet);
        mouths.push_back(outlet->position);
    }
    return Watershed(std::move(reaches));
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

}                      
