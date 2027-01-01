#pragma once

#include "gen/plants.hpp"
#include "geography.hpp"
#include "plan.hpp"
#include "rng.hpp"

namespace gen {

// Only the upper endpoint grows. A uniform instance scale keeps the
// crown, trunk, impostor and collision shape in the same proportions.
inline float matureSize(float minimum,float maximum,float age) {
    return glm::mix(minimum,maximum*1.30f,age);
}

inline bool pineTown(const town::Plan& plan, glm::dvec2 p) {
    if (plan.island().jungle()) return false;
    const auto palette=[&](glm::dvec2 centre) {
        return rng::hash(plan.seed(),0xC17A,int(centre.x),int(centre.y))%7==0;
    };
    if (const auto* tile = plan.metro().tile(town::layoutAt(p))) {
        if (plan.frame().streaming) return palette(plan.metro().metros()[tile->metro].centre);
        return rng::hash(plan.seed(), 0xC17A, tile->metro) % 7 == 0;
    }
    const auto hood = plan.region(p).hood;
    if (hood < 0) return false;
    const int townId = plan.hoods()[std::size_t(hood)].town;
    if (plan.frame().streaming && std::size_t(townId)<plan.towns().size()) return palette(plan.towns()[townId].centre);
    return townId > 0 && rng::hash(plan.seed(), 0xC17B, townId) % 7 == 0;
}

inline bool isPalmModel(Model m) { return m >= Model::PalmA && m <= Model::PalmC; }
inline bool isPineModel(Model m) { return pine(m); }

inline Model leafyTree(Rng& r,bool tropical=false) {
    if (r.chance(.31f)) return Model(int(Model::LiveOakA)+int(r.below(2)));
    constexpr Model trees[]={Model::BroadleafA,Model::BroadleafB,Model::BroadleafC,
                             Model::SilverBirch,Model::RedMaple,Model::Poplar};
    return trees[r.below(tropical ? 3 : 6)];
}

inline Model conifer(Rng& r,bool coastal) {
    constexpr Model trees[]={Model::PineA,Model::PineB,Model::PineC,Model::BlueSpruce,Model::SilverFir};
    const auto n=r.below(5);
    return coastal && n>2 ? Model::Cypress : trees[n];
}

inline Model regionalTree(Rng& r,const town::Plan& plan,glm::dvec2 p,double height,float pine) {
    if (plan.island().regional()) {
        const auto climate=terrain::geography::at(plan.seed(),p);
        pine=terrain::geography::conifers(pine,float(height),climate.pines);
        if (height<220. && r.chance(float(.14*climate.palms*(1.-glm::smoothstep(34.,220.,height)))))
            return Model(int(Model::PalmA)+int(r.below(3)));
    }
    return r.chance(pine) ? conifer(r,height<70.) : leafyTree(r);
}

inline Model urbanTree(Rng& r, bool conifers, bool coastal,float pine=1.f,float palm=1.f) {
    const float u = r.uniform();
    if (u < std::min(.90f,(conifers ? .69f : .024f)*pine)) return conifer(r,coastal);
    if (u > 1.f-std::min(.80f,(conifers ? .04f : coastal ? .51f : .28f)*palm)) return Model(int(Model::PalmA) + int(r.below(3)));
    return leafyTree(r);
}

inline Model townTree(Rng& r, const town::Plan& plan, glm::dvec2 p) {
    const auto place=terrain::geography::at(plan.seed(),p);
    const float palm=plan.island().regional() ? float(place.palms) : 1.f;
    const float pine=plan.island().regional() ? float(place.pines) : 1.f;
    if (plan.island().jungle()) return r.chance(.43f*palm) ? Model(int(Model::PalmA)+int(r.below(3))) : leafyTree(r,true);
    return urbanTree(r,pineTown(plan,p),plan.island().shore(p)<380.,pine,palm);
}

inline Model matureTree(Model m) {
    return isPineModel(m) ? Model::GrandPine : Model::GrandHardwood;
}

}
