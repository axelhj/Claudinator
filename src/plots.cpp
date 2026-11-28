#include "plots.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace town {
namespace {

constexpr double kBucket = 64.0;  // m, spatial hash for roads and plots
constexpr double kVerge = 2.0;    // m of grass between a main road and its plots

// Per zone (Downtown, Office, Residential, Industrial): plot width and depth ranges, the chance
// two neighbours touch, the gap otherwise, and the chance a stretch stays an empty lot.
struct Frontage {
    double w0, w1, d0, d1;
    float touch;
    double gap0, gap1;
    float empty;
};
constexpr Frontage kFrontage[4] = {{18.0, 34.0, 20.0, 34.0, 0.8f, 1.0, 4.0, 0.05f},
                                   {35.0, 70.0, 35.0, 58.0, 0.2f, 4.0, 16.0, 0.15f},
                                   {16.0, 30.0, 26.0, 42.0, 0.45f, 2.0, 12.0, 0.14f},
                                   {45.0, 85.0, 45.0, 75.0, 0.1f, 6.0, 20.0, 0.2f}};

std::uint64_t key(glm::dvec2 p) {
    const auto i = std::int32_t(std::floor(p.x / kBucket)), j = std::int32_t(std::floor(p.y / kBucket));
    return grid::pack(i, j);
}

// Buckets each item over the axis-aligned box [lo, hi].
template <typename Map>
void addBox(Map& m, glm::dvec2 lo, glm::dvec2 hi, std::uint32_t item) {
    for (double y = std::floor(lo.y / kBucket) * kBucket; y <= hi.y; y += kBucket)
        for (double x = std::floor(lo.x / kBucket) * kBucket; x <= hi.x; x += kBucket)
            m[key({x + 1.0, y + 1.0})].push_back(item);
}

// Separating-axis test of two plots (their lot lines, grown by `margin`).
bool overlap(const Plot& a, const Plot& b, double margin) {
    const glm::dvec2 axes[4] = {a.right(), a.front, b.right(), b.front};
    const glm::dvec2 ha = a.size * 0.5 + kPlotGap + margin, hb = b.size * 0.5 + kPlotGap + margin;
    for (const glm::dvec2 ax : axes) {
        const double ra = ha.x * std::abs(glm::dot(a.right(), ax)) + ha.y * std::abs(glm::dot(a.front, ax));
        const double rb = hb.x * std::abs(glm::dot(b.right(), ax)) + hb.y * std::abs(glm::dot(b.front, ax));
        if (std::abs(glm::dot(b.centre - a.centre, ax)) >= ra + rb) return false;
    }
    return true;
}

struct Builder {
    const terrain::Island& island;
    const std::vector<Neighbourhood>& hoods;
    const RoadNet& net;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> segs, plots;
    std::vector<std::pair<std::size_t, std::size_t>> segList;  // (road, first point)
    std::vector<Plot> out;

    Builder(const terrain::Island& i, const std::vector<Neighbourhood>& h, const RoadNet& n)
        : island(i), hoods(h), net(n) {
        for (std::size_t r = 0; r < net.roads.size(); ++r)
            for (std::size_t k = 1; k < net.roads[r].pts.size(); ++k) {
                const glm::dvec2 a = net.roads[r].pts[k - 1], b = net.roads[r].pts[k];
                const double pad = net.roads[r].halfCorridor() + 12.0;
                addBox(segs, glm::min(a, b) - pad, glm::max(a, b) + pad, std::uint32_t(segList.size()));
                segList.push_back({r, k - 1});
            }
    }

    // Clear of every road corridor (and cul-de-sac bulb) at p, by `margin`.
    bool clearOfRoads(glm::dvec2 p, double margin) const {
        const auto it = segs.find(key(p));
        if (it == segs.end()) return true;
        for (const std::uint32_t s : it->second) {
            const Road& r = net.roads[segList[s].first];
            const glm::dvec2 a = r.pts[segList[s].second], b = r.pts[segList[s].second + 1];
            double need = r.halfCorridor() + margin;
            if (r.hood < 0) need += kVerge;
            if (segmentDistance(p, a, b) < need) return false;
            if (r.deadEnd && segList[s].second + 2 == r.pts.size() &&
                glm::length(p - b) < r.width * 0.5 + 3.5 + r.sidewalk + margin)
                return false;
        }
        return true;
    }

    bool fits(const Plot& p) const {
        const double hx = p.size.x * 0.5 + kPlotGap, hy = p.size.y * 0.5 + kPlotGap;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                const glm::dvec2 q = p.centre + p.right() * (hx * i) + p.front * (hy * j);
                const Region r = hoodAt(island, hoods, q);
                if (r.hood != p.hood || r.green) return false;
                if (p.hood == 0 && glm::length(q - grid::kTownCentre) < kPlazaClear) return false;
                if (!clearOfRoads(q, 0.3)) return false;
            }
        // Plots are bucketed over their whole extent, so the buckets under the corners do.
        for (int k = 0; k < 4; ++k) {
            const auto it = plots.find(key(p.corner(k)));
            if (it == plots.end()) continue;
            for (const std::uint32_t o : it->second)
                if (overlap(p, out[o], 0.3)) return false;
        }
        return true;
    }

