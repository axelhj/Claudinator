#pragma once

#include "gen/plants.hpp"
#include "plan.hpp"
#include "rng.hpp"

namespace gen {

inline bool pineTown(const town::Plan& plan, glm::dvec2 p) {
    if (plan.island().jungle()) return false;
    // All streets, gardens and parks in the same city share a palette.
    if (const auto* tile = plan.metro().tile(town::layoutAt(p)))
        return rng::hash(plan.seed(), 0xC17A, tile->metro) % 7 == 0;
    const auto hood = plan.region(p).hood;
    if (hood < 0) return false;
    const int townId = plan.hoods()[std::size_t(hood)].town;
    return townId > 0 && rng::hash(plan.seed(), 0xC17B, townId) % 7 == 0;
}

inline bool isPalmModel(Model m) { return m >= Model::PalmA && m <= Model::PalmC; }
inline bool isPineModel(Model m) { return (m >= Model::PineA && m <= Model::PineC) || m == Model::GrandPine; }

inline Model leafyTree(Rng& r) {
    return r.chance(.31f) ? Model(int(Model::LiveOakA) + int(r.below(2)))
                          : Model(int(Model::BroadleafA) + int(r.below(3)));
}

inline Model urbanTree(Rng& r, bool conifers, bool coastal) {
    const float u = r.uniform();
    if (u < (conifers ? .69f : .024f)) return Model(int(Model::PineA) + int(r.below(3)));
    if (u > (conifers ? .96f : coastal ? .49f : .72f)) return Model(int(Model::PalmA) + int(r.below(3)));
    return leafyTree(r);
}

inline Model townTree(Rng& r, const town::Plan& plan, glm::dvec2 p) {
    if (plan.island().jungle()) return r.chance(.43f) ? Model(int(Model::PalmA)+int(r.below(3))) : leafyTree(r);
    return urbanTree(r, pineTown(plan, p), plan.island().shore(p) < 380.);
}

inline Model matureTree(Model m) {
    return isPineModel(m) ? Model::GrandPine : Model::GrandHardwood;
}

} // namespace gen
