                                                                                              
                                                                                         
                                                                                               
                                                                                               
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"

#include <vector>

namespace gen {

inline constexpr double kGrassPitch = 0.8;                                                   

// Every range is a slice of the same mesh. Extra strips fade, then the
// outer two long strips, leaving the middle layer over the whole meadow.
// Match the two short-strip bands in pbr.vert.
inline constexpr std::uint32_t kGrassInner = 16u, kGrassOuter = 64u;
inline constexpr std::uint32_t kGrassRows = 3, kGrassExtra = 9;
inline constexpr float kGrassInnerEnd = 17.f, kGrassOuterEnd = 25.f;
inline constexpr glm::vec2 kGrassCentreFade{63.f, 88.f};
inline constexpr bool plantedGrass(Model m) { return m == Model::GrassA || m == Model::GrassB; }
inline constexpr glm::vec2 plantVisibility(Model m) {
    if (plantedGrass(m)) return kGrassCentreFade;
    if (!groundDetail(m)) return {320.f,450.f};
    if (m==Model::Brushwood || m==Model::PineLitter) return {10.f,18.f};
    if (m==Model::ElephantEar || m==Model::Heliconia) return {28.f,44.f};
    return {20.f,35.f};
}
struct GrassIndices { std::uint32_t first, count; };
inline constexpr GrassIndices grassIndices(float nearest) {
    if (nearest >= kGrassCentreFade.y) return {0,0};
    if (nearest >= kGrassFar) return {6,6};
    const auto tiers = unsigned(nearest < kGrassInnerEnd) + unsigned(nearest < kGrassOuterEnd);
    return {0,6 * (kGrassRows + tiers * kGrassExtra)};
}

struct CropField;
void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings,
              const std::vector<CropField>* planted = nullptr);

}                  
