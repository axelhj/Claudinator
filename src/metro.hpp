                                                                                           
#pragma once

#include "grid.hpp"
#include "urban_area.hpp"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <span>
#include <vector>

namespace terrain { class Island; }

namespace town {

struct Town;
struct Airfield;

inline constexpr double kLayoutSize = 2048.0;
inline constexpr double kMetroHighwayGrade = 0.075, kMetroArterialGrade = 0.10;
inline constexpr double kMetroRoadSample = 40.0;

enum class District : std::uint8_t {
    Rural, Downtown, Midtown, Commercial, InnerResidential, Suburb, Upscale, Industrial, Docks, Airport, Farmstead, Count
};

enum class ReserveUse : std::uint8_t { None, Fields, Woodland, River };

struct Metro {
    int town;
    int population;
    glm::dvec2 centre;
    double radius;
    std::vector<glm::dvec2> centres;
    std::vector<UrbanCircle> areas{};
};

struct DistrictTile {
    glm::ivec2 cell;
    std::size_t metro;
    District use;
};

enum class MetroRoadKind : std::uint8_t { Arterial, Highway, Ring };

struct MetroRoad {
    glm::dvec2 a, b;
    MetroRoadKind kind;
    std::size_t metro;
};

inline glm::ivec2 layoutAt(glm::dvec2 p) { return glm::ivec2(glm::floor(p / kLayoutSize)); }
inline glm::dvec2 layoutCentre(glm::ivec2 cell) { return (glm::dvec2(cell) + 0.5) * kLayoutSize; }

class MetroLayout {
public:
    const DistrictTile* tile(glm::ivec2 cell) const;
    District district(glm::dvec2 p) const;
    float builtCoverage(glm::dvec2 p) const;
    const auto& metros() const { return metros_; }
    const auto& districts() const { return districts_; }
    const auto& reserves() const { return reserves_; }
    ReserveUse reserveAt(glm::ivec2 cell) const {
        const auto it = reserves_.find(grid::pack(cell.x, cell.y));
        return it == reserves_.end() ? ReserveUse::None : it->second;
    }
    const auto& roads() const { return roads_; }
    void append(MetroLayout other);
    const std::vector<std::size_t>& roadsIn(glm::ivec2 cell) const;

private:
    friend struct ProvinceDistricts;
    friend MetroLayout buildMetros(const terrain::Island&, const std::vector<Town>&, grid::Bounds, std::span<const Airfield>, int, std::optional<glm::dvec2>);
    std::uint64_t seed_ = 0;
    std::vector<Metro> metros_;
    std::unordered_map<std::uint64_t, DistrictTile> districts_;
    std::unordered_map<std::uint64_t, ReserveUse> reserves_;
    std::vector<MetroRoad> roads_;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> roadIndex_;
};

MetroLayout buildMetros(const terrain::Island& land, const std::vector<Town>& towns, grid::Bounds bounds, std::span<const Airfield> fields = {}, int population = 0,
                        std::optional<glm::dvec2> centreHint = {});

}                   
