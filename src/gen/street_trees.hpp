#pragma once

#include "gen/tree_habitat.hpp"

namespace gen {

inline bool cityStreet(const town::Plan& plan,glm::dvec2 p) {
    // Includes residential streets inside a metro. Independent villages
    // and outlying country lanes retain the local woodland palette.
    if (plan.metro().tile(town::layoutAt(p))) return true;
    const auto id=town::hoodAt(plan.island(),plan.hoods(),p).hood;
    if (id<0) return false;
    const auto& hood=plan.hoods()[std::size_t(id)];
    if (hood.village || hood.archipelago) return false;
    return !hood.suburb || (std::size_t(hood.town)<plan.towns().size() && plan.towns()[hood.town].city);
}

// An avenue repeats one species. Keep the replacement consistent along
// its length, but retain an occasional conifer per individual planting.
// Root coordinates agree across streaming windows, mesh and impostor LODs.
inline Model streetTree(const town::Plan& plan,glm::dvec2 root,Model species,std::uint64_t row) {
    if (!pine(species) || !cityStreet(plan,root)) return species;
    if (rng::hash(plan.seed(),0x75A1,int(std::floor(root.x)),int(std::floor(root.y)))%100==0) return species;
    Rng choice(rng::hash(plan.seed(),0x73A5,row,int(species)));
    return leafyTree(choice);
}

}
