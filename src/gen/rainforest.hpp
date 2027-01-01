#pragma once

#include "gen/tree_habitat.hpp"
#include "gen/vegetation.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace gen::rainforest {

inline double cover(std::uint64_t seed,glm::dvec2 p,double treeline) {
    const auto wet=noise::fbm(seed,p/584.,3);
    const auto thicket=noise::fbm(seed+2,p/113.,3);
    const double gap=glm::smoothstep(.26,.55,thicket-.49*wet);
    const double crown=.91+.08*glm::smoothstep(-.30,.26,wet);
    return treeline*(crown-.76*gap);
}

inline glm::vec3 floorTint(std::uint64_t seed,glm::dvec2 p) {
    const auto damp=glm::smoothstep(-.28f,.22f,float(noise::gradient(seed+41,p/970.)));
    return glm::mix(glm::vec3(.85f,.95f,.77f),glm::vec3(.63f,.94f,1.08f),damp);
}

inline Model canopy(const town::Plan& plan,glm::dvec2 p,double height,Rng& r) {
    const bool wet=height<24. || plan.island().shore(p)<640.;
    const float palms=plan.island().regional() ? float(terrain::geography::at(plan.seed(),p).palms) : 1.f;
    if (r.chance((wet ? .47f : .22f)*palms)) return Model(int(Model::PalmA)+int(r.below(3)));
    return r.chance(.62f) ? Model::Ficus : leafyTree(r,true);
}

inline glm::vec3 foliage(Rng& r,float tone,float age) {
    const auto tips=glm::clamp(.17f+.56f*(1.f-age)+r.uniform(-.24f,.32f),0.f,1.f);
    return tone*glm::mix(glm::vec3(.49f,.79f,.84f),glm::vec3(.86f,1.2f,.74f),tips);
}

inline void crown(Model& m,float& scale,glm::vec3& tint,float age,float tone,bool wild,Rng& r) {
    tint=foliage(r,tone,age);
    if (!wild) return;
    const bool palm=isPalmModel(m);
    if (!palm && r.chance(.12f+.095f*age)) {
        m=Model::GrandHardwood;
        scale=matureScale(m,matureSize(27.f,42.f,r.uniform()));
        return;
    }
    const float h=palm ? r.uniform(11.f,24.f) : glm::mix(13.5f,25.f,age)*r.uniform(.76f,1.23f);
    scale=std::min(palm ? 2.25f : 2.43f,matureScale(m,h));
}
}
