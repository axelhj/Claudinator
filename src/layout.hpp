                                                                            
#pragma once

#include "gen/placement.hpp"
#include "grid.hpp"
#include "metro.hpp"
#include "plots.hpp"
#include "precinct.hpp"
#include "roads.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace town {

class Plan;

                                                                        
std::vector<Road> metroSeams(const Plan& plan, glm::ivec2 cell);
District settlementDistrict(const Plan& plan, glm::ivec2 cell);

inline constexpr int kCellsPerLayoutSide = int(kLayoutSize / grid::kCellSize);

struct LayoutPlacements {
    std::once_flag plotsReady,officeReady;
    std::optional<Precinct> office;
    struct Entry {
        std::once_flag ready,alleyReady;
        std::vector<gen::Placement> buildings;
        std::vector<std::uint8_t> alleyWalls;
    };
    std::array<Entry, kCellsPerLayoutSide * kCellsPerLayoutSide> cells;
};

struct LayoutTile {
    glm::ivec2 cell;
    District use = District::Rural;
    RoadNet streets;
    std::vector<Plot> plots;
    std::vector<Plot> mergedLots;
    std::vector<Neighbourhood> hoods;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> byCell;
    std::unique_ptr<LayoutPlacements> buildings = std::make_unique<LayoutPlacements>();
};

class LayoutCache {
public:
    std::shared_ptr<const LayoutTile> get(const Plan& plan, glm::ivec2 cell, bool plots) const;

private:
    struct Entry {
        std::shared_ptr<LayoutTile> tile;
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
    std::uint64_t seedId;                                                             
};

struct RoadView {
    std::vector<std::shared_ptr<const RoadNet>> tiles;
    std::vector<RoadRef> roads;
};

struct PlotRef {
    const Plot* plot;
    const Neighbourhood* hood;
    int index;                                                                
};

struct PlotView {
    std::shared_ptr<const LayoutTile> tile;
    std::vector<PlotRef> plots;
};

grid::Zone districtZone(District district);

}                   
