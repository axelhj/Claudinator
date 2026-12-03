// Buildings and local roads planned once per 2 km district tile, on demand.
#pragma once

#include "gen/placement.hpp"
#include "grid.hpp"
#include "metro.hpp"
#include "plots.hpp"
#include "roads.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace town {

class Plan;

// Both adjacent districts independently obtain the same crossing point.
std::vector<Road> metroSeams(const Plan& plan, glm::ivec2 cell);
District settlementDistrict(const Plan& plan, glm::ivec2 cell);

inline constexpr int kCellsPerLayoutSide = int(kLayoutSize / grid::kCellSize);

struct LayoutPlacements {
    struct Entry {
        std::once_flag ready;
        std::vector<gen::Placement> buildings;
    };
    std::array<Entry, kCellsPerLayoutSide * kCellsPerLayoutSide> cells;
};

struct LayoutTile {
    glm::ivec2 cell;
    District use = District::Rural;
    std::vector<Road> roads;
    std::vector<Plot> plots;
    std::vector<Neighbourhood> hoods;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> byCell;
    std::unique_ptr<LayoutPlacements> buildings = std::make_unique<LayoutPlacements>();
};

class LayoutCache {
public:
    std::shared_ptr<const LayoutTile> get(const Plan& plan, glm::ivec2 cell) const;

private:
    struct Entry {
        std::shared_ptr<const LayoutTile> tile;
        std::uint64_t used = 0;
    };
    struct Shard {
        std::mutex mutex;
        std::unordered_map<std::uint64_t, Entry> entries;
        std::uint64_t clock = 0;
    };
    mutable std::array<Shard, 8> shards_;
};

struct RoadRef {
    const Road* road;
    std::uint64_t seedId;  // existing array index, or the tile road's stable identity
};

struct RoadView {
    std::vector<std::shared_ptr<const LayoutTile>> tiles;
    std::vector<RoadRef> roads;
};

struct PlotRef {
    const Plot* plot;
    const Neighbourhood* hood;
    int index;  // base plan index, or a negative tile-local identity below -1
};

struct PlotView {
    std::shared_ptr<const LayoutTile> tile;
    std::vector<PlotRef> plots;
};

grid::Zone districtZone(District district);

}  // namespace town
