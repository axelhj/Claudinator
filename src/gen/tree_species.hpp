#pragma once

#include "gen/tree.hpp"

namespace gen::species {

// Each species has its own branch skeleton. Vary the width along the
// leader, and let the ends of limbs rise or droop with distance from it.
// The same shape and pigment are applied to the fine interior shoots.
struct Form {
    std::uint64_t seed;
    float height, width, flare, rise;
    glm::vec3 foliage, bark;
};

inline Form form(Model model,TreeSeason season) {
    switch (model) {
        case Model::SilverBirch: return {101,1.42f,.74f,.012f,-.044f,{.88f,1.14f,.77f},{2.1f,2.4f,2.54f}};
        case Model::RedMaple: return {102,1.09f,1.13f,-.011f,.025f,
            season==TreeSeason::Autumn ? glm::vec3(1.47f,.36f,.42f) : glm::vec3(.86f,.93f,1.01f),{.83f,.8f,.78f}};
        case Model::Willow: return {103,1.12f,1.21f,.01f,-.14f,{1.14f,1.21f,.75f},{.79f,.84f,.72f}};
        case Model::Poplar: return {104,1.72f,.72f,-.009f,.15f,{.93f,1.01f,.87f},{1.17f,1.24f,1.16f}};
        case Model::BlueSpruce: return {105,.92f,1.16f,-.018f,-.055f,{.64f,.96f,1.43f},{.88f,.92f,.9f}};
        case Model::SilverFir: return {106,1.28f,1.03f,.006f,.061f,{.75f,.91f,1.12f},{1.02f,1.14f,1.25f}};
        default: return {107,1.12f,.58f,.031f,.19f,{.57f,.73f,.52f},{.81f,.82f,.7f}};
    }
}

inline void shape(std::vector<Vertex>& mesh,Form f) {
    for (auto& v:mesh) {
        const auto p=v.pos;
        const float width=f.width+f.flare*p.y, r2=p.x*p.x+p.z*p.z;
        const float rise=f.rise*r2;
        const bool low=rise<-.62f*f.height*p.y && p.y>0.f;
        const float h=low ? .38f*f.height : f.height;
        v.pos={width*p.x,h*p.y+(low ? 0.f : rise),width*p.z};
        // Inverse transpose of the local deformation keeps smooth shading
        // consistent with the new slopes on boughs, twigs and leaf cards.
        const float slope=low ? 0.f : 2.f*f.rise;
        const auto n=v.normal;
        const auto y=(width*n.y-f.flare*(p.x*n.x+p.z*n.z))/(width*h-f.flare*slope*r2);
        v.normal=glm::normalize(glm::vec3(n.x-p.x*slope*y,width*y,n.z-p.z*slope*y));
        v.color*=v.material==std::uint32_t(Material::Bark) ? f.bark : f.foliage;
    }
}

inline std::vector<Vertex> build(Model model,TreeLook look,TreeLayers layers) {
    const auto f=form(model,look.season);
    auto tree=pine(model) ? pineTree(f.seed,false,look,layers) : broadleafTree(f.seed,false,look,layers);
    shape(tree,f);
    for (auto* detail:{layers.close,layers.inside}) if (detail) shape(*detail,f);
    return tree;
}

}
