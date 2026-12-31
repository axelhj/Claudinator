#pragma once

#include "damage.hpp"
#include "gen/garden_fence.hpp"
#include "gen/interior.hpp"
#include "gen/parcel_ground.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

TEST_CASE("planted fronts: ordinary apartment and office approaches share the same planting density") {
    using namespace gen;
    for (bool residential:{true,false}) {
        int selected=0;
        for (int i=0;i<800;++i) {
            Placement p;
            p.type=residential ? BuildingType::Loft : BuildingType::Office;
            p.apartments=residential ? 4 : 0;
            p.seed=rng::hash(42,i);
            p.plot=i;
            p.footprint=p.lot={{-10,-9},{10,9}};
            p.walk.start={1.f,9.f};
            p.walk.gate={0.f,12.f};
            p.walk.verge=2.2f;
            p.walk.width=p.walk.mouth=1.46f;
            p.drive.start={12.5f,9.f};
            p.drive.gate={12.5f,12.f};
            p.drive.width=p.drive.mouth=2.51f;
            const auto c=garden::plan(p);
            if (!c) continue;
            ++selected;
            CAPTURE(i);
            const auto ring=parcel::pavingRing(p);
            CHECK(ring.count==4);
            CHECK(ring.contains({0,c.z}));
            REQUIRE(c.count==2);
            c.each([&](garden::Bed b) {
                for (float x:{b.left,b.right}) {
                    CHECK_FALSE(p.walk.covers({x,c.z},.4f));
                    CHECK_FALSE(p.drive.covers({x,c.z},.4f));
                    CHECK(ring.contains({x,c.z}));
                }
            });
            if (selected>3) continue;
            std::vector<Vertex> mesh;
            MeshBuilder m(mesh);
            const auto ground=[](glm::vec2 at){ return at.x*.018f+1.f; };
            std::vector<FencePanel> panels;
            garden::furniture(m,p,c,ground,0,nullptr,nullptr);
            // The hedge shader uses crown-relative normals on its leaf
            // cards. Masonry and fencing must still face the triangle normal.
            mesh_checks::checkValid(mesh,-1.001f);
            std::erase_if(mesh,[](const auto& v){ return v.material==unsigned(Material::Leaves); });
            mesh_checks::checkValid(mesh);
            std::vector<Vertex> aux;
            MeshBuilder dummy(aux);
            garden::furniture(dummy,p,c,ground,1,&panels,nullptr);
            fire::Cell damage;
            int leaf=0,rail=0;
            for (const auto& f:panels) {
                CHECK_FALSE(p.walk.covers(f.midpoint(),.45f));
                CHECK_FALSE(p.drive.covers(f.midpoint(),.45f));
                if (f.style==FenceStyle::Hedge) {
                    ++leaf;
                    damage.burntFences.push_back(f.midpoint());
                } else ++rail;
            }
            CHECK(leaf>0);
            CHECK(rail>0);
            mesh.clear();
            garden::furniture(m,p,c,ground,0,nullptr,&damage);
            CHECK(std::none_of(mesh.begin(),mesh.end(),[](auto& v) { return v.material==unsigned(Material::Hedge); }));
        }
        CHECK(selected>350);
        CHECK(selected<450);
    }
}

TEST_CASE("planted fronts: shop entrances and loading lanes remain free" * doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan=plan42();
    int selected[2]{},eligible[2]{},doors=0,ports=0;
    const auto& cities=plan.metro().metros();
    for (std::size_t n=0;n<std::min<std::size_t>(6,cities.size());++n) {
        const auto centre=grid::cellAt(cities[n].centre.x,cities[n].centre.y);
        for (int dx=-1;dx<=1;++dx) for (int dz=-1;dz<=1;++dz) {
            const grid::CellCoord cell{centre.x+dx,centre.z+dz};
            for (const auto& b:planCell(plan,cell)) {
                if (!garden::eligible(b)) continue;
                CAPTURE(b.seed);
                const int type=b.apartments ? 1 : 0;
                ++eligible[type];
                const auto c=garden::plan(b);
                if (!c) continue;
                ++selected[type];
                const auto ring=parcel::pavingRing(b);
                const auto interior=interiorPlan(b,grid::cellOrigin(cell));
                ports+=b.drive.width>0;
                if (interior) doors+=int(interior->shopDoors.size());
                c.each([&](garden::Bed bed) {
                    CHECK(c.z>b.footprint.max.y+.77f);
                    CHECK(c.z<b.walk.gate.y-.8f);
                    CHECK(ring.contains({bed.left,c.z}));
                    CHECK(ring.contains({bed.right,c.z}));
                    const auto free=[&](float x,float half) {
                        return bed.right<x-half-.15f || bed.left>x+half+.15f;
                    };
                    if (interior) {
                        CHECK(free(interior->door.x,interior->aperture.x));
                        for (const auto& entry:interior->shopDoors) CHECK(free(entry.at.x,entry.aperture.x));
                    }
                    if (b.drive.width>0.f) {
                        CHECK(free(b.drive.start.x,b.drive.width));
                        CHECK(free(b.drive.gate.x,b.drive.mouth));
                    }
                });
            }
        }
    }
    MESSAGE("Planted fronts, business ",selected[0],"/",eligible[0],", apartments ",selected[1],"/",eligible[1],
            ", extra shop doors ",doors,", loading lanes ",ports);
    for (int i:{0,1}) {
        CHECK(eligible[i]>25);
        CHECK(selected[i]>.30*eligible[i]);
        CHECK(selected[i]<.65*eligible[i]);
    }
    CHECK(doors>0);
    CHECK(ports>0);
}
