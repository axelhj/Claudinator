#pragma once
#include "gen/shopfront.hpp"
#include "mesh_checks.hpp"
#include <doctest.h>
#include <set>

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

TEST_CASE("shopfront shades match across distances, clear the doorway and carry two-sided trade signs") {
    gen::FacadeSpec f;
    f.groundOwn = f.door = true;
    f.ground = f.doorSpec = gen::defaultWindow(gen::WindowKind::Storefront);
    f.doorSpec.door = true;
    f.floors = 1;
    f.corner = .45f;
    const Wall wall{Frame{}, 18.9f};
    const auto bays = repeatAlong(wall.width - f.corner*2.f, f.bay);
    const float door = f.corner + bays.centre(bays.count / 2);
    std::set<int> cuts;
    int withSign = 0;
    std::size_t total[2]{};
    for (unsigned seed = 0; seed < 80; ++seed) {
        f.seed = seed;
        f.frenchBalconies = seed%2;
        f.groundHeight = f.frenchBalconies ? 3.75f : 4.65f;
        std::vector<float> silhouette(bays.count,0.f);
        for (int lod : {0,1,2}) {
            std::vector<Vertex> vertices;
            MeshBuilder mesh(vertices);
            gen::shopfront(mesh, wall, f, seed, lod);
            if (lod == 2) {
                CHECK(vertices.empty());
                continue;
            }
            mesh_checks::checkValid(vertices);
            total[lod] += vertices.size();
            int left = 0, right = 0, violations = 0;
            std::vector<float> edge(bays.count,0.f);
            for (const auto& v : vertices) {
                if (v.material == unsigned(Material::Lamp)) {
                    left += v.normal.x < -.999f;
                    right += v.normal.x > .999f;
                }
                if (v.pos.y < 2.399f && std::abs(v.pos.x-door) < 1.2f) ++violations;
                if (v.material != unsigned(Material::Cloth)) continue;
                if (v.pos.y < 2.399f || v.pos.z > 1.5f) ++violations;
                const int i = int((v.pos.x-f.corner)/bays.step);
                if (i<0 || i>=bays.count) ++violations;
                else edge[i] = std::max(edge[i], v.pos.z);
            }
            CHECK(violations == 0);
            CHECK(left == right);
            if (lod == 0) {
                withSign += left > 0;
                for (const auto reach : edge) {
                    CHECK(reach > .8f);
                    cuts.insert(int(std::round(reach*10.f)));
                }
                silhouette = edge;
            } else {
                CHECK(left == 0);
                for (int i = 0; i < bays.count; ++i) CHECK(std::abs(edge[i] - silhouette[i]) < .01f);
            }
        }
    }
    CHECK(withSign > 20);
    CHECK(cuts.size() >= 4);
    // Mean cost over six bays per test frontage. Keep silhouettes cheap
    // when an entire block switches to the middle mesh.
    CHECK(total[0] < 80u * 6 * 450);
    CHECK(total[1] < 80u * 6 * 60);
}
