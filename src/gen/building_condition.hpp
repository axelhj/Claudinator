#pragma once

#include "gen/building.hpp"

namespace gen {
enum class Condition { Maintained, Worn, Neglected };

// One stable draw per property, independent of elevation, LOD and streaming order.
// Neglected sites are a subset of weathered sites, never an additional quota.
constexpr Condition buildingCondition(BuildingType type, std::uint64_t seed) {
    const bool commercial = type==BuildingType::Office || type==BuildingType::HighRise ||
                            type==BuildingType::Civic;
    const bool utility = type==BuildingType::Shed || type==BuildingType::Warehouse ||
                         type==BuildingType::Barn || type==BuildingType::Flex;
    const auto roll = rng::hash(seed,0x7EA4) % 100;
    if (roll < (commercial ? 1u : utility ? 4u : 2u)) return Condition::Neglected;
    if (roll < (commercial ? 10u : utility ? 19u : 16u)) return Condition::Worn;
    return Condition::Maintained;
}
}
