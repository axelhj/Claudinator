#pragma once
#include "map_population.hpp"

#include "plan.hpp"
#include "map_passes.hpp"
#include "map_archipelagos.hpp"
#include "abandoned.hpp"
#include "map_quarries.hpp"

#include <algorithm>
#include <optional>
#include <span>
#include <vector>

namespace town {

// These disused strips are confirmed by the detailed terrain plan.
// Never promote them to public airports or to travel shortcuts.
struct MapAbandonedFields {
    std::vector<glm::dvec2> dots;
    void include(std::span<const abandoned::Field> fields,glm::dvec2 offset={}) {
        for (const auto& field:fields) {
            const auto at=field.centre+offset;
            if (std::find(dots.begin(),dots.end(),at)==dots.end()) dots.push_back(at);
        }
    }
};

struct MapPlaces {
    struct City {
        glm::dvec2 centre;
        double radius;
        int population=0;
    };
    std::vector<std::size_t> airports, bases, largeAirports;
    std::vector<glm::dvec2> railStops,oases;
    std::size_t nextRail=0,nextOasis=0;
    std::size_t nextJetAirport = 0;
    bool hasLargeAirport = false, hasWidebodyAirport = false;
    std::vector<City> cities;
    std::vector<std::size_t> overseas;
    std::size_t showrooms = 0, nextShowroom = 0;
    std::size_t nextAirport = 0, nextBase = 0, nextCity = 0, nextOverseas = 0, nextHarbour = 0;

    MapPasses passes;
    MapArchipelagos archipelagos;
    MapQuarries quarries;
    MapAbandonedFields abandonedFields;
    std::vector<glm::dvec2> barracks;
    MapPlaces()=default;
    explicit MapPlaces(const Plan& plan) : passes(plan),archipelagos(plan.island(),plan.frame()) {
        quarries.load(plan.island().quarries());
        abandonedFields.include(abandoned::sites(plan));
        for (const auto& post:plan.outposts()) barracks.push_back(post.centre);
        showrooms=plan.showrooms().size();
        for (const auto& stop:plan.localRail().stations) {
            const auto& p=stop.platform;
            railStops.push_back(glm::dvec2(p.arrival.x,p.arrival.z)+24.*glm::dvec2(-p.right.y,p.right.x));
        }
        if (plan.frame().desert()) for (const auto& lake:plan.island().ponds().all())
            oases.push_back(lake.centre+lake.axis*(lake.half.x+9.));
        const auto& fields = plan.airfields();
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (fields[i].military) bases.push_back(i);
            else if (largeAirport(fields[i])) {
                largeAirports.push_back(i);
                if (fields[i].widebodyAirport()) hasWidebodyAirport = true;
                else hasLargeAirport = true;
            } else airports.push_back(i);
        }
        if (plan.frame().streaming) std::stable_sort(bases.begin(),bases.end(),[&](auto i,auto j) {
            return glm::distance(plan.startCentre(),fields[i].gate())<glm::distance(plan.startCentre(),fields[j].gate());
        });
        std::stable_sort(largeAirports.begin(), largeAirports.end(), [&](auto i, auto j) {
            const auto focus=plan.frame().streaming ? plan.startCentre() : glm::dvec2(0.);
            return glm::distance(focus,fields[i].gate()) < glm::distance(focus,fields[j].gate());
        });
        airports.insert(airports.begin(), largeAirports.begin(), largeAirports.end());
        for (const auto& metro : plan.metro().metros())
            cities.push_back({metro.centre, metro.radius, metro.population});
        for (const auto& place : plan.towns()) {
            if (!place.city) continue;
            const auto nearby = [&](const City& c) { return glm::distance(c.centre, place.centre) < 500.0; };
            if (std::none_of(cities.begin(), cities.end(), nearby)) cities.push_back({place.centre, 1800.0, place.population});
        }
        if (plan.frame().streaming) {
            const auto base=province::terrainBase(plan.frame());
            for (auto& city:cities) city.population=province::mapPopulation(base,city.centre,city.population);
        }
        const auto& land = plan.island();
        if (plan.frame().home())
            for (std::size_t i = 0; i < cities.size(); ++i)
                if (glm::dot(cities[i].centre - land.mainCentre(), land.beachDir()) > 365000.0)
                    overseas.push_back(i);
    }

    std::optional<std::size_t> cycleAirfield(bool military, bool jetOnly = false) {
        const auto& list = jetOnly ? largeAirports : military ? bases : airports;
        auto& next = jetOnly ? nextJetAirport : military ? nextBase : nextAirport;
        if (list.empty()) return {};
        return list[next++ % list.size()];
    }

    std::optional<City> cycleCity(bool abroad) {
        if (cities.empty()) return {};
        if (abroad && !overseas.empty()) return cities[overseas[nextOverseas++ % overseas.size()]];
        return cities[nextCity++ % cities.size()];
    }
};

inline const Airfield* closestJetAirport(const Plan& plan, glm::dvec2 point, double radius) {
    const Airfield* nearest = nullptr;
    for (const auto& a : plan.airfields()) {
        if (!largeAirport(a)) continue;
        const double distance = glm::distance(a.gate(), point);
        if (distance < radius) nearest = &a, radius = distance;
    }
    return nearest;
}

inline const ShowroomSite* closestShowroom(const Plan& plan,glm::dvec2 point,double radius) {
    const ShowroomSite* nearest=nullptr;
    for (const auto& shop:plan.showrooms()) {
        const double distance=glm::distance(shop.gate(),point);
        if (distance<radius) { nearest=&shop; radius=distance; }
    }
    return nearest;
}

inline bool mapTriangle(glm::dvec2 offset,double radius) {
    return offset.y>=-radius-.75 && offset.y<=.5*radius+.75 &&
           std::abs(offset.x)<=.4*(radius+offset.y)+.81;
}

inline glm::dvec2 mapDestination(glm::dvec2 point, grid::Bounds bounds) {
    const auto limit = bounds.half() - 2.0;
    return glm::clamp(point, -limit, limit);
}

}
