#pragma once

#include "rng.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace phys {

// Uniform centres, one in each 200 m square. A kilometre of road sweeps
// 1,000 m * E[diameter] = 20,000 m², or half a patch on average, in any
// direction. Neighbouring wheels, vehicles and return visits see one field.
struct BlackIce {
    std::uint64_t seed{};
    bool winter=false;
    static constexpr double spacing=200.,maxRadius=17.;
    struct Patch { glm::dvec2 centre; double radius; float grip; };

    Patch patch(int x,int z) const {
        Rng r(rng::hash(seed,0x1CEB4,x,z));
        const auto centre=spacing*(glm::dvec2(x,z)+glm::dvec2{r.uniform(),r.uniform()});
        return {centre,r.uniform(3.f,float(maxRadius)),r.uniform(.19f,.36f)};
    }

    float grip(glm::dvec2 at) const {
        if (!winter) return 1.f;
        const auto lo=glm::ivec2(glm::floor((at-maxRadius)/spacing));
        const auto hi=glm::ivec2(glm::floor((at+maxRadius)/spacing));
        float scale=1.f;
        for (int j=lo.y;j<=hi.y;++j) for (int i=lo.x;i<=hi.x;++i) {
            const auto ice=patch(i,j);
            const auto d=ice.centre-at;
            const auto d2=glm::dot(d,d);
            if (d2>=ice.radius*ice.radius) continue;
            const float edge=glm::smoothstep(0.f,1.f,float(ice.radius-std::sqrt(d2)));
            scale=std::min(scale,glm::mix(1.f,ice.grip,edge));
        }
        return scale;
    }
};

} // namespace phys
