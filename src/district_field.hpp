#pragma once

#include "metro.hpp"

#include <array>

namespace town {

// The land use survey owns the anchors. A neighbourhood may extend
// across a streaming tile without moving any of the street connections.
struct DistrictMix {
    std::array<float,std::size_t(District::Count)> weights{};
    District dominant;
    bool compact; // Denser street frontages share a continuous district boundary.
    float intensity; // Fraction of urban cover in the distant terrain and night atlas.
};

class DistrictField {
    struct Anchor {
        glm::dvec2 offset;
        District use;
        bool compact;
        float gain;
    };
    std::array<Anchor,9> anchors_;
    glm::dvec2 centre_;
    int count_=0;
public:
    DistrictField(const MetroLayout& layout,const DistrictTile& tile);
    DistrictMix sample(glm::dvec2 p) const;
};

}
