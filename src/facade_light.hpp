#pragma once
#include <glm/glm.hpp>

#include <array>
#include <span>

namespace fire {
// Keep the position in double precision until the camera origin is known.
// A negative radius is a temporary hole while the cut mesh is being built.
struct FacadeLight {
    glm::dvec3 centre;
    glm::vec2 front, half, offset;
    float bottom, top, radius, age;
};

struct FacadeBlock {
    static constexpr int limit=48;
    glm::vec4 header{};
    struct Patch { glm::vec4 centre, bounds, frame, span; };
    std::array<Patch,limit> patches{};

    void pack(std::span<const FacadeLight> lights,glm::dvec3 origin) {
        header.x=0;
        for (const auto& f:lights) {
            if (header.x==limit) break;
            auto& p=patches[std::size_t(header.x++)];
            p.centre={glm::vec3(f.centre-origin),f.radius};
            p.bounds={f.bottom,f.top,f.age,0.f};
            p.frame={f.front,f.half};
            p.span={f.offset,0.f,0.f};
        }
    }
};
static_assert(sizeof(FacadeBlock)==16*(1+4*FacadeBlock::limit));
}
