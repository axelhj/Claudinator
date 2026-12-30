#pragma once

#include "gen/building.hpp"
#include "gen/commercial_detail.hpp"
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

inline void checkStreetDetails() {
    const gen::Footprint lot{{-13,-10},{13,10}};
    int flowers = 0;
    for (unsigned seed=0; seed<32; ++seed) {
        const auto loft = gen::randomBuilding(gen::BuildingType::Loft,seed,lot,int(seed%4),seed%2).office;
        const auto front = footprintWalls(loft.box.min,loft.box.max,0)[loft.front];
        const float base = loft.facade.groundHeight;
        std::size_t last = ~std::size_t(0);
        for (int lod : {0,1,2}) {
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::commercial::loftFront(m,loft,lod);
            if (lod == 2) {
                CHECK(vertices.empty());
                continue;
            }
            mesh_checks::checkValid(vertices);
            CHECK(vertices.size()<last);
            CHECK(vertices.size()<(lod ? 260u : 4600u));
            last = vertices.size();
            // The spring line of non-retail arches can be below 2.4 m
            // beside a window. Keep the entrance and its jambs clear.
            const auto entrance=gen::entrance(front,loft.facade);
            int obstruction=0;
            for (const auto& v : vertices) {
                const float x=glm::dot(v.pos-front.frame.origin,front.frame.right);
                const bool nearDoor=x>entrance.min.x-.36f && x<entrance.max.x+.36f;
                obstruction+=v.pos.y<2.f || (nearDoor && v.pos.y<2.4f);
            }
            CHECK(obstruction==0);
            vertices.clear();
            gen::commercial::canopy(m,front,loft.facade,lod);
            mesh_checks::checkValid(vertices);
            int lamps=0, below=0;
            for (const auto& v : vertices) {
                lamps += v.material == unsigned(Material::Lamp);
                below += v.pos.y < 3.f || v.pos.y > base;
            }
            CHECK(below==0);
            CHECK((lamps>0)==(lod==0));
            vertices.clear();
            if (!loft.facade.frenchBalconies) continue;
            auto f = loft.facade;
            f.floors = 8;
            f.detailFloors = 4;
            gen::buildFacade(m,front,f,0,lod);
            mesh_checks::checkValid(vertices);
            int high=0;
            for (const auto& v : vertices) if (v.material == unsigned(Material::Leaves)) {
                ++flowers;
                high += lod!=0 || v.pos.y > base + 3.f*f.floorHeight;
            }
            CHECK(high==0);
        }
    }
    CHECK(flowers>0);
}
