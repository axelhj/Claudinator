#pragma once

#include "gen/showroom.hpp"
#include "gen/car.hpp"
#include "mesh_checks.hpp"
#include "surface_audit.hpp"

inline void checkDealerDetails() {
    using Shop=town::Showroom;
    std::array<std::size_t,3> counts{};
    for (auto shop:{Shop::Motorcycles,Shop::Performance,Shop::Classics,Shop::Combined}) {
        CAPTURE(int(shop));
        gen::Placement site;
        site.showroom=shop;
        site.footing=-.601f;
        site.footprint={{-gen::kShowHalf,-6},{gen::kShowHalf,6}};
        site.forward={0,1};
        site.walk.front=site.forward;
        std::vector<gen::Plant> cars;
        gen::displayVehicles(cars,site);
        REQUIRE(cars.size()==4);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            for (int broken:{0,1,2,3}) {
                CAPTURE(broken);
                fire::Cell state;
                state.showroomGlass=std::uint8_t(broken);
                std::vector<Vertex> mesh;
                MeshBuilder m(mesh);
                gen::drawShowroom(m,site,lod,&state);
                mesh_checks::checkValid(mesh);
                counts[lod]=std::max(counts[lod],mesh.size());
                const auto tris=surface_audit::prepare(mesh);
                for (double x:{-1.6,0.,1.6})
                    for (double y:{.13,1.05,2.1})
                        CHECK(surface_audit::clear(tris,{x,y,7},{x,y,-2.91}));
                for (int i=0;i<2;++i) {
                    const bool intact=(broken&(1<<i))==0;
                    const float x=gen::paneCentre(site,i).x;
                    int glass=0;
                    for (const auto& v:mesh)
                        if (v.material==unsigned(Material::CarGlass) && v.pos.x*x>0) ++glass;
                    CHECK(glass==(intact ? 12 : 0));
                    // Opaque compliance stripes must vanish with the pane.
                    CHECK(surface_audit::clear(tris,{x,1.053,7},{x,1.053,5})==(!intact || lod>0));
                }
                if (lod || broken!=3) continue;
                for (const auto& car:cars) {
                    const float x=car.pos.x;
                    CHECK(glm::abs(car.pos.z-1.1f)<.001f);
                    for (double offset:{-.97,0.,.97})
                        for (double y:{.18,1.053,1.887})
                            CHECK(surface_audit::clear(tris,{x+offset,y,1.1},{x+offset,y,7.}));
                    // Each bay gets a platform sized to its actual stock.
                    const auto onMat=[&](float at) {
                        return !surface_audit::clear(tris,{at,1.,1.1},{at,.003,1.1});
                    };
                    CHECK(onMat(x));
                    CHECK(onMat(x+1.3f)==!gen::isBike(car.model));
                }
            }
        }
    }
    CHECK(counts[0]>counts[1]);
    CHECK(counts[1]>counts[2]);
    CHECK(counts[0]<23000);
    CHECK(counts[1]<6500);
    CHECK(counts[2]<850);
    MESSAGE("Showroom vertices near / middle / far "<<counts[0]<<" / "<<counts[1]<<" / "<<counts[2]);
}
