#pragma once
#include "gen/shopfront.hpp"
#include <doctest.h>

inline void checkShopSigns() {
    const Wall wall{Frame{}, 35.6f};
    gen::FacadeSpec f;
    f.groundOwn = f.door = true;
    f.doorSpec = f.ground = gen::defaultWindow(gen::WindowKind::Storefront);
    f.doorSpec.door = true;
    f.floors = 1;
    for (int seed = 0; seed < 80; ++seed) {
        f.seed = seed;
        f.frenchBalconies = seed % 2;
        for (int lod : {0, 1}) {
            std::vector<Vertex> vertices;
            MeshBuilder mesh(vertices);
            gen::buildFacade(mesh, wall, f, 0, lod);
            gen::shopfront(mesh, wall, f, f.seed, lod);
            float left = 0.f;
            int panes = 0;
            for (std::size_t i = 0; i + 5 < vertices.size(); ++i) {
                const auto& sign = vertices[i];
                if (sign.material != unsigned(Material::Sign)) continue;
                // The board is centred over this run of bays.
                const float right = sign.pos.x + vertices[i+1].pos.x - left;
                const float width = float((sign.windowId >> 4) & 255u) * .1f;
                CHECK(vertices[i+1].uv.x == doctest::Approx(width));
                const auto shop = (sign.windowId >> 12) & 31u;
                for (const auto& pane : vertices) {
                    if (pane.material != unsigned(Material::Glass) || pane.pos.x < left || pane.pos.x > right) continue;
                    CHECK(((pane.windowId >> 1) & 31u) == shop);
                    ++panes;
                }
                left = right;
                i += 5;
            }
            int cloth = 0;
            for (const auto& v : vertices) cloth += v.material == unsigned(Material::Cloth);
            if (lod) CHECK(cloth == 12 * 8 * 3);
            else CHECK(cloth > 12 * 8 * 3);
            CHECK(left == doctest::Approx(wall.width));
            CHECK(panes == 12 * 6);
        }
    }
}
