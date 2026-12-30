#pragma once

#include "layout.hpp"

#include <atomic>
#include <optional>

namespace town {

// Short access apron from a real rural road junction to a level pad.
// The same reservation controls village lots, trees and helicopter slots.
struct CountryPad {
    glm::dvec2 entry{},centre{};
    double roadY{},top{},foot{};
    static bool candidate(std::uint64_t seed,glm::ivec2 cell);
    static constexpr double half=10.4;
    glm::dvec2 along() const { return glm::normalize(centre-entry); }
    bool covers(glm::dvec2 p,double margin=0.) const {
        return glm::distance(centre,p)<16.+margin || segmentDistance(p,entry,centre)<3.4+margin;
    }
};

class CountryRoads {
public:
    std::shared_ptr<const LayoutTile> village(const Plan& plan, glm::ivec2 cell) const;
    void append(const Plan& plan, RoadView& view, glm::dvec2 lo, glm::dvec2 hi) const;
    std::optional<CountryPad> pad(const Plan& plan,glm::ivec2 cell) const;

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
        std::once_flag surveyed, routed, linked, settled, checked;
        std::atomic<int> outlet{0};
        std::optional<CountryPad> landing;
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
    void links(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
    void settle(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
    void check(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
    bool leadsSomewhere(const Plan& plan, glm::ivec2 cell, glm::ivec2 previous) const;
    bool connected(const Plan& plan, glm::ivec2 cell) const;
    Junction survey(const Plan& plan, glm::ivec2 cell) const;
    void route(const Plan& plan, glm::ivec2 cell, Survey& tile) const;
};

}
