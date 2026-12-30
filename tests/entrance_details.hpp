#pragma once
#include "gen/exterior_detail.hpp"
#include "gen/house_finish.hpp"
#include "gen/porch_detail.hpp"
#include "mesh_checks.hpp"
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

inline void checkPorchProjection() {
    for (const auto& wall : footprintWalls({-14,-7}, {10,6}, .5f)) {
        const auto& f = wall.frame;
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        const auto face = [&] { m.face(f, {{0,0}, {3,3}}); };
        face(); // neighbouring building already in this mesh
        face();
        m.windowId = 39;
        face();
        m.windowId = 0;
        m.face(f, {{5,0}, {8,3}});
        m.surface = {Material::Glass};
        face();
        gen::porchSpill(vertices, 6, f.at(1.375f, 1.6875f, .1875f));
        constexpr unsigned light = 0x5D000000u | (278u << 14) | (155u << 5) | 3u;
        REQUIRE(vertices.size() == 30);
        for (unsigned i = 0; i < vertices.size(); ++i) {
            const unsigned expected = i/6 == 1 ? light : i/6 == 2 ? 39u : 0u;
            CHECK(vertices[i].windowId == expected);
        }
    }

    for (int lod : {0, 1, 2}) {
        for (auto type : {gen::BuildingType::Villa, gen::BuildingType::Victorian}) {
            unsigned seed = 42;
            while (gen::buildingCondition(type, seed) != gen::Condition::Maintained) ++seed;
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::generateBuilding(m, type, seed, {{-13,-13}, {13,13}}, 0, lod);
            int lamps = 0, spill = 0;
            for (const auto& v : vertices) {
                lamps += v.material == unsigned(Material::Lamp);
                spill += (v.windowId >> 24) == 0x5Du;
            }
            CHECK((lamps > 0) == (lod == 0));
            CHECK((spill > 0) == (lod == 0));
        }
    }
}

inline void checkStorefrontThreshold() {
    const auto spec = gen::defaultWindow(gen::WindowKind::Storefront);
    for (float width : {3.f, 6.f}) {
        const Rect cell{{0, 0}, {width, 4}};
        const auto inside = gen::openingIn(cell, spec).inset(spec.frame);
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::addWindowModule(m, Frame{}, cell, spec, {Material::Brick}, 1, 0);
        float left = width, right = 0;
        for (const auto& v : vertices) {
            if (v.material != unsigned(Material::Aluminum) || v.normal.z < .99f ||
                std::abs(v.pos.y - inside.min.y - .4f) > .001f) continue;
            left = std::min(left, v.pos.x);
            right = std::max(right, v.pos.x);
        }
        CHECK(left == doctest::Approx(inside.min.x));
        CHECK(right == doctest::Approx(inside.max.x));
    }
    for (int lod : {0, 1}) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::addWindowModule(m, Frame{}, {{0, 0}, {3, 4}}, spec, {Material::Brick}, 1, lod);
        bool lip = false, inset = false;
        for (const auto& v : vertices) {
            if (v.material != unsigned(Material::Aluminum) || v.normal.y < .99f ||
                v.pos.y <= .001f || v.pos.y >= .025f) continue;
            lip |= v.pos.z >= 0.f;
            inset |= v.pos.z < -.05f;
        }
        CHECK(lip == (lod == 0));
        CHECK(inset == (lod == 0));
    }
}

inline void checkPorchWoodwork() {
    std::array<std::size_t,3> garagePeak{};
    for (float half:{12.f,20.f,45.f}) for (int front=0;front<4;++front) for (int seed=0;seed<6;++seed) {
        const gen::Footprint lot{{-half,-half},{half,half}};
        const auto v=gen::randomBuilding(gen::BuildingType::Villa,seed,lot,front).villa;
        const auto wall=footprintWalls(v.box.min,v.box.max,0)[front];
        const float centre=gen::entrance(wall,v.facade).centre().x;
        for (int lod=0;lod<3;++lod) {
            CAPTURE(seed);
            CAPTURE(half);
            CAPTURE(front);
            CAPTURE(lod);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            if (v.garageWidth>0.f) {
                gen::porch::garage(m,{},v.garageWidth,.672f,v,lod);
                garagePeak[lod]=std::max(garagePeak[lod],vertices.size());
                if (lod==2) CHECK(vertices.empty());
                else mesh_checks::checkValid(vertices);
                int invalid=0;
                for (const auto& a:vertices)
                    invalid+=a.pos.x<0 || a.pos.x>v.garageWidth || a.pos.y<0 || a.pos.y>3.f ||
                             a.windowId!=0 || a.material==unsigned(Material::Glass);
                CHECK(invalid==0);
                vertices.clear();
            }
            gen::generateVilla(m,v,lod);
            mesh_checks::checkValid(vertices,.5f);
            int obstruction=0;
            for (const auto& a:vertices) {
                const auto d=a.pos-wall.frame.origin;
                const float along=glm::dot(d,wall.frame.right)-centre,depth=glm::dot(d,wall.frame.out);
                obstruction+=std::abs(along)<.469f && depth>.11f && depth<2.8f &&
                             a.pos.y>.204f && a.pos.y<2.287f;
            }
            CHECK(obstruction==0);
        }
    }
    MESSAGE("Garage vertices near / middle / far "<<garagePeak[0]<<" / "<<garagePeak[1]<<" / "<<garagePeak[2]);
    CHECK(garagePeak[0]<2000);
    CHECK(garagePeak[1]<300);
    CHECK(garagePeak[2]==0);
}