    void add(const Plot& p) {
        const double r = glm::length(p.size) * 0.5 + kPlotGap + 1.0;
        addBox(plots, p.centre - r, p.centre + r, std::uint32_t(out.size()));
        out.push_back(p);
    }

    // Clear of roads on a 10 m grid over the whole plot (fits samples only its edges' ends and
    // middles, which a curving street can pass between on a plot this big).
    bool roomy(const Plot& p) const {
        const glm::ivec2 n(glm::ceil(p.size / 10.0));
        for (int j = 0; j <= n.y; ++j)
            for (int i = 0; i <= n.x; ++i) {
                const glm::dvec2 f = glm::dvec2(i, j) / glm::dvec2(n) - 0.5;
                if (!clearOfRoads(p.centre + p.right() * (f.x * p.size.x) + p.front * (f.y * p.size.y), 0.3)) return false;
            }
        return true;
    }

    // The neighbourhood's square: on its collector, as near its centre as it fits (steps of
    // 15 m either way, out to 90 m, both sides, then a smaller one), its front's middle clear of
    // the collector's junctions (the sidewalk walkways end there: test_crowd).
    void square(int hood) {
        const Neighbourhood& nb = hoods[std::size_t(hood)];
        if ((nb.zone != grid::Zone::Residential && nb.zone != grid::Zone::Office) || nb.suburb) return;
        const auto it = std::find_if(net.roads.begin(), net.roads.end(), [&](const Road& r) {
            return r.kind == RoadKind::Collector && r.hood == hood;
        });
        if (it == net.roads.end()) return;
        const Road& road = *it;
        Rng r(rng::hash(island.seed(), 0x590A, hood));
        const bool office = nb.zone == grid::Zone::Office;
        const glm::dvec2 size(office ? r.uniform(52.0f, 64.0f) : r.uniform(46.0f, 58.0f), office ? r.uniform(50.0f, 60.0f) : r.uniform(48.0f, 58.0f));
        std::vector<double> arc{0.0};
        double best = 1e18, centre = 0.0;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const glm::dvec2 a = road.pts[k - 1], b = road.pts[k];
            const glm::dvec2 c = closestOnSegment(nb.centre, a, b);
            if (const double d = glm::length(c - nb.centre); d < best) best = d, centre = arc.back() + glm::length(c - a);
            arc.push_back(arc.back() + glm::length(b - a));
        }
        std::vector<glm::dvec2> joins;  // other roads' ends on the collector
        for (const Road& o : net.roads) {
            if (&o == &road) continue;
            for (const glm::dvec2 e : {o.pts.front(), o.pts.back()})
                for (std::size_t k = 1; k < road.pts.size(); ++k)
                    if (segmentDistance(e, road.pts[k - 1], road.pts[k]) < 0.5) {
                        joins.push_back(e);
                        break;
                    }
        }
        const double first = r.chance(0.5f) ? 1.0 : -1.0, setback = road.halfCorridor() + 0.4;
        for (const double shrink : {1.0, 0.85})
            for (int step = 0; step <= 12; ++step)
                for (const double s : {first, -first}) {
                    const double t = centre + 15.0 * double((step + 1) / 2) * (step % 2 ? 1.0 : -1.0);
                    const glm::dvec2 sz = size * shrink;
                    if (t - sz.x * 0.5 < 0.0 || t + sz.x * 0.5 > arc.back()) continue;
                    std::size_t k = 1;
                    while (k + 1 < road.pts.size() && arc[k] < t) ++k;
                    const glm::dvec2 dir = glm::normalize(road.pts[k] - road.pts[k - 1]), left(-dir.y, dir.x);
                    const glm::dvec2 mid = glm::mix(road.pts[k - 1], road.pts[k], (t - arc[k - 1]) / (arc[k] - arc[k - 1]));
                    if (std::any_of(joins.begin(), joins.end(), [&](glm::dvec2 j) { return glm::length(j - mid) < 12.0; })) continue;
                    Plot p;
                    p.front = -left * s;
                    p.hood = hood;
                    p.zone = nb.zone;
                    p.square = true;
                    p.seed = rng::hash(island.seed(), 0x590B, hood);
                    p.size = sz - 2.0 * kPlotGap;
                    p.centre = mid + left * (s * (setback + sz.y * 0.5));
                    if (!fits(p) || !roomy(p)) continue;
                    add(p);
                    return;
                }
    }

    // Plots along one side (s = +1 left, -1 right of the walking direction) of road ri. A
    // street's plots belong to its neighbourhood; a main road's (the ring) to whichever
    // neighbourhood the plot's middle lies in, behind a verge, and none in the countryside.
    void line(std::size_t ri, double s) {
        const Road& road = net.roads[ri];
        const bool main = road.hood < 0;
        const double setback = road.halfCorridor() + (main ? kVerge : 0.0) + 0.4;
        const auto hoodOf = [&](glm::dvec2 p) { return main ? hoodAt(island, hoods, p).hood : road.hood; };
        std::vector<double> arc{0.0};
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            arc.push_back(arc.back() + glm::length(road.pts[k] - road.pts[k - 1]));
        const auto at = [&](double t, glm::dvec2& dir) {
            std::size_t k = 1;
            while (k + 1 < road.pts.size() && arc[k] < t) ++k;
            dir = glm::normalize(road.pts[k] - road.pts[k - 1]);
            return glm::mix(road.pts[k - 1], road.pts[k], std::clamp((t - arc[k - 1]) / (arc[k] - arc[k - 1]), 0.0, 1.0));
        };
        Rng r(rng::hash(island.seed(), 0x9107, ri, s > 0.0));
        double t = r.uniform(0.0f, 6.0f);
        bool touching = false;  // the last plot ends exactly at t
        for (int n = 0; t < arc.back(); ++n) {
            glm::dvec2 dir;
            const glm::dvec2 here = at(t, dir);
            // Sizes by the zone of the land here (for a street, its own neighbourhood).
            const int hood = hoodOf(here + glm::dvec2(-dir.y, dir.x) * (s * (setback + 20.0)));
            if (hood < 0) {
                t += 8.0, touching = false;
                continue;
            }
            const auto zoneOf = [&](int h, glm::dvec2 at) {  // a small centre's plots are downtown's
                const Neighbourhood& nb = hoods[std::size_t(h)];
                return nb.inCentre(at, kCentreFringe) ? grid::Zone::Downtown : nb.zone;
            };
            const Frontage& f = kFrontage[std::size_t(zoneOf(hood, here))];
            if (r.chance(f.empty)) {
                t += r.uniform(float(f.w0), float(f.w1)), touching = false;
                continue;
            }
            const double w = r.uniform(float(f.w0), float(f.w1)), depth = r.uniform(float(f.d0), float(f.d1));
            if (t + w > arc.back()) break;
            const glm::dvec2 mid = at(t + w * 0.5, dir), left(-dir.y, dir.x);
            Plot p;
            p.front = -left * s;
            p.hood = hoodOf(mid + left * (s * (setback + depth * 0.5)));
            if (p.hood != hood) {
                t += 4.0, touching = false;
                continue;
            }
            p.zone = zoneOf(p.hood, mid);
            p.seed = rng::hash(island.seed(), 0x9108, ri, s > 0.0, n);
            p.shared = touching ? (s > 0.0 ? Plot::kSharedRight : Plot::kSharedLeft) : 0;
            bool placed = false;
            for (const double d : {depth, depth * 0.7}) {
                p.size = glm::dvec2(w, d) - 2.0 * kPlotGap;
                p.centre = mid + left * (s * (setback + d * 0.5));
                if (fits(p)) {
                    add(p);
                    placed = true;
                    break;
                }
            }
            if (!placed) {
                t += 4.0, touching = false;
                continue;
            }
            touching = r.chance(f.touch);
            t += w + (touching ? 0.0 : r.uniform(float(f.gap0), float(f.gap1)));
        }
    }
};

}  // namespace

