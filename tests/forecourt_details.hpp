#pragma once

#include "gen/forecourt.hpp"
#include "mesh_checks.hpp"
#include "surface_audit.hpp"

inline void checkForecourtDetails() {
    for (bool services:{false,true}) {
        CAPTURE(services);
        gen::Placement station;
        station.fuel=true;
        station.services=services;
        station.footing=-.74f;
        station.seed=services ? 7 : 12;
        station.footprint={{-10,-11},{10,11}};
        std::array<std::size_t,3> counts{},lights{};
        const auto origin=gen::pumpOrigin(station);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::vector<Vertex> mesh,display;
            MeshBuilder m(mesh);
            gen::drawForecourt(m,station,lod);
            mesh_checks::checkValid(mesh,.5f);
            counts[lod]=mesh.size();
            int blocked=0,hoses=0;
            mesh_checks::forEachTriangle(mesh,[&](const auto& a,const auto& b,const auto& c) {
                const auto centre=(a.pos+b.pos+c.pos)/3.f-origin;
                if (std::abs(centre.x+2.8f)<.7f && centre.z< -13.f && centre.z> -20.15f &&
                    centre.y>.18f && centre.y<2.1f) ++blocked;
                if (centre.z> -13.f && centre.z< -3.f && std::abs(centre.x)<7.f &&
                    centre.y>.276f && centre.y<1.38f && a.material==unsigned(Material::Rubber)) ++hoses;
                if (a.material==unsigned(Material::Lamp) && std::abs(centre.x)<10.f && centre.z<0)
                    ++lights[lod];
                if (std::abs(centre.z+14.996f)<.008f && a.normal.z>.99f &&
                    (a.material==unsigned(Material::Glass) || a.material==unsigned(Material::CarGlass)))
                    display.insert(display.end(),{a,b,c});
            });
            CHECK(blocked==0);
            CHECK((hoses>0)==(lod==0));
            if (lod<2) {
                CHECK(surface_audit::inspect(display).empty());
                CHECK(mesh_checks::netArea(display).z==doctest::Approx(12.36f*2.34f));
            }
        }
        // The narrowest passage to the sandwich counter is the shop door.
        const auto solids=gen::buildingBoxes(station);
        const auto between=[&](glm::vec3 at) {
            return std::any_of(solids.begin(),solids.end(),[&](const auto& b) {
                return glm::all(glm::lessThan(glm::abs(origin+at-b.centre),b.half));
            });
        };
        CHECK(between({-6.56f,1.2f,-21.328f}));
        for (float x:{-3.52f,-2.8f,-2.08f})
            for (float z=-13.6f;z> -20.32f;z-=.12f)
                CHECK_FALSE(between({x,1.05f,z}));
        CHECK(counts[0]>counts[1]);
        CHECK(counts[1]>counts[2]);
        CHECK(lights[0]>lights[1]);
        CHECK(lights[1]>lights[2]);
        MESSAGE("Forecourt vertices near / middle / far "<<counts[0]<<" / "<<counts[1]<<" / "<<counts[2]);
    }
}
