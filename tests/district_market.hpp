#pragma once

#include "gen/armoury.hpp"
#include "gen/city_ground.hpp"
#include "gen/parcel_sites.hpp"
#include "gen/park_trees.hpp"
#include "gen/plant_site.hpp"
#include "gen/plant_yards.hpp"
#include "gen/driveways.hpp"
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

TEST_CASE("markets: tropical corner beds occupy green pockets away from entrances and public footpaths" * doctest::test_suite("full")) {
    using namespace gen;
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    const auto shot=views::districts::parcel(plan,"district-triangle");
    REQUIRE(shot);
    const auto centre=grid::cellAt(shot->to.x,shot->to.y);
    int market=0,trees=0,flowers=0,blocked=0,duplicates=0;
    double curb=1.e6;
    float wall=1.e6f;
    for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
        const grid::CellCoord cell{centre.x+x,centre.z+z};
        const auto origin=grid::cellOrigin(cell);
        const CityGround city(plan,cell);
        PlantSite c{plan,cell,origin,{},{},buildingsAround(plan,cell),true,{}};
        for (const auto& road:city.roads().roads) c.roads.push_back(road.road);
        for (const auto& site:city.gardens()) {
            const auto v=site.at;
            CHECK(city.paved(v)<.1f);
            if (c.owns(v)) {
                market+=glm::distance(v,shot->to)<22.;
                continue;
            }
            const CityGround adjacent(plan,grid::cellAt(v.x,v.y));
            CHECK(std::any_of(adjacent.gardens().begin(),adjacent.gardens().end(),
                              [&](const auto& a){return a.seed==site.seed && a.at==v;}));
            ++duplicates;
        }
        cornerGardens(c,city);
        for (const auto& plant:c.out) {
            const auto q=glm::vec2(plant.pos.x,plant.pos.z);
            const auto p=origin+glm::dvec2(q);
            CHECK(c.owns(p));
            CHECK(city.paved(p)<.1f);
            trees+=hasImpostor(plant.model);
            flowers+=plant.model==Model::Heliconia || plant.model==Model::ElephantEar;
            for (const auto* road:c.roads) for (std::size_t k=1;k<road->pts.size();++k) {
                const auto d=town::segmentDistance(p,road->pts[k-1],road->pts[k])-road->halfCorridor();
                curb=std::min(curb,d);
            }
            for (const auto& b:c.buildings) {
                const auto d=q-b.centre;
                const auto v=glm::vec2(glm::dot(d,glm::vec2(b.forward.y,-b.forward.x)),glm::dot(d,b.forward));
                wall=std::min(wall,parcel::distance(b.footprint,b.outline,v));
                blocked+=b.drive.covers(d,.95f) || b.walk.covers(d,.95f);
                const auto ring=parcel::pavingRing(b);
                blocked+=ring.count && ring.contains(v,-1.f);
            }
        }
        c.bushes=false;
        c.out.clear();
        cornerGardens(c,city);
        for (const auto& plant:c.out) CHECK(hasImpostor(plant.model));
    }
    MESSAGE("garden shade near shop ",market,", trees ",trees,", understory ",flowers,
            ", matched edges ",duplicates,", kerb ",curb," m, walls ",wall," m");
    CHECK(market>=2);
    CHECK(trees>8);
    CHECK(flowers>12);
    CHECK(blocked==0);
    CHECK(curb>1.8);
    CHECK(wall>1.8f);
}

TEST_CASE("markets: plant distances include clipped corners patios and gardens beyond the cell") {
    using namespace gen;
    Rng r(0x5326);
    std::vector<Placement> sites;
    for (int i=0;i<94;++i) {
        Placement site;
        const float angle=r.uniform(-3.14f,3.14f);
        site.forward={std::cos(angle),std::sin(angle)};
        site.centre={r.uniform(-65.f,300.f),r.uniform(-51.f,319.f)};
        const auto half=glm::vec2(r.uniform(6.f,18.f),r.uniform(8.f,21.f));
        site.lot={-half,half};
        site.footprint={-half+.32f,half-.84f};
        site.outline={town::Profile(i%6),std::uint8_t(i%32)};
        if (site.outline.shape==town::Profile::Court) {
            site.outline.shape=town::Profile::StreetWing;
            site.footprint.min.y=2.41f;
            site.lot.min.y=2.21f;
        }
        if (!site.outline.angular()) {
            site.patio.bounds={{-5.f,-half.y-7.f},{4.25f,-half.y-.32f}};
        }
        sites.push_back(site);
    }
    const auto exact=[&](glm::vec2 q) {
        float nearest=1.e9f;
        for (const auto& b:sites) {
            const auto v=q-b.centre;
            const glm::vec2 local(glm::dot(v,glm::vec2(b.forward.y,-b.forward.x)),glm::dot(v,b.forward));
            const auto ring=parcel::pavingRing(b);
            if (ring.count && ring.contains(local,-.25f)) return 0.f;
            nearest=std::min(nearest,parcel::distance(b.footprint,b.outline,local));
            if (b.patio.present()) nearest=std::min(nearest,b.patio.distance(local));
        }
        return nearest;
    };
    int pruned=0,clear=0;
    for (float radius:{.74f,4.35f,16.75f}) {
        const PlantYards yards(sites,radius);
        const auto check=[&](glm::vec2 q) {
            const auto expected=exact(q);
            CHECK(std::min(radius,yards.room(q))==std::min(radius,expected));
            pruned+=expected<radius;
            clear+=expected>radius;
        };
        for (int k=0;k<1100;++k)
            check({r.uniform(-95.f,333.f),r.uniform(-99.f,317.f)});
        for (int i=-1;i<=9;++i) for (int j=-1;j<=9;++j)
            check({i*32.f,j*32.f});
    }
    CHECK(pruned>600);
    CHECK(clear>600);
}