std::vector<Plot> buildPlots(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                             const RoadNet& roads) {
    Builder b(island, hoods, roads);
    for (std::size_t h = 1; h < hoods.size(); ++h) b.square(int(h));
    // The ring (roads[0]) first, so its frontage wins; arterials get none.
    for (std::size_t i = 0; i < roads.roads.size(); ++i)
        if (i == 0 || roads.roads[i].hood >= 0)
            for (const double s : {1.0, -1.0}) b.line(i, s);
    std::vector<Plot>& out = b.out;
    for (std::size_t h = 1; h < hoods.size(); ++h) {
        const Neighbourhood& nb = hoods[h];
        if ((nb.zone != grid::Zone::Residential && nb.zone != grid::Zone::Office) || nb.suburb) continue;
        const auto sq = std::find_if(out.begin(), out.end(), [&](const Plot& p) { return p.square && p.hood == int(h); });
        std::size_t nearest = out.size(), furthest = out.size();
        double bn = 1e18, bf = -1.0;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Plot& p = out[i];
            if (p.hood != int(h) || p.square || p.zone != nb.zone || p.size.x < 20.0 || p.size.y < 28.0) continue;
            if (sq != out.end()) {
                if (const double d = glm::length(p.centre - sq->centre); d < bn) bn = d, nearest = i;
            }
            if (const double d = glm::length(p.centre - nb.centre); d > bf) bf = d, furthest = i;
        }
        if (nearest < out.size()) out[nearest].flex = true;
        if (furthest < out.size() && rng::hash(island.seed(), 0xF1E7, h) % 2 == 0) out[furthest].flex = true;
    }
    return std::move(b.out);
}

}  // namespace town
