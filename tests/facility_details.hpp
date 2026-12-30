#pragma once

#include "gen/facility.hpp"
#include "gen/facility_interior.hpp"
#include "mesh_checks.hpp"
#include "surface_audit.hpp"

inline void checkFacilityDetails() {
    for (bool news:{false,true}) {
        CAPTURE(news);
        std::array<std::size_t,3> counts{};
        std::size_t room=0;
        for (int i=0;i<8;++i) {
            CAPTURE(i);
            auto lot=gen::barracks({0,0},{0,1},i);
            if (news) {
                lot.facility=gen::Facility::Newsroom;
                const glm::vec2 half(7.5f+(i%6)*.5f,7.5f+(i%4)*.5f);
                lot.footprint={-half,half};
                lot.lot=lot.footprint.inset(-3);
            }
            const auto model=lot.model();
            for (int lod=0;lod<3;++lod) {
                std::vector<Vertex> mesh;
                MeshBuilder m(mesh);
                gen::generateBuilding(m,model,lod);
                mesh_checks::checkValid(mesh,.5f);
                counts[lod]=std::max(counts[lod],mesh.size());
                const auto tris=surface_audit::prepare(mesh);
                const double z=lot.footprint.max.y;
                for (double x:{-.53,0.,.53})
                    for (double y:{.23,1.874,2.1})
                        CHECK(surface_audit::clear(tris,{x,y,z+2.},{x,y,z+.189}));
                if (!news) continue;
                // The pad, markings and perimeter lamps stay under 12 cm.
                // Keep the radiator grille, aerial and dish outside the rotor.
                const float h=town::Station::kHeight;
                CHECK(std::none_of(mesh.begin(),mesh.end(),[&](const Vertex& v) {
                    const float x=v.pos.x,z=v.pos.z+.5f;
                    return x*x+z*z<5.12f*5.12f && v.pos.y>h+.12f;
                }));
                const double x=lot.footprint.max.x-2.f;
                CHECK(surface_audit::clear(tris,{x,h+1.85,-z+4.6},{x,h+1.85,-z+3.711}));
            }
            const auto plan=gen::interiorPlan(lot,{});
            REQUIRE(plan);
            REQUIRE(plan->floors.size()==2);
            std::vector<Vertex> mesh;
            MeshBuilder m(mesh);
            m.windowId=gen::kIndoorSurface;
            for (int level=0;level<2;++level)
                gen::facility::furnished(m,*plan,level,level ? plan->floors[1].base : plan->door.y);
            mesh_checks::checkValid(mesh);
            CHECK(std::all_of(mesh.begin(),mesh.end(),[&](const auto& v) {
                const auto half=lot.footprint.max;
                return std::abs(v.pos.x)<half.x && std::abs(v.pos.z)<half.y &&
                       v.pos.y>0 && v.pos.y<plan->floors.back().top && v.windowId==gen::kIndoorSurface;
            }));
            room=std::max(room,mesh.size());
        }
        CHECK(counts[0]>counts[1]);
        CHECK(counts[1]>counts[2]);
        CHECK(counts[0]<33000);
        CHECK(room<10500);
        MESSAGE((news ? "Broadcast" : "Barracks")<<" vertices near / middle / far "<<counts[0]<<" / "
                <<counts[1]<<" / "<<counts[2]<<", active furniture details "<<room);
    }
}
