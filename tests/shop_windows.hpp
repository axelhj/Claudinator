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
            CHECK(left == doctest::Approx(wall.width));
            CHECK(panes == 12 * 6);
        }
    }
}

inline void checkShopAwnings() {
    gen::FacadeSpec f;
    f.groundOwn = f.door = true;
    f.ground = f.doorSpec = gen::defaultWindow(gen::WindowKind::Storefront);
    f.doorSpec.door = true;
    f.floors = 1;
    f.corner = .45f;
    const Wall wall{Frame{}, 18.9f};
    const auto bays = repeatAlong(wall.width - f.corner*2.f, f.bay);
    const float door = f.corner + bays.centre(bays.count / 2);
    std::set<int> depths, widths;
    std::set<float> tones;
    int withSign = 0, stores = 0, shades = 0;
    std::size_t total[2]{};
    for (unsigned seed = 0; seed < 80; ++seed) {
        f.seed = seed;
        f.frenchBalconies = seed%2;
        f.groundHeight = f.frenchBalconies ? 3.75f : 4.65f;
        std::vector<glm::vec4> silhouette;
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
            std::vector<glm::vec4> edge;
            int signs=0;
            for (const auto& v : vertices) {
                if (v.material == unsigned(Material::Sign)) ++signs;
                if (v.material == unsigned(Material::Lamp)) {
                    left += v.normal.x < -.999f;
                    right += v.normal.x > .999f;
                }
                if (v.pos.y < 2.399f && std::abs(v.pos.x-door) < 1.2f) ++violations;
                if (v.material != unsigned(Material::Cloth)) continue;
                if (v.pos.y < 2.399f || v.pos.z > 1.5f) ++violations;
                if (v.pos.x<f.corner || v.pos.x>wall.width-f.corner) ++violations;
                if (v.color.r!=v.color.g || v.color.g!=v.color.b) ++violations;
                if (v.pos.z>.8f && v.normal.z>.999f && v.normal.y==0.f)
                    edge.emplace_back(v.pos,v.color.r);
            }
            CHECK(violations == 0);
            CHECK(left == right);
            if (lod == 0) {
                withSign += left > 0;
                // One flat, single-colour hem per shaded store.
                REQUIRE(edge.size()%6==0);
                CHECK(edge.size()<=std::size_t(signs));
                stores+=signs/6;
                shades+=int(edge.size()/6);
                for (std::size_t i=0;i<edge.size();i+=6) {
                    for (int j=1;j<6;++j) CHECK(edge[i+j].w==edge[i].w);
                    depths.insert(int(std::round(edge[i].z*10.f)));
                    widths.insert(int(std::round(edge[i+1].x-edge[i].x)));
                    tones.insert(edge[i].w);
                }
                silhouette = edge;
            } else {
                CHECK(left == 0);
                CHECK(edge==silhouette);
            }
        }
    }
    CHECK(withSign > 20);
    CHECK(shades>stores*.3f);
    CHECK(shades<stores*.6f);
    CHECK(depths.size()>=4);
    CHECK(widths.size()>=4);
    REQUIRE(tones.size()==3);
    CHECK(*tones.begin()<.05f);
    CHECK(*tones.rbegin()>.8f);
    // Mean cost over six bays per test frontage. Keep silhouettes cheap
    // when an entire block switches to the middle mesh.
    CHECK(total[0] < 80u * 6 * 450);
    CHECK(total[1] < 80u * 6 * 60);
}
