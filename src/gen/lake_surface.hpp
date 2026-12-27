#pragma once

#include "plan.hpp"
#include "gen/pond_surface.hpp"
#include "scene.hpp"

#include <algorithm>
#include <array>

namespace gen {

inline void addLakeSurface(std::vector<Vertex>& out, const town::Plan& plan, glm::dvec2 origin, double size) {
    addPondSurface(out,plan.island().ponds(),origin,size);
    if (!plan.lake()) return;
    const auto& lake = *plan.lake();
    const auto lo = glm::max(origin, lake.lo), hi = glm::min(origin + size, lake.hi);
    if (glm::any(glm::greaterThanEqual(lo, hi))) return;
    const auto min = glm::ivec2((lo - lake.origin) / town::Lake::kPitch);
    const auto max = glm::ivec2((hi - lake.origin) / town::Lake::kPitch);
    const auto vertex = [&](int x, int z) {
        const auto p = lake.origin + glm::dvec2(x, z) * town::Lake::kPitch - origin;
        const float h = lake.depths[std::size_t(z * town::Lake::kSide + x)];
        return Vertex{{float(p.x), lake.surface, float(p.y)}, {0.0f, 1.0f, 0.0f}, {h, 0.0f},
                      {1.0f, 1.0f, 1.0f}, std::uint32_t(Material::LakeWater), 0};
    };
    const auto clip = [&](std::array<Vertex, 3> face) {
        std::array<Vertex, 4> wet;
        std::size_t n = 0;
        for (std::size_t i = 0; i < face.size(); ++i) {
            const auto& a = face[i];
            const auto& b = face[(i + 1) % face.size()];
            if (a.uv.x > 0.0f) wet[n++] = a;
            if ((a.uv.x > 0.0f) == (b.uv.x > 0.0f)) continue;
            auto edge = a;
            edge.pos = glm::mix(a.pos, b.pos, a.uv.x / (a.uv.x - b.uv.x));
            edge.pos.y = lake.surface;
            edge.uv.x = 0.0f;
            wet[n++] = edge;
        }
        for (std::size_t i = 1; i + 1 < n; ++i) out.insert(out.end(), {wet[0], wet[i], wet[i + 1]});
    };
    for (int z = min.y; z < max.y; ++z)
        for (int x = min.x; x < max.x; ++x) {
            const Vertex a = vertex(x, z), b = vertex(x + 1, z), c = vertex(x, z + 1), d = vertex(x + 1, z + 1);
            clip({a, c, b});
            clip({b, c, d});
        }
}

}                  
