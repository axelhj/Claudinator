#pragma once

#include "noise.hpp"
#include "terrain.hpp"

#include <algorithm>

namespace gen {

// Use world coordinates so openings agree across cell seams, distant canopy,
// saplings and the near grass grid. Two scales give small bays in the treeline.
struct Meadow {
    float opening = 0.f;
    float shore = 0.f;
};

inline double uplandShore(const terrain::Island& land, glm::dvec2 p) {
    const auto& lake = land.inlandLake();
    if (!lake || glm::any(glm::lessThan(p, lake->lo - 80.)) ||
        glm::any(glm::greaterThan(p, lake->hi + 80.))) return 0.;
    double water = 0.;
    for (const glm::dvec2 offset : {glm::dvec2(65., 0.), {-65., 0.}, {0., 65.}, {0., -65.}})
        water = std::max(water, lake->depth(p + offset));
    return glm::smoothstep(0., 4., water);
}

inline Meadow meadowAt(const terrain::Island& land, glm::dvec2 p, double upland) {
    const auto seed = land.seed() + 0x9EAD;
    const double shape = noise::gradient(seed, p / 139.) + .29 * noise::gradient(seed + 1, p / 39.);
    const double glade = glm::smoothstep(.26, .48, shape);
    // Keep some wooded promontories. The spill lake has a smaller fringe
    // because its original forest banks also support secluded cottages.
    double edge = .71 * upland;
    if (const auto* lake = land.ponds().at(p, 120.); lake && !lake->urban) {
        if (lake->islet > 0. && lake->inland(p) >= 0.) return {};
        const double width = (66. + 36. * glm::smoothstep(35., 310., lake->half.x)) *
                             std::clamp(1. + shape * .55, .50, 1.17);
        edge = 1. - glm::smoothstep(.47 * width, width, lake->bank(p));
    } else if (const auto pool=land.smallLake(p,28.)) {
        // Keep small, irregular clearings. Allow a wooded side to reach
        // down to the pool while the opposite margin opens to long grass.
        const auto d=p-pool->centre;
        const double side=glm::dot(pool->axis,d)/pool->half.x;
        const double width=std::clamp(14.+7.*side+13.*shape,5.,28.);
        edge=std::max(edge,1.-glm::smoothstep(.24*width,width,pool->bank(p)));
    }
    const double shore = edge * glm::smoothstep(-.55, -.25, shape);
    return {float(std::max(glade, shore)), float(shore)};
}

inline Meadow meadowAt(const terrain::Island& land, glm::dvec2 p) {
    return meadowAt(land, p, uplandShore(land, p));
}

inline float streamBank(const terrain::RiverSample& river) {
    if (river.kind != terrain::Watercourse::Stream || river.signedBankDistance < 0.) return 0.f;
    return float(1. - glm::smoothstep(8., 21., river.signedBankDistance));
}

inline glm::vec3 meadowTint(float opening) {
    return glm::mix(glm::vec3(1.f), glm::vec3(1.09f, 1.18f, .88f), opening);
}

} // namespace gen
