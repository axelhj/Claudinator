#include "gen/city_ground.hpp"
#include "parking_sites.hpp"
#include "mountain_grade.hpp"

#include "rng.hpp"
#include "regional_style.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

bool isPark(const town::Plot& plot) {
    if (plot.news || plot.square || plot.parking != town::ParkingUse::None) return false;
    if (plot.park) return true;
    if (plot.site!=town::PublicSite::None || plot.rowFloors) return false;
    return plot.zone == grid::Zone::Downtown && !plot.civic && !plot.flex && float(rng::hash(plot.seed, 0x9A4C) % 1000) < kParkShare * 1000.0f;
}

CityGround::CityGround(const town::Plan& plan, grid::CellCoord cell)
    : plan_(plan), roads_(plan.roadsNear(cell, kPaveReach)) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const auto& view = plots_.emplace_back(plan.plotsAt({cell.x + dx, cell.z + dz}));
            for (const auto& ref : view.plots) {
                const auto& plot = *ref.plot;
                downtown_ = downtown_ || plot.zone == grid::Zone::Downtown;
                if (plot.site==town::PublicSite::Paseo || plot.site==town::PublicSite::Plaza)
                    squares_.push_back(&plot);
                if (isPark(plot)) parks_.push_back(&plot);
                if (plot.parking != town::ParkingUse::None) parking_.push_back(&plot);
            }
        }
    const glm::dvec2 o = grid::cellOrigin(cell);
    for (const auto& ref : roads_.roads) {
        // An expressway or its slip roads should never turn a vacant
        // interchange into an enormous concrete plaza.
        if (!ref.road->highwayRoute() && !ref.road->slip && !ref.road->dirt && ref.road->sidewalk>0.)
            streets_.push_back(ref.road);
        // Mountain road cuts also need the fine grid at a distance.
        if (highway_ || (!ref.road->highwayRoute() && !town::mountainRoad(*ref.road))) continue;
        const auto& line = ref.road->pts;
        for (std::size_t k = 1; k < line.size() && !highway_; ++k)
            highway_ = town::segmentDistance(o + grid::kCellSize * .5, line[k - 1], line[k]) <
                       grid::kCellSize * .708 + ref.road->halfCorridor() + 8.0;
    }
    for (const glm::dvec2 c : {o, o + glm::dvec2(grid::kCellSize, 0.0), o + glm::dvec2(0.0, grid::kCellSize),
                               o + glm::dvec2(grid::kCellSize), o + glm::dvec2(grid::kCellSize * 0.5)}) {
        const town::Region r = plan.region(c);
        downtown_ = downtown_ || town::cityAt(plan.hoods(), r, c) || pavedDistrict(plan.metro().district(c));
    }
}

bool CityGround::parkPlot(glm::dvec2 p) const {
    for (const town::Plot* park : parks_) {
        const glm::dvec2 d = p - park->centre, h = park->size * 0.5 + 0.5;
        if (std::abs(glm::dot(d, park->right())) < h.x && std::abs(glm::dot(d, park->front)) < h.y) return true;
    }
    return false;
}

bool CityGround::pavedSquare(glm::dvec2 p,double margin) const {
    for(const auto* plot:squares_) {
        const auto d=p-plot->centre,h=plot->size*.5+margin;
        if(std::abs(glm::dot(d,plot->right()))<=h.x && std::abs(glm::dot(d,plot->front))<=h.y) return true;
    }
    return false;
}

float CityGround::paved(glm::dvec2 p) const {
    if(pavedSquare(p)) return 1.f;
    const float park = plan_.parkCoverage(p);
    if (park > 0.99f || plan_.waterReserved(p, 18.0)) return 0.0f;
    for (const auto* lot : parking_) {
        const auto d = p - lot->centre, h = town::parkingHalf(*lot);
        const double x = std::abs(glm::dot(d, lot->right())), z = glm::dot(d, lot->front);
        if ((x <= h.x && std::abs(z) <= h.y) || (x <= 3.2 && z >= h.y && z <= lot->size.y * 0.5 + 2.05)) return 1.0f;
    }
    if (!downtown_ || streets_.empty()) return 0.0f;
    const town::Region r = plan_.region(p);
    if (!town::cityAt(plan_.hoods(), r, p) && !pavedDistrict(plan_.metro().district(p))) return 0.0f;
    if (glm::length(p - grid::kTownCentre) < town::kPlazaClear) return 0.0f;
    if (parkPlot(p)) return 0.f;
    double d = 1e9;
    for (const town::Road* road : streets_)
        for (std::size_t k = 1; k < road->pts.size(); ++k)
            d = std::min(d, town::segmentDistance(p, road->pts[k - 1], road->pts[k]) - road->halfCorridor());
    // Keep an apron around the block but leave open land between streets.
    const double reach=glm::mix(19.,12.,double(town::mediterraneanSun(plan_,p)));
    return (1.0f - park) * (plan_.metro().tile(town::layoutAt(p)) ? plan_.metro().builtCoverage(p) : 1.0f) * float(std::clamp((reach - d) / 8.0, 0.0, 1.0));
}

}                  
