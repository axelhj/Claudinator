#pragma once
#include "gen/exterior_detail.hpp"
#include "gen/house_finish.hpp"
#include <doctest.h>

inline void checkWindowGardens() {
    const auto window = gen::defaultWindow(gen::WindowKind::Sash);
    int gardens = 0;
    for (unsigned seed = 0; seed < 80; ++seed) {
        for (int lod : {0, 1, 2}) {
            std::vector<Vertex> vertices;
            MeshBuilder mesh(vertices);
            gen::windowGarden(mesh, Frame{}, {{0, 0}, {3, 3}}, window, seed, lod);
            CHECK(mesh.windowId == 0);
            if (lod == 2) CHECK(vertices.empty());
            int leaves = 0, flowers = 0;
            bool box = false;
            for (const auto& v : vertices) {
                box |= v.material == unsigned(Material::Hedge);
                if (v.material != unsigned(Material::Leaves)) continue;
                CHECK(v.pos.z > 0.f);
                CHECK(v.pos.z <= .5f);
                CHECK(v.uv == glm::round(v.uv));
                leaves += (v.windowId & 15u) == gen::plant::kSmallLeaves;
                flowers += (v.windowId & 15u) == gen::plant::kFlowers;
            }
            if (box && lod == 0) {
                ++gardens;
                CHECK(leaves > 0);
                CHECK(flowers > 0);
            } else CHECK(leaves + flowers == 0);
        }
    }
    CHECK(gardens > 10);
}
