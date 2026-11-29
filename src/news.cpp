#include "news.hpp"

#include <algorithm>
#include <cmath>

namespace town {

std::optional<Station> placeStation(const terrain::Island& island, const std::vector<Plot>& plots) {
    std::optional<Station> best;
    double bestScore = 1e18;
    for (std::size_t i = 0; i < plots.size(); ++i) {
        const Plot& p = plots[i];
        if (p.hood != 0 || p.square || p.civic || p.park || p.flex || p.tight) continue;
        if (p.zone != grid::Zone::Office && p.zone != grid::Zone::Downtown) continue;
        const double out = glm::length(p.centre - grid::kTownCentre);
        if (out < 250.0 || out > 600.0) continue;
        Station s;
        s.halfW = std::min(p.size.x * 0.5 - 3.0, 10.0), s.halfD = std::min(p.size.y * 0.5 - 3.0, 9.0);
        if (s.halfW < 7.5 || s.halfD < 7.5) continue;
        s.plot = int(i), s.centre = p.centre, s.front = p.front;
        double lo = 1e9, hi = -1e9;
        for (const double x : {-1.0, 1.0})
            for (const double y : {-1.0, 1.0}) {
                const double g = island.ground(s.at(x * s.halfW, y * (s.halfD + 1.0)));
                lo = std::min(lo, g), hi = std::max(hi, g);
            }
        if (lo < 3.0 || hi - lo > 1.5) continue;
        s.base = hi + 0.15;
        const double score = std::abs(out - 350.0) + 20.0 * (hi - lo);
        if (score < bestScore) bestScore = score, best = s;
    }
    return best;
}

}  // namespace town
