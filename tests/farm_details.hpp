#pragma once

#include "gen/interior.hpp"
#include "mesh_checks.hpp"
#include "surface_audit.hpp"

inline void checkFarmDetails() {
    int steel=0,cupolas=0,panes=0;
    std::array<std::size_t,3> counts{};
    std::size_t maxPreview=0;
    for (int i=0;i<36;++i) {
        CAPTURE(i);
        gen::Placement lot;
        lot.type=gen::BuildingType::Barn;
        lot.seed=rng::hash(42,i);
        lot.lot={{-12,-15},{12,15}};
        const auto model=lot.model();
        const auto& barn=model.barn;
        lot.footprint=gen::footprintOf(model);
        const bool machinery=barn.wall.material==Material::CorrugatedSteel;
        steel+=machinery;
        cupolas+=barn.cupola;
        const auto plan=gen::groundPlan(lot,{});
        REQUIRE(plan);
        const auto room=gen::interiorShell(*plan,-1);
        CHECK(room.collision.boxes.empty());
        mesh_checks::checkValid(room.mesh);
        CHECK(std::all_of(room.mesh.begin(),room.mesh.end(),[](const auto& v){
            return v.windowId==gen::kIndoorSurface;
        }));
        CHECK(std::any_of(room.mesh.begin(),room.mesh.end(),[&](const auto& v){
            return v.material==unsigned(machinery ? Material::Rubber : Material::Cloth);
        }));
        maxPreview=std::max(maxPreview,room.mesh.size());

        const auto walls=footprintWalls(barn.box.min,barn.box.max,0);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::vector<Vertex> v;
            MeshBuilder m(v);
            gen::generateBuilding(m,model,lod);
            mesh_checks::checkValid(v,.5f);
            counts[lod]=std::max(counts[lod],v.size());
            if (lod) continue;
            const auto tris=surface_audit::prepare(v);
            for (int face:{1,3}) {
                const auto& [f,w]=walls[face];
                for (int bay=0;bay<barn.sideWindows;++bay) {
                    const float x=w*(bay+.5f)/barn.sideWindows;
                    // Test the plane in front of the centre muntin as
                    // well as the actual view through a clear pane.
                    CHECK(surface_audit::clear(tris,f.at(x,2.13f,1),f.at(x,2.13f,-.009f)));
                    CHECK(surface_audit::clear(tris,f.at(x+.19f,2.374f,1),f.at(x+.19f,2.374f,-.42f)));
                    ++panes;
                }
            }
        }
    }
    CHECK(steel>0);
    CHECK(steel<36);
    CHECK(cupolas>0);
    CHECK(counts[0]>counts[1]);
    CHECK(counts[1]>counts[2]);
    CHECK(maxPreview<10000);
    MESSAGE(panes<<" side windows, peak barn vertices near / middle / far "<<counts[0]<<" / "
            <<counts[1]<<" / "<<counts[2]<<", selected room "<<maxPreview);
}
