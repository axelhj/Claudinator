#pragma once

#include "gen/building.hpp"

#include <glm/glm.hpp>

#include <cstdint>

namespace gen {

// One building in a cell: its lot centred on the origin with the street side at +z (front 0),
// placed at `centre` (cell-local xz) with +z turned to `forward`; its own seed; the absolute y of
// the pad top (where the building starts) and of the footing.
struct Placement {
    BuildingType type = BuildingType::Office;
    Footprint lot;        // what the building is generated in (a plot, or a part of one)
    Footprint footprint;  // the ground it covers, same frame as lot
    glm::vec2 centre{0.0f}, forward{0.0f, 1.0f};
    std::uint64_t seed = 0;
    float base = 0.0f, footing = 0.0f;
    int plot = -1;  // base-plan or tile-local plot identity; -1 = none
};

}  // namespace gen
