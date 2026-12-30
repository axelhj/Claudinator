#pragma once

#include "gen/building.hpp"
#include "mesh_checks.hpp"
#include <doctest.h>

inline void checkTownHallDetail() {
    const gen::Footprint lot{{-20,-18},{20,18}};
    for (int front=0; front<4; ++front) for (bool clock : {false,true}) {
        Rng r(231+front);
        auto p = gen::randomCivic(r,lot,front,231+front);
        p.clock = clock;
        const auto axis = gen::turnFront({0,0,1},front);
        const auto walls = footprintWalls(p.box.min,p.box.max,0);
        const auto centre = walls[front].frame.at(walls[front].width*.5f,0,p.porticoDepth);
        const float eave = gen::facadeHeight(p.facade)+p.plinth;
        std::size_t last = ~std::size_t(0);
        for (int lod : {0,1,2}) {
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::generateCivic(m,p,lod);
            mesh_checks::checkValid(vertices,.5f);
            CHECK(vertices.size()<last);
            last = vertices.size();
            int lamps=0;
            float near=100.f, far=-100.f;
            for (const auto& v : vertices) {
                const auto depth = glm::dot(v.pos-centre,axis);
                if (v.material == unsigned(Material::Lamp) && v.pos.y>eave) {
                    ++lamps;
                    CHECK(glm::dot(v.normal,axis)>.99f);
                    CHECK(depth>0.f);
                }
                if (v.material != unsigned(Material::Cloth)) continue;
                near = std::min(near,depth);
                far = std::max(far,depth);
            }
            if (clock || lod<2) CHECK(lamps>=6);
            CHECK((far-near>.05f)==(lod<2));
        }
    }
}
