#pragma once

#include "gen/armoury.hpp"
#include "gen/city_ground.hpp"
#include "gen/parcel_sites.hpp"
#include "gen/terrain_mesh.hpp"
#include "mesh_checks.hpp"
#include "parcel_view.hpp"

#include <doctest.h>

TEST_CASE("markets: angled shop yards leave the tropical towns compact and mostly ordinary" * doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    int homes=0,ordinary=0,angled=0,pairs=0,hipped=0,stairs=0;
    std::array<int,8> profiles{};
    std::size_t peak[3]{};
    for (const auto& city:plan.metro().metros()) {
        const auto key=town::layoutAt(city.centre);
        const auto tile=plan.layout(key);
        REQUIRE(tile);
        const town::blocks::CrossStreets streets(tile->streets);
        int yards=0;
        for (const auto& p:tile->plots) {
            if (!p.outline.angular()) continue;
            CHECK(p.zone==grid::Zone::Residential);
            CHECK_FALSE(isPark(p));
            CHECK_FALSE(p.square);
            CHECK(p.parking==town::ParkingUse::None);
            CHECK(city.population>=10000);
            CHECK(glm::distance(p.centre,city.centre)<.82*city.radius);
            if (p.outline.shape==town::Profile::Court) ++yards;
            else CHECK(streets.beside(p).found);
        }
        CHECK(yards<=1);
        districtBuildings(plan,key,[&](const Placement& p,glm::dvec2 origin) {
            homes+=p.type==BuildingType::Villa || p.type==BuildingType::Victorian;
            if (!p.outline.angular()) {
                ordinary+=p.type==BuildingType::Loft;
                return;
            }
            ++angled;
            ++profiles[int(p.outline.shape)];
            CHECK(p.mediterranean);
            REQUIRE(p.type==BuildingType::Loft);
            CHECK((p.rowFloors==2 || p.rowFloors==3));
            const auto house=p.model();
            const auto& office=house.office;
            REQUIRE(office.shops);
            CHECK(office.facade.floors==p.rowFloors);
            CHECK(office.facade.a.shutters);
            const auto room=interiorPlan(p,origin);
            REQUIRE(room);
            CHECK(room->use==InteriorUse::Shop);
            CHECK(room->stairs.has_value());
            CHECK(room->floors.size()==p.rowFloors);
            CHECK((room->roofParapet>0)==accessibleRoof(office));
            hipped+=!accessibleRoof(office);
            pairs+=p.outline.shape==town::Profile::StreetWing;
            stairs+=armoury::fits(p);
            for (int lod=0;lod<3;++lod) {
                std::vector<Vertex> mesh;
                MeshBuilder m(mesh);
                generateBuilding(m,house,lod);
                mesh_checks::checkValid(mesh,.92f);
                peak[lod]=std::max(peak[lod],mesh.size()/3);
                if (lod<2 && !accessibleRoof(office))
                    CHECK(std::any_of(mesh.begin(),mesh.end(),[](const auto& v){
                        return v.material==unsigned(Material::Shingles) ||
                               v.material==unsigned(Material::CorrugatedSteel);
                    }));
            }
        });
    }
    MESSAGE("tropical markets ",homes," houses, ",ordinary," ordinary shops, ",angled,
            " angled buildings, ",hipped," pitched roofs, ",pairs," pairs, ",stairs,
            " basements. Mesh peaks ",peak[0],", ",peak[1],", ",peak[2]);
    CHECK(homes>2*ordinary);
    CHECK(ordinary>4*angled);
    CHECK(angled>24);
    CHECK(profiles[int(town::Profile::Triangle)]>0);
    CHECK(profiles[int(town::Profile::Bevel)]>0);
    CHECK(profiles[int(town::Profile::Skew)]>0);
    CHECK(hipped>angled/2);
    CHECK(pairs>=3);
    CHECK(stairs>0);
    CHECK(peak[0]<24000);
    CHECK(peak[1]<1900);
    CHECK(peak[2]<100);
}

TEST_CASE("markets: the far point of a desert corner shop keeps a paved edge at every LOD" * doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan=planOf(town::planet(42).at(7));
    const auto shot=views::districts::parcel(plan,"district-flatiron");
    REQUIRE(shot);
    const auto cell=grid::cellAt(shot->to.x,shot->to.y);
    const auto origin=grid::cellOrigin(cell);
    const auto sites=planCell(plan,cell);
    const auto found=std::find_if(sites.begin(),sites.end(),[&](const auto& p){
        return p.outline.shape==town::Profile::Triangle &&
               glm::distance(origin+glm::dvec2(p.centre),shot->to)<30.;
    });
    REQUIRE(found!=sites.end());
    const auto& p=*found;
    const auto r=p.outline.ring(p.footprint.min,p.footprint.max);
    const auto v=p.centre+glm::vec2(p.forward.y,-p.forward.x)*r[2].x+p.forward*(r[2].y-.6f);
    const CityGround city(plan,cell);
    CHECK(city.paved(origin+glm::dvec2(v))>.93f);
    for (int lod=0;lod<3;++lod) {
        CAPTURE(lod);
        std::vector<Vertex> ground;
        TerrainSurface surface(ground,terrainQuads(lod),grid::kCellSize);
        addCellTerrain(ground,plan,cell,lod,&city,surface,nullptr);
        float mask=0.f;
        const auto cross=[](glm::vec2 a,glm::vec2 b){return a.x*b.y-a.y*b.x;};
        const auto project=[](const Vertex& t){return glm::vec2(t.pos.x,t.pos.z);};
        for (std::size_t i=0;i+2<ground.size();i+=3) {
            const auto& a=ground[i];
            const auto& b=ground[i+1];
            const auto& c=ground[i+2];
            if (a.material!=unsigned(Material::Ground)) continue;
            const auto x=project(b)-project(a),z=project(c)-project(a),d=v-project(a);
            const float area=cross(x,z);
            if (std::abs(area)<1.e-6f) continue;
            const auto u=cross(d,z)/area,w=cross(x,d)/area;
            if (u>=0 && w>=0 && u+w<=1.f) mask=a.uv.y*(1.f-u-w)+b.uv.y*u+c.uv.y*w;
        }
        // At .68 the desert shader has fully transitioned to flagstones.
        CHECK(mask>=.68f);
    }
}
