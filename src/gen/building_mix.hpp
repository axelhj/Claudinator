#pragma once

#include "gen/building.hpp"
#include "metro.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

struct Mix {
    float build;
    std::array<float, kBuildingTypes> weight;
};
constexpr std::array<Mix, 5> kMixes{{
    {0.95f, {0.35f, 0.65f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {0.93f, {0.97f, 0.03f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {0.75f, {0.03f, 0.0f, 0.91f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {0.75f, {0.10f, 0.0f, 0.0f, 0.0f, 0.90f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {1.0f, {0.0f, 0.0f, 0.30f, 0.70f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
}};
constexpr Mix kSuburb{0.85f, {0.0f, 0.0f, 0.08f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.92f, 0.0f}};
constexpr Mix kDense{0.9f, {0.02f, 0.0f, 0.98f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
constexpr Mix kMetroCore{1.0f, {0.32f, 0.39f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.29f, 0.0f, 0.0f}};
constexpr Mix kMetroMidtown{0.97f, {0.42f, 0.13f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.0f, 0.0f}};
constexpr Mix kMetroHousing{0.93f, {0.0f, 0.56f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.44f, 0.0f, 0.0f}};
constexpr Mix kMetroSuburb{0.88f, {0.0f, 0.0f, 0.58f, 0.0f, 0.0f, 0.0f, 0.0f, 0.31f, 0.11f, 0.0f}};
constexpr float kTightPull = 3.4f;
constexpr Mix kCentre{0.95f, {0.4f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.6f, 0.0f, 0.0f}};
constexpr Mix kCity{0.95f, {0.4f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.35f, 0.0f, 0.0f}};
constexpr Mix kLowDowntown{0.9f, {0.35f, 0.0f, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.45f, 0.0f, 0.0f}};
BuildingType pickType(float sample, const Mix& mix) {
    float total = 0.0f;
    for (float w : mix.weight) total += w;
    float u = sample * total;
    for (int t = 0; t < kBuildingTypes; ++t) {
        u -= mix.weight[std::size_t(t)];
        if (u < 0.0f) return BuildingType(t);
    }
    return BuildingType::Office;
}

// Keep a compact skyline around each employment centre. Away from the
// centres, shared block noise creates occasional clusters of apartments
// separated by lower streets. All building LODs use this selection.
inline float towerWeight(const town::Metro& metro, town::District use, glm::dvec2 p, float patch) {
    double distance = glm::distance(metro.centre,p);
    for (const auto& hub : metro.centres) distance = std::min(distance,glm::distance(p,hub));
    const auto core = float(1.-glm::smoothstep(325.,1650.,distance));
    const auto cluster = glm::smoothstep(.06f,.39f,patch);
    if (use==town::District::Downtown) return .09f + 1.65f*core + .56f*cluster;
    if (use==town::District::InnerResidential) return .006f + .17f*core + .39f*cluster*cluster;
    return .023f + .68f*core + .51f*cluster;
}

} // namespace
} // namespace gen
