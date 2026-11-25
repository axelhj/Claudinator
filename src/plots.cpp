#include "plots.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {
namespace {

constexpr double kHousePlot = 20.0;  // m of street front per residential plot
constexpr double kGap = 0.5;         // m kept clear inside every plot edge

// Chance a non-residential block is one plot: Downtown, Office, Residential, Industrial.
constexpr float kMerge[4] = {0.35f, 0.15f, 0.0f, 0.45f};

}  // namespace

std::vector<Plot> buildPlots(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                             const RoadNet& roads) {
    std::vector<Plot> out;
    for (const StreetGrid& g : roads.grids) {
        const grid::Zone zone = hoods[std::size_t(g.hood)].zone;
        const double hc = g.halfCorridor();
        for (int j = -g.n; j < g.n; ++j)
            for (int i = -g.n; i < g.n; ++i) {
                // Block in grid metres, and the streets on its four sides (+v, +u, -v, -u).
                const double u0 = i * g.pitch.x + hc, u1 = (i + 1) * g.pitch.x - hc;
                const double v0 = j * g.pitch.y + hc, v1 = (j + 1) * g.pitch.y - hc;
                const bool street[4] = {g.streetU(i, j + 1), g.streetV(i + 1, j), g.streetU(i, j),
                                        g.streetV(i, j)};
                if (!(street[0] || street[1] || street[2] || street[3])) continue;
                // A plot on [a0, a1] x [b0, b1] (grid metres) facing side s.
                const auto add = [&](double a0, double a1, double b0, double b1, int s, int k) {
                    Plot p;
                    const glm::dvec2 c((a0 + a1) * 0.5, (b0 + b1) * 0.5);
                    p.centre = g.origin + g.u * c.x + g.v * c.y;
                    p.front = s == 0 ? g.v : s == 1 ? g.u : s == 2 ? -g.v : -g.u;
                    const glm::dvec2 e(a1 - a0 - 2.0 * kGap, b1 - b0 - 2.0 * kGap);
                    p.size = s % 2 == 0 ? e : glm::dvec2(e.y, e.x);
                    p.hood = g.hood;
                    p.zone = zone;
                    p.seed = rng::hash(island.seed(), 0x9107, g.hood, i, j, k);
                    const double reach = glm::length(p.size) * 0.5;
                    if (distanceToMainRoad(roads, p.centre) < reach + kRingWidth * 0.5 + 2.0) return;
                    for (int q = 0; q <= 4; ++q) {
                        const glm::dvec2 pt = q < 4 ? p.corner(q) : p.centre;
                        const Region r = hoodAt(island, hoods, pt);
                        if (r.hood != g.hood || r.green) return;
                        if (g.hood == 0 && glm::length(pt - grid::kTownCentre) < kPlazaClear) return;
                    }
                    out.push_back(p);
                };
                if (zone == grid::Zone::Residential) {
                    // Two rows back to back, facing the +v and -v streets.
                    const double mid = (v0 + v1) * 0.5;
                    const int count = std::max(1, int(std::lround((u1 - u0) / kHousePlot)));
                    const double w = (u1 - u0) / count;
                    for (int k = 0; k < count; ++k) {
                        if (street[0]) add(u0 + k * w, u0 + (k + 1) * w, mid, v1, 0, k);
                        if (street[2]) add(u0 + k * w, u0 + (k + 1) * w, v0, mid, 2, 100 + k);
                    }
                    continue;
                }
                Rng r(rng::hash(island.seed(), 0x9108, g.hood, i, j));
                if (r.chance(kMerge[std::size_t(zone)])) {
                    for (const int s : {0, 2, 1, 3})
                        if (street[s]) {
                            add(u0, u1, v0, v1, s, 0);
                            break;
                        }
                    continue;
                }
                const double um = (u0 + u1) * 0.5, vm = (v0 + v1) * 0.5;
                for (int q = 0; q < 4; ++q) {
                    const int qx = q & 1, qy = q >> 1;
                    // Face the street along the block's long edge on this side, else the other.
                    const int s = street[qy ? 0 : 2] ? (qy ? 0 : 2) : street[qx ? 1 : 3] ? (qx ? 1 : 3) : -1;
                    if (s >= 0)
                        add(qx ? um : u0, qx ? u1 : um, qy ? vm : v0, qy ? v1 : vm, s, 1 + q);
                }
            }
    }
    return out;
}

}  // namespace town
