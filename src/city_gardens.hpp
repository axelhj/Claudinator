#pragma once

#include "plan.hpp"
#include <algorithm>
#include <cmath>

namespace town {

inline bool gardenSite(const Plan& plan, glm::dvec2 p, double room) {
    const auto& metro = plan.metro();
    const auto cell = layoutAt(p);
    if (!metro.tile(cell) || metro.builtCoverage(p) < .25f || plan.metroPark(cell) ||
        plan.villageAt(cell) >= 0 || plan.waterReserved(p, 28.) ||
        plan.onAirfield(p, room) || plan.onHarbour(p, room) || plan.nearRail(p, room) ||
        plan.region(p).hood >= 0 || plan.island().ground(p) < 2.5 ||
        slopeAt(plan.island(), p) > .085) return false;
    for (auto id : metro.roadsIn(cell)) {
        const auto& road = metro.roads()[id];
        if (segmentDistance(p, road.a, road.b) < room) return false;
    }
    const auto& net = plan.roads();
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        if (!net.near(i, p, room)) continue;
        const auto& road = net.roads[i];
        for (std::size_t j = 1; j < road.pts.size(); ++j)
            if (segmentDistance(p, road.pts[j - 1], road.pts[j]) < room) return false;
    }
    return true;
}

inline std::optional<MetroPark> centralGarden(const Plan& plan, std::size_t id) {
    const auto& metro = plan.metro();
    const auto centre = metro.metros()[id].centre;
    for (int i = 0; i < 70; ++i) {
        const auto angle = i * 2.399963;
        const glm::dvec2 along(std::cos(angle), std::sin(angle));
        const auto p = centre + along * (280. + i * 21.);
        const auto* tile = metro.tile(layoutAt(p));
        if (!tile || tile->metro != id || tile->use == District::Industrial || tile->use == District::Docks ||
            tile->use == District::Airport || tile->use == District::Rural) continue;
        if (glm::any(glm::greaterThan(glm::abs(p - layoutCentre(tile->cell)), glm::dvec2(715.)))) continue;
        if (gardenSite(plan, p, 118.)) return MetroPark{p, along, {275., 175.}, id};
    }
    return {};
}

inline std::optional<MetroPark> riverGarden(const Plan& plan, const terrain::RiverReach& reach, double sign) {
    const auto& water = plan.island().watershed();
    const auto middle = (reach.from.position + reach.to.position) * .5;
    const auto dir = reach.to.position - reach.from.position;
    if (glm::length(dir) < .01) return {};
    const auto along = glm::normalize(dir) * sign;
    const glm::dvec2 inland(-along.y, along.x);
    const auto p = middle + inland * (100. + .5 * (reach.from.halfWidth + reach.to.halfWidth));
    const auto* tile = plan.metro().tile(layoutAt(p));
    if (!tile || tile->use == District::Docks || tile->use == District::Airport ||
        tile->use == District::Industrial || tile->use == District::Rural ||
        glm::any(glm::greaterThan(glm::abs(p - layoutCentre(tile->cell)), glm::dvec2(722.))) ||
        !gardenSite(plan, p, 55.)) return {};
    MetroPark park{p, along, {276., 117.}, tile->metro};
    for (int i = -22; i <= 22; ++i) {
        const auto base = p + along * (10. * i);
        double offset = 90.;
        for (int j = 0; j < 5; ++j) {
            const auto sample = water.sample(base - inland * offset);
            if (!sample) break;
            offset = std::clamp(offset + sample->signedBankDistance - 11., 32., 146.);
        }
        const auto point = base - inland * offset;
        const auto sample = water.sample(point);
        if (!sample || sample->signedBankDistance < 5. || sample->signedBankDistance > 22. ||
            plan.island().ground(point) <= sample->surface || plan.waterReserved(point, 3.)) {
            if (i <= 0) park.promenade.clear();
            else break;
        } else park.promenade.push_back(point);
    }
    if (park.promenade.size() < 23 || glm::dot(park.promenade.front() - p, along) > -60. ||
        glm::dot(park.promenade.back() - p, along) < 60.) return {};
    for (int i = -6; i <= 6; ++i)
        if (plan.waterReserved(p + along * (28. * i) - inland * 76., 3.)) return {};
    return park;
}

}
