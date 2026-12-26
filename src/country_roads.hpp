#pragma once

#include "layout.hpp"

namespace town {

// Each survey owns the links to its east and south neighbours. A survey
// can consult another junction, never another link, so worker order is immaterial.
class CountryRoads {
public:
    void append(const Plan& plan, RoadView& view, glm::dvec2 lo, glm::dvec2 hi) const;

private:
    struct Junction {
        glm::dvec2 at{};
        double density = 0.0;
        bool existing = false, mountain = false, settled = false;
        glm::dvec2 access{};
        std::size_t road = 0;
    };
    struct Survey {
        std::once_flag surveyed, routed, checked;
        bool connected = false;
        Junction junction;
        RoadNet routes;
        std::uint64_t used = 0;
    };
    struct Cache {
        std::mutex mutex;
        std::unordered_map<std::uint64_t, std::shared_ptr<Survey>> tiles;
        std::uint64_t clock = 0;
    };
    mutable std::array<Cache, 16> caches_;
    std::shared_ptr<Survey> get(const Plan& plan, glm::ivec2 cell) const;
    bool connected(const Plan& plan, glm::ivec2 cell) const;
    Junction survey(const Plan& plan, glm::ivec2 cell) const;
    void route(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
};

}
