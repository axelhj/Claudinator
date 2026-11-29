// Hair up close (pure; human_head.cpp calls it when SkinBuilder::detail > 1): strands, not a
// shell. Several hundred clumps root over the hair's part of the scalp, each a tapered
// two-sided ribbon that runs along the scalp (combed down and back, the front swept back on
// short hair, parted to the sides on long), lifted a little more as it goes, then falls
// (bobs and long hair) or gathers at the tie (ponytails, buns). Shaded as hair in pbr.frag
// (Material::Cloth with kHairStrand set in windowId: uv.x across the ribbon, uv.y along it).
#pragma once

#include "anim/human_mesh.hpp"

#include <functional>

namespace anim {

inline constexpr std::uint32_t kHairStrand = 1u << 30;  // windowId flag (pbr.frag: kHairStrand)

struct Scalp {
    std::function<glm::vec3(float theta, float phi, float lift)> at;  // human_head's head surface
    std::function<Bind(glm::vec3)> bindAt;                            // the head's binding there
    std::function<float(float theta)> hairline;                       // lowest phi of the hair
    glm::vec3 centre{0.0f}, radii{0.1f};
    float scale = 1.0f;     // stature / 1.8 m
    float hatLine = 2.0f;   // phi above which a hat hides the scalp (none: > pi / 2)
    glm::vec3 tie{0.0f};    // where a ponytail or bun gathers
};

void hairStrands(SkinBuilder& b, const Look& look, const Scalp& scalp);

}  // namespace anim
