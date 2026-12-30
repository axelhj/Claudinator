#pragma once

#include "gen/parcel_alley.hpp"
#include "gen/parcel_sites.hpp"
#include "mesh_checks.hpp"

TEST_CASE("parcels: stockroom glass, lamps and span wires leave the service lane open") {
    using namespace gen;
    using town::Profile;
    std::size_t peak[2]{},wirePeak=0;
    int pendant=0;
    for (int tilt:{0,9,15,16,19,24,31}) for (bool warm:{false,true}) {
        CAPTURE(tilt);
        CAPTURE(warm);
        town::Plot lot;
        lot.hood=1;
        lot.size={22.8+.28*tilt,34.};
        lot.front={.6,.8};
        lot.centre={132.,124.};
        lot.rowFloors=std::uint8_t(4+tilt%4);
        lot.seed=42+tilt;
        lot.outline={Profile::Court,std::uint8_t(tilt)};
        town::Neighbourhood hood;
        hood.mediterranean=warm;
        const town::PlotRef ref{&lot,&hood,-2};
        std::vector<Placement> sites{parcel::wing(ref,{},true),parcel::wing(ref,{},false)};
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        m.windowId=17;
        for (auto& p:sites) {
            const bool street=p.outline.shape==Profile::StreetWing;
            p.base=street ? 25.f : 24.4f;
            p.footing=p.base-.8f;
            const auto building=p.model();
            const auto& office=building.office;
            const auto& f=office.facade;
            CHECK(p.avenue==(warm && f.floors>4));
            if (warm) CHECK(f.floors<=7);
            const auto wall=parcel::walls(p.footprint,p.outline,0)[2];
            const auto pane=parcel::servicePane(p.outline);
            const auto& [frame,width]=wall;
            auto room=interiorPlan(p,{741308.,-2291385.}).value();
            const float edge=std::min(f.corner,width*.25f);
            const auto bays=repeatAlong(width-2.f*edge,f.bay);
            const float x=edge+bays.centre(bays.count/2);
            const auto shoot=[&](float y){ return room.breakWindow(room.world(frame.at(x,y,-.09f))); };
            CHECK_FALSE(shoot(.58f));
            CHECK_FALSE(shoot(pane.sill+pane.height+.23f));
            REQUIRE(shoot(pane.sill+pane.height*.5f));
            CHECK_FALSE(shoot(pane.sill+pane.height*.5f));
            REQUIRE(room.broken.size()==1);
            const auto& hole=room.broken.front();
            CHECK(hole.face==2);
            CHECK(hole.opening.min.y>=pane.sill);
            CHECK(hole.opening.max.y<=pane.sill+pane.height);
            for (int lod=0;lod<3;++lod) {
                vertices.clear();
                parcel::alley::rear(m,wall,office,lod);
                CHECK(m.windowId==17);
                if (lod==2) { CHECK(vertices.empty()); continue; }
                peak[lod]=std::max(peak[lod],vertices.size()/3);
                mesh_checks::checkValid(vertices);
                int lit=0,blocking=0;
                for (const auto& v:vertices) {
                    const auto d=v.pos-frame.origin;
                    const float u=glm::dot(d,frame.right)-width*.5f;
                    blocking+=glm::dot(d,frame.out)>.61f ||
                              (street && tilt>=16 && d.y<2.1f && std::abs(u)<3.35f);
                    lit+=v.material==unsigned(Material::Lamp) && v.windowId==kEntryLight;
                }
                CHECK(blocking==0);
                CHECK(lit>0);
            }
        }
        vertices.clear();
        parcel::alley::across(m,sites,nullptr);
        CHECK(m.windowId==17);
        wirePeak=std::max(wirePeak,vertices.size()/3);
        mesh_checks::checkValid(vertices);
        CHECK(std::all_of(vertices.begin(),vertices.end(),[&](const auto& v){
            const auto local=glm::vec2(v.pos.x,v.pos.z)-sites.front().centre;
            const auto z=glm::dot(local,sites.front().forward);
            return v.pos.y>24.4f+2.6f && z<=sites.front().footprint.min.y+.002f &&
                   z>=-sites.back().footprint.min.y-.002f;
        }));
        pendant+=std::any_of(vertices.begin(),vertices.end(),[](auto& v){ return v.windowId==kEntryLight; });
        for (const auto& p:sites) {
            fire::Cell damage;
            auto& breach=damage.buildings.emplace_back();
            breach.seed=p.seed;
            breach.breaches.emplace_back();
            vertices.clear();
            parcel::alley::across(m,sites,&damage);
            CHECK(vertices.empty());
        }
        sites.back().plot=-3;
        parcel::alley::across(m,sites,nullptr);
        CHECK(vertices.empty());
    }
    MESSAGE("Rear detail triangles ",peak[0],", ",peak[1],", wire ",wirePeak);
    CHECK(peak[0]<850);
    CHECK(peak[1]<100);
    CHECK(wirePeak<150);
    CHECK(pendant>0);
}

TEST_CASE("parcels: turning the shopfront onto the cross street keeps the signs and stock together") {
    using namespace gen;
    using town::Profile;
    for (auto shape:{Profile::Triangle,Profile::Bevel,Profile::Skew}) for (int tilt:{3,17}) {
        const auto p=parcel_checks::placement({shape,std::uint8_t(tilt)},390+tilt,tilt==17);
        const auto model=p.model();
        const auto walls=parcel::walls(p.footprint,p.outline,0);
        const int reverse=shape==Profile::Triangle ? 2 : shape==Profile::Skew ? 3 : 4;
        const int side=shape==Profile::Triangle ? (tilt<16 ? reverse : 1) : (tilt<16 ? 1 : reverse);
        for (int lod:{0,1}) {
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            generateBuilding(m,model,lod);
            for (int i=0;i<walls.count;++i) {
                CAPTURE(i);
                const auto& [f,w]=walls[i];
                const auto along=[&](glm::vec3 at){ return glm::dot(at-f.origin,f.right); };
                const float edge=std::min(model.office.facade.corner,w*.25f);
                float left=edge;
                int matched=0,signs=0;
                for (std::size_t j=0;j+5<vertices.size();++j) {
                    const auto& sign=vertices[j];
                    if (sign.material!=unsigned(Material::Sign) || glm::dot(f.out,sign.normal)<.9999f) continue;
                    ++signs;
                    const float right=along(sign.pos)+along(vertices[j+1].pos)-left;
                    const auto stock=(sign.windowId>>12)&31u;
                    for (const auto& pane:vertices) {
                        if ((pane.material!=unsigned(Material::Glass) && pane.material!=unsigned(Material::CarGlass)) ||
                            pane.windowId>>28!=unsigned(Glass::Shop) ||
                            glm::dot(pane.normal,f.out)<.9999f) continue;
                        const float x=along(pane.pos);
                        if (x<left || x>right) continue;
                        CHECK(((pane.windowId>>1)&31u)==stock);
                        ++matched;
                    }
                    left=right;
                    j+=5;
                }
                if (!i || i==side) {
                    CHECK(signs>0);
                    CHECK(matched>=6);
                    CHECK(left==doctest::Approx(w-edge).epsilon(.0001));
                } else CHECK(signs==0);
            }
        }
    }
}
