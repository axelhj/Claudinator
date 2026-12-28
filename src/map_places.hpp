#pragma once

#include "plan.hpp"

#include <algorithm>
#include <optional>
#include <vector>

namespace town {



struct MapPlaces {
    struct City {
        glm::dvec2 centre;
        double radius;
    };
    std::vector<std::size_t> airports, bases;
    bool hasLargeAirport = false;
    std::vector<City> cities;
    std::vector<std::size_t> overseas;
    std::size_t showrooms = 0, nextShowroom = 0;
    std::size_t nextAirport = 0, nextBase = 0, nextCity = 0, nextOverseas = 0, nextHarbour = 0;

    explicit MapPlaces(const Plan& plan) {
        showrooms=plan.showrooms().size();
        hasLargeAirport = std::any_of(plan.airfields().begin(), plan.airfields().end(), largeAirport);
        for (std::size_t i = 0; i < plan.airfields().size(); ++i)
            (plan.airfields()[i].military ? bases : airports).push_back(i);
        for (const auto& metro : plan.metro().metros())
            cities.push_back({metro.centre, metro.radius});
        for (const auto& place : plan.towns()) {
            if (!place.city) continue;
            const auto nearby = [&](const City& c) { return glm::distance(c.centre, place.centre) < 500.0; };
            if (std::none_of(cities.begin(), cities.end(), nearby)) cities.push_back({place.centre, 1800.0});
        }
        const auto& land = plan.island();
        if (plan.frame().home())
            for (std::size_t i = 0; i < cities.size(); ++i)
                if (glm::dot(cities[i].centre - land.mainCentre(), land.beachDir()) > 365000.0)
                    overseas.push_back(i);
    }

    std::optional<std::size_t> cycleAirfield(bool military) {
        const auto& list = military ? bases : airports;
        auto& next = military ? nextBase : nextAirport;
        if (list.empty()) return {};
        return list[next++ % list.size()];
    }

    std::optional<City> cycleCity(bool abroad) {
        if (cities.empty()) return {};
        if (abroad && !overseas.empty()) return cities[overseas[nextOverseas++ % overseas.size()]];
        return cities[nextCity++ % cities.size()];
    }
};

inline const ShowroomSite* closestShowroom(const Plan& plan,glm::dvec2 point,double radius) {
    const ShowroomSite* nearest=nullptr;
    for (const auto& shop:plan.showrooms()) {
        const double distance=glm::distance(shop.gate(),point);
        if (distance<radius) { nearest=&shop; radius=distance; }
    }
    return nearest;
}

inline glm::dvec2 mapDestination(glm::dvec2 point, grid::Bounds bounds) {
    const auto limit = bounds.half() - 2.0;
    return glm::clamp(point, -limit, limit);
}

}
