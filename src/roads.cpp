#include "roads.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;

glm::dvec2 nearestPoint(const std::vector<glm::dvec2>& pts, glm::dvec2 p) {
    return *std::min_element(pts.begin(), pts.end(), [&](glm::dvec2 a, glm::dvec2 b) {
        return glm::length(a - p) < glm::length(b - p);
    });
}

// Arc round downtown, open towards the beach (45°..315° from the beach direction, a point
// every kRingStep); the radius wanders with 1D noise along the arc so the road bends in and
// out. Both ends run straight on down to the shore.
constexpr double kRingStep = 7.5;  // degrees between ring points

Road ringRoad(const terrain::Island& island) {
    Road ring{RoadKind::Ring, kRingWidth, 0.0, -1, false, {}};
    const glm::dvec2 b = island.beachDir();
    const double base = std::atan2(b.y, b.x);
    const std::uint64_t seed = rng::hash(island.seed(), 0x2146);
    const double mid = 0.5 * (kRingMinRadius + kRingMaxRadius);
    const double swing = 0.5 * (kRingMaxRadius - kRingMinRadius);
    for (double deg = 45.0; deg <= 315.0 + 1e-9; deg += kRingStep) {
        const double a = base + deg * kPi / 180.0;
        // ~2.5 bends over the arc; amplified, then clamped to the band.
        const double n = 1.8 * noise::fbm(seed, glm::dvec2(deg / 110.0, 0.37), 2);
        const double radius = mid + swing * std::clamp(n, -1.0, 1.0);
        ring.pts.push_back(grid::kTownCentre + radius * glm::dvec2(std::cos(a), std::sin(a)));
    }
    const auto toShore = [&](glm::dvec2 p) {
        double d = 0.0;
        while (d < 1500.0 && island.shore(p + b * (d + 10.0)) > 90.0) d += 10.0;
        return p + b * d;
    };
    ring.pts.insert(ring.pts.begin(), toShore(ring.pts.front()));
    ring.pts.push_back(toShore(ring.pts.back()));
    return ring;
}

}  // namespace

RoadNet buildRoads(const terrain::Island& island, const std::vector<Neighbourhood>& hoods) {
    RoadNet net;
    net.roads.push_back(ringRoad(island));
    const std::vector<glm::dvec2> ring = net.roads[0].pts;  // a copy: roads grows below
    // Each neighbourhood's street vertices (arterials end on them, so junctions are shared).
    std::vector<std::vector<glm::dvec2>> verts(hoods.size());
    for (int h = 0; h < int(hoods.size()); ++h)
        for (Road& r : buildStreets(island, hoods, h)) {
            verts[std::size_t(h)].insert(verts[std::size_t(h)].end(), r.pts.begin(), r.pts.end());
            net.roads.push_back(std::move(r));
        }
    if (verts[0].empty()) return net;  // no downtown streets: nothing to join

    // Spokes from the ring's inland side and its two flanks into downtown.
    for (const double deg : {90.0, 180.0, 270.0}) {  // ring.pts[0] is the shore end
        const std::size_t k = 1 + std::size_t(std::lround((deg - 45.0) / kRingStep));
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false,
                             {ring[k], nearestPoint(verts[0], ring[k])}});
    }

    // Arterials along a minimum spanning tree (Prim) of the neighbourhoods that have streets.
    const auto endpoint = [&](int h, glm::dvec2 toward) {
        return nearestPoint(h == 0 ? ring : verts[std::size_t(h)], toward);
    };
    std::vector<int> joined{0};
    std::vector<int> waiting;
    for (int h = 1; h < int(hoods.size()); ++h)
        if (!verts[std::size_t(h)].empty()) waiting.push_back(h);
    while (!waiting.empty()) {
        double best = std::numeric_limits<double>::max();
        std::size_t bw = 0;
        int bj = 0;
        for (std::size_t w = 0; w < waiting.size(); ++w)
            for (const int j : joined) {
                const double d = glm::length(hoods[std::size_t(waiting[w])].centre -
                                             hoods[std::size_t(j)].centre);
                if (d < best) best = d, bw = w, bj = j;
            }
        const int h = waiting[bw];
        const glm::dvec2 a = endpoint(bj, hoods[std::size_t(h)].centre);
        const glm::dvec2 b = endpoint(h, hoods[std::size_t(bj)].centre);
        Rng r(rng::hash(island.seed(), 0xA27E, h, bj));
        const glm::dvec2 side = glm::dvec2(a.y - b.y, b.x - a.x) * double(r.uniform(-0.12f, 0.12f));
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, 0.0, -1, false, {a, (a + b) * 0.5 + side, b}});
        joined.push_back(h);
        waiting.erase(waiting.begin() + std::ptrdiff_t(bw));
    }
    return net;
}

std::vector<Segment> segments(const RoadNet& net) {
    std::vector<Segment> out;
    for (const Road& r : net.roads)
        for (std::size_t i = 1; i < r.pts.size(); ++i)
            out.push_back({r.pts[i - 1], r.pts[i], r.width, r.kind});
    return out;
}

double distanceToMainRoad(const RoadNet& net, glm::dvec2 p) {
    double d = std::numeric_limits<double>::max();
    for (const Road& r : net.roads)
        for (std::size_t i = 1; r.hood < 0 && i < r.pts.size(); ++i)
            d = std::min(d, segmentDistance(p, r.pts[i - 1], r.pts[i]));
    return d;
}

}  // namespace town
