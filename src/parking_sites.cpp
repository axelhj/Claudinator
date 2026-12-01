#include "parking_sites.hpp"

#include "railway.hpp"
#include "rng.hpp"

#include <algorithm>
#include <unordered_map>

namespace town {

glm::dvec2 parkingHalf(const Plot& plot) {
    const double depth = plot.parking == ParkingUse::Garage ? 22.0 : 17.0;
    return glm::min(plot.size * 0.5 - glm::dvec2(0.7, 0.85), glm::dvec2(22.0, depth));
}

std::pair<double, double> parkingHeights(const terrain::Island& land, const Plot& plot) {
    const auto half = parkingHalf(plot);
    double lo = land.ground(plot.centre), hi = lo;
    for (double x : {-half.x, 0.0, half.x})
        for (double z : {-half.y, 0.0, half.y}) {
            const double y = land.ground(plot.centre + plot.right() * x + plot.front * z);
            lo = std::min(lo, y), hi = std::max(hi, y);
        }
    return {lo, hi};
}

namespace {

bool usable(const terrain::Island& land, const Plot& p) {
    if (p.park || p.square || p.civic || p.news || p.flex || p.tight || p.size.x < 16.8 || p.size.y < 18.3) return false;
    const auto [low, high] = parkingHeights(land, p);
    const double entry = land.ground(p.centre + p.front * (p.size.y * 0.5 + 2.5));
    return high - low <= 1.15 && std::abs(high - entry) <= 0.55;
}

}  // namespace

void reserveParking(std::vector<Plot>& plots, const terrain::Island& land, const Railway* rail) {
    std::unordered_map<int, glm::dvec2> squares;
    for (const Plot& p : plots)
        if (p.square) squares.emplace(p.hood, p.centre);
    for (Plot& p : plots) {
        const auto square = squares.find(p.hood);
        const bool nearSquare = square != squares.end() && glm::distance(p.centre, square->second) < 110.0;
        const bool business = p.zone == grid::Zone::Downtown || p.zone == grid::Zone::Office;
        const unsigned chance = business ? 10 : nearSquare ? 24 : 0;
        if (rng::hash(p.seed, 0xA4721) % 100 < chance && usable(land, p))
            p.parking = ParkingUse::Surface;
    }
    if (rail) for (const auto& stop : rail->stations) {
        const auto p = rail->at(stop.s) + rail->normal(stop.s) * (stop.side * 30.0);
        double nearest = 510.0;
        Plot* chosen = nullptr;
        for (Plot& plot : plots) {
            const double d = glm::distance(p, plot.centre);
            if (d < nearest && plot.parking != ParkingUse::Station && usable(land, plot))
                chosen = &plot, nearest = d;
        }
        if (chosen) chosen->parking = ParkingUse::Station;
    }

    std::unordered_map<std::uint64_t, Plot*> garages;
    for (Plot& p : plots) {
        const bool city = p.zone == grid::Zone::Office || p.zone == grid::Zone::Downtown;
        if (!city || p.parking == ParkingUse::Station || p.size.x < 23.8 || p.size.y < 31.0) continue;
        Plot garage = p;
        garage.parking = ParkingUse::Garage;
        if (!usable(land, garage)) continue;
        const auto tile = glm::ivec2(glm::floor(p.centre / 6200.0));
        Plot*& chosen = garages[rail ? grid::pack(tile.x, tile.y) : 0];
        if (!chosen || p.size.x * p.size.y > chosen->size.x * chosen->size.y) chosen = &p;
    }
    for (const auto& [key, p] : garages) p->parking = ParkingUse::Garage;
}

}  // namespace town
