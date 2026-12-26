#pragma once

#include "layout.hpp"

namespace town {

// A survey may depend on nearby junctions, a village on raw routes, and a
// connectivity check on villages. Keep that order acyclic across workers.
class CountryRoads {
public:
    std::shared_ptr<const LayoutTile> village(const Plan& plan, glm::ivec2 cell) const;
    void append(const Plan& plan, RoadView& view, glm::dvec2 lo, glm::dvec2 hi) const;

private:
    void collect(const Plan& plan, RoadView& view, glm::dvec2 lo, glm::dvec2 hi, bool raw) const;
    struct Junction {
        glm::dvec2 at{};
        double density = 0.0;
        bool existing = false, mountain = false, settled = false;
        glm::dvec2 access{};
        std::size_t road = 0;
    };
    struct Survey {
        std::once_flag surveyed, routed, settled, checked;
        std::shared_ptr<LayoutTile> homes;
        std::vector<glm::ivec2> neighbours;
        bool access = false;
        RoadNet published;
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
    void settle(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
    void check(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
    bool leadsSomewhere(const Plan& plan, glm::ivec2 cell, glm::ivec2 previous) const;
    bool connected(const Plan& plan, glm::ivec2 cell) const;
    Junction survey(const Plan& plan, glm::ivec2 cell) const;
    void route(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
};

}
