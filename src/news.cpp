#include "news.hpp"

#include <algorithm>
#include <cmath>

namespace town {

static std::optional<Station> selectSite(const terrain::Island& island, const std::vector<Plot>& plots,
                                         const glm::dvec2* district) {
    std::optional<Station> best;
    double bestScore = 1e18;
    for (std::size_t i = 0; i < plots.size(); ++i) {
        const Plot& p = plots[i];
        if ((!district && p.hood != 0) || p.news || p.square || p.civic || p.park || p.flex || p.tight) continue;
        if (p.zone != grid::Zone::Office && p.zone != grid::Zone::Downtown) continue;
        const double out = glm::length(p.centre - (district ? *district : grid::kTownCentre));
        if (district ? out > 1400. : (out < 250.0 || out > 600.0)) continue;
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

std::optional<Station> placeStation(const terrain::Island& land, const std::vector<Plot>& plots) {
    return selectSite(land,plots,nullptr);
}

std::vector<Station> reserveStudios(const terrain::Island& land, std::vector<Plot>& plots) {
    std::vector<Station> studios;
    const auto reserve = [&](const std::optional<Station>& site) {
        if (!site) return;
        plots[std::size_t(site->plot)].news = true;
        studios.push_back(*site);
    };
    if (!land.planetary()) reserve(placeStation(land,plots));
    std::vector<glm::dvec2> markets;
    for (const Plot& p : plots) {
        if (p.zone != grid::Zone::Downtown && p.zone != grid::Zone::Office) continue;
        if (std::any_of(markets.begin(), markets.end(), [&](auto q) { return glm::distance(q,p.centre)<2100.; })) continue;
        markets.push_back(p.centre);
        if (std::any_of(studios.begin(), studios.end(), [&](const Station& s) {
            return glm::distance(s.centre,p.centre)<4200.;
        })) continue;
        reserve(selectSite(land,plots,&p.centre));
    }
    return studios;
}
}
