// Building showcase on the plaza's west lot (gen::kShowcaseLot): an ImGui panel to pick the
// type, seed and LOD, reroll, and edit the main params of the current building.
#pragma once

#include "gen/building.hpp"
#include "scene.hpp"

#include <cstdint>
#include <vector>

class Showcase {
public:
    // Starts with a building of `type` (nullptr = none shown).
    Showcase(const gen::BuildingType* type, std::uint64_t seed, int lod);

    // The panel; true when the mesh changed (fetch it with mesh()).
    bool drawPanel();
    // The current building's vertices (empty when hidden).
    std::vector<Vertex> mesh();

private:
    void reroll();  // params from (type, seed)
    bool editParams();

    bool shown_ = false;
    gen::BuildingType type_ = gen::BuildingType::Office;
    std::uint64_t seed_ = 1;
    int lod_ = 0;
    gen::BuildingParams params_;
    std::size_t vertices_ = 0;
};
