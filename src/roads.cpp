#include "roads.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace town {
namespace {

constexpr double kPi = 3.14159265358979323846;

struct GridStyle {
    glm::dvec2 pitch;
    double width, sidewalk;
};
// Downtown, Office, Residential, Industrial: block pitch along u and v, street widths.
constexpr GridStyle kStyles[4] = {{{96.0, 96.0}, 14.0, 3.0},
                                  {{110.0, 110.0}, 12.0, 3.0},
                                  {{120.0, 64.0}, 9.0, 2.0},
                                  {{150.0, 150.0}, 12.0, 2.0}};

double segmentDistance(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-12), 0.0, 1.0);
    return glm::length(p - (a + ab * t));
}

// Keeps only the largest connected set of streets (and the nodes on it).
void keepLargestPiece(StreetGrid& g) {
    const int side = 2 * g.n + 1;
    std::vector<int> comp(g.bits.size(), -1);
    std::vector<int> sizes;
    std::vector<int> stack;
    const auto idx = [&](int i, int j) { return (j + g.n) * side + (i + g.n); };
    for (int j = -g.n; j <= g.n; ++j)
        for (int i = -g.n; i <= g.n; ++i) {
            if (!g.node(i, j) || comp[std::size_t(idx(i, j))] >= 0) continue;
            const int id = int(sizes.size());
            int count = 0;
            stack.push_back(idx(i, j));
            comp[std::size_t(idx(i, j))] = id;
            while (!stack.empty()) {
                const int k = stack.back();
                stack.pop_back();
                ++count;
                const int ci = k % side - g.n, cj = k / side - g.n;
                const auto visit = [&](bool linked, int ni, int nj) {
                    if (!linked || comp[std::size_t(idx(ni, nj))] >= 0) return;
                    comp[std::size_t(idx(ni, nj))] = id;
                    stack.push_back(idx(ni, nj));
                };
                visit(g.streetU(ci, cj), ci + 1, cj);
                visit(g.streetV(ci, cj), ci, cj + 1);
                visit(g.streetU(ci - 1, cj), ci - 1, cj);
                visit(g.streetV(ci, cj - 1), ci, cj - 1);
            }
            sizes.push_back(count);
        }
    if (sizes.empty()) return;
    const int best = int(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());
    for (std::size_t k = 0; k < g.bits.size(); ++k)
        if (comp[k] != best || sizes[std::size_t(best)] < 2) g.bits[k] = 0;
}

StreetGrid buildGrid(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                     int hood) {
    const Neighbourhood& h = hoods[std::size_t(hood)];
    const GridStyle& s = kStyles[std::size_t(h.zone)];
    StreetGrid g;
    g.hood = hood;
    g.u = h.u(), g.v = h.v(), g.pitch = s.pitch;
    g.width = s.width, g.sidewalk = s.sidewalk;
    g.origin = h.centre - 0.5 * s.pitch.x * g.u - 0.5 * s.pitch.y * g.v;  // a block on the centre
    g.n = int(std::ceil(h.reach * 1.35 / std::min(s.pitch.x, s.pitch.y)));
    g.bits.assign(std::size_t((2 * g.n + 1) * (2 * g.n + 1)), 0);
    const auto ok = [&](glm::dvec2 p) {
        const Region r = regionAt(island, hoods, p);
        return r.hood == hood && !r.green &&
               (hood != 0 || glm::length(p - grid::kTownCentre) >= kPlazaClear);
    };
    const auto bit = [&](int i, int j) -> std::uint8_t& {
        return g.bits[std::size_t((j + g.n) * (2 * g.n + 1) + (i + g.n))];
    };
    for (int j = -g.n; j <= g.n; ++j)
        for (int i = -g.n; i <= g.n; ++i)
            if (ok(g.pos(i, j))) bit(i, j) = StreetGrid::kNode;
    for (int j = -g.n; j <= g.n; ++j)
        for (int i = -g.n; i <= g.n; ++i) {
            if (!g.node(i, j)) continue;
            if (g.node(i + 1, j) && ok(g.pos(i + 0.5, j))) bit(i, j) |= StreetGrid::kStreetU;
            if (g.node(i, j + 1) && ok(g.pos(i, j + 0.5))) bit(i, j) |= StreetGrid::kStreetV;
        }
    keepLargestPiece(g);
    return g;
}

