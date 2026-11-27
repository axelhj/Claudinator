#include "gen/city_ground.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

bool isPark(const town::Plot& plot) {
    return plot.zone == grid::Zone::Downtown && float(rng::hash(plot.seed, 0x9A4C) % 1000) < kParkShare * 1000.0f;
}

CityGround::CityGround(const town::Plan& plan, grid::CellCoord cell) : plan_(plan) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (const std::uint32_t i : plan.plotsIn({cell.x + dx, cell.z + dz})) {
                const town::Plot& plot = plan.plots()[i];
                downtown_ = downtown_ || plot.zone == grid::Zone::Downtown;
                if (isPark(plot)) parks_.push_back(&plot);
            }
    const glm::dvec2 o = grid::cellOrigin(cell), mn = o - kPaveReach, mx = o + grid::kCellSize + kPaveReach;
    for (const town::Road& road : plan.roads().roads) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const glm::dvec2& p : road.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
        if (lo.x <= mx.x && hi.x >= mn.x && lo.y <= mx.y && hi.y >= mn.y) streets_.push_back(&road);
    }
    for (const glm::dvec2 c : {o, o + glm::dvec2(grid::kCellSize, 0.0), o + glm::dvec2(0.0, grid::kCellSize),
                               o + glm::dvec2(grid::kCellSize), o + glm::dvec2(grid::kCellSize * 0.5)}) {
        const town::Region r = plan.region(c);
        downtown_ = downtown_ || (r.hood >= 0 && plan.hoods()[std::size_t(r.hood)].zone == grid::Zone::Downtown);
    }
}

float CityGround::paved(glm::dvec2 p) const {
    if (!downtown_ || streets_.empty()) return 0.0f;
    const town::Region r = plan_.region(p);
    if (r.hood < 0 || r.green || plan_.hoods()[std::size_t(r.hood)].zone != grid::Zone::Downtown) return 0.0f;
    if (glm::length(p - grid::kTownCentre) < town::kPlazaClear) return 0.0f;
    for (const town::Plot* park : parks_) {
        const glm::dvec2 d = p - park->centre, h = park->size * 0.5 + 0.5;
        if (std::abs(glm::dot(d, park->right())) < h.x && std::abs(glm::dot(d, park->front)) < h.y) return 0.0f;
    }
    double d = 1e9;
    for (const town::Road* road : streets_)
        for (std::size_t k = 1; k < road->pts.size(); ++k)
            d = std::min(d, town::segmentDistance(p, road->pts[k - 1], road->pts[k]) - road->halfCorridor());
    return float(std::clamp((kPaveReach - d) / 10.0, 0.0, 1.0));
}

}  // namespace gen
