#pragma once

#include "gen/tree_habitat.hpp"
#include "gen/vegetation.hpp"
#include "gen/upland.hpp"

#include <unordered_map>

namespace gen {

struct Stand { Model lead; float age; };
using Stands=std::unordered_map<std::uint64_t,Stand>;
Stand standAt(Stands& stands,const town::Plan& plan,glm::dvec2 p);

// Draw these samples in the same order for the full tree and the horizon.
struct TreeGrowth {
    float tone, yaw, scale;
};

inline TreeGrowth treeGrowth(Model& model,float age,float height,bool jungle,bool garden,
                             std::uint64_t seed,glm::ivec2 square,Rng& r) {
    TreeGrowth tree{r.uniform(.85f,1.1f),r.uniform(0.f,6.2831853f),glm::mix(.55f,1.75f,age)*r.uniform(.75f,1.16f)};
    if (pine(model)) tree.scale*=1.f+.18f*glm::smoothstep(60.f,240.f,height);
    if (!jungle) tree.scale*=upland::stature(height);
    const auto pick=rng::hash(seed,0xC208,square.x,square.y);
    if (!jungle && !isPalmModel(model) && pick%100<(garden ? 16u : 4u) && height<570.f) {
        model=matureTree(model);
        tree.scale=matureScale(model,matureSize(28.f,35.f,float((pick>>12)%8)/7.f));
    }
    return tree;
}

}