// Nearest street-connected node of the grid to p.
glm::dvec2 nearestNode(const StreetGrid& g, glm::dvec2 p) {
    glm::dvec2 best = g.pos(0, 0);
    double bestD = std::numeric_limits<double>::max();
    for (int j = -g.n; j <= g.n; ++j)
        for (int i = -g.n; i <= g.n; ++i)
            if (g.node(i, j) && glm::length(g.pos(i, j) - p) < bestD)
                bestD = glm::length(g.pos(i, j) - p), best = g.pos(i, j);
    return best;
}

glm::dvec2 nearestPoint(const std::vector<glm::dvec2>& pts, glm::dvec2 p) {
    return *std::min_element(pts.begin(), pts.end(), [&](glm::dvec2 a, glm::dvec2 b) {
        return glm::length(a - p) < glm::length(b - p);
    });
}

// Arc round downtown, open towards the beach; both ends run straight on down to the shore.
Road ringRoad(const terrain::Island& island) {
    Road ring{RoadKind::Ring, kRingWidth, {}};
    const glm::dvec2 b = island.beachDir();
    const double base = std::atan2(b.y, b.x);
    for (int k = 0; k <= 18; ++k) {
        const double a = base + (45.0 + 15.0 * k) * kPi / 180.0;
        ring.pts.push_back(grid::kTownCentre + kRingRadius * glm::dvec2(std::cos(a), std::sin(a)));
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
    std::vector<int> gridOf(hoods.size(), -1);
    for (int h = 0; h < int(hoods.size()); ++h) {
        StreetGrid g = buildGrid(island, hoods, h);
        if (std::none_of(g.bits.begin(), g.bits.end(), [](std::uint8_t b) { return b != 0; }))
            continue;
        gridOf[std::size_t(h)] = int(net.grids.size());
        net.grids.push_back(std::move(g));
    }
    net.roads.push_back(ringRoad(island));
    const std::vector<glm::dvec2> ring = net.roads[0].pts;  // a copy: roads grows below
    if (gridOf[0] < 0) return net;  // no downtown streets: nothing to join

    // Spokes from the ring's inland side and its two flanks into downtown.
    for (const std::size_t k : {4u, 10u, 16u})
        net.roads.push_back({RoadKind::Arterial, kArterialWidth,
                             {ring[k], nearestNode(net.grids[std::size_t(gridOf[0])], ring[k])}});

    // Arterials along a minimum spanning tree (Prim) of the neighbourhoods that have streets.
    const auto endpoint = [&](int h, glm::dvec2 toward) {
        return h == 0 ? nearestPoint(ring, toward)
                      : nearestNode(net.grids[std::size_t(gridOf[std::size_t(h)])], toward);
    };
    std::vector<int> joined{0};
    std::vector<int> waiting;
    for (int h = 1; h < int(hoods.size()); ++h)
        if (gridOf[std::size_t(h)] >= 0) waiting.push_back(h);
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
        net.roads.push_back({RoadKind::Arterial, kArterialWidth, {a, (a + b) * 0.5 + side, b}});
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
    for (const StreetGrid& g : net.grids)
        for (int j = -g.n; j <= g.n; ++j)
            for (int i = -g.n; i <= g.n; ++i) {
                if (g.streetU(i, j)) out.push_back({g.pos(i, j), g.pos(i + 1, j), g.width, RoadKind::Street});
                if (g.streetV(i, j)) out.push_back({g.pos(i, j), g.pos(i, j + 1), g.width, RoadKind::Street});
            }
    return out;
}

double distanceToMainRoad(const RoadNet& net, glm::dvec2 p) {
    double d = std::numeric_limits<double>::max();
    for (const Road& r : net.roads)
        for (std::size_t i = 1; i < r.pts.size(); ++i)
            d = std::min(d, segmentDistance(p, r.pts[i - 1], r.pts[i]));
    return d;
}

}  // namespace town
