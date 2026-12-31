#include "gen/apartment_blocks.hpp"
#include "gen/apartment_prints.hpp"
#include "gen/interior.hpp"
#include "gen/row_house.hpp"
#include "apartment_motion.hpp"
#include "sloped_entries.hpp"
#include "mesh_checks.hpp"
#include "vertex_pack.hpp"
#include "shared_plan.hpp"
#include <doctest.h>
#include <set>

TEST_CASE("apartment districts are selected in two of each three cities, with independent choices by seed") {
    std::set<int> first;
    for (int seed=0;seed<32;++seed) {
        for (int i=0;i<48;i+=3) {
            int chosen=0;
            for (int j=i;j<i+3;++j) {
                const bool on=gen::apartments::selected(seed,j);
                chosen+=on;
                if (!i && !on) first.insert(j);
            }
            CHECK(chosen==2);
        }
    }
    CHECK(first.size()==3);
}

TEST_CASE("apartment wings fit their lot with space at the curb and independent street entrances") {
    using namespace gen::apartments;
    CHECK(layout({10.f,20.f},1,true).count==0);
    CHECK(layout({22.f,11.f},1,true).count==0);
    std::set<int> heights,counts;
    int court=0,staggered=0;
    for (float width:{11.f,22.9f,23.f,33.9f,34.f,43.f,64.f}) for (float depth:{12.f,16.f,24.f,39.f})
        for (int seed=0;seed<96;++seed) {
            const auto group=layout({width,depth},seed,seed%2);
            REQUIRE(group.count>=1);
            REQUIRE(group.count<=3);
            counts.insert(group.count);
            float last=-.5f*width;
            for (int k=0;k<group.count;++k) {
                const auto& w=group.wings[k];
                CHECK(w.width>=9.49f);
                CHECK(w.depth>=8.79f);
                CHECK(w.x-.5f*w.width>last+.69f);
                CHECK(w.front+1.4f<.5f*depth-.48f);
                CHECK(w.front-w.depth>-.5f*depth+.66f);
                last=w.x+.5f*w.width;
                CHECK(last<.5f*width-.69f);
                heights.insert(w.storeys);
            }
            const auto* a=group.wings;
            if (group.count==3 && a[1].front<a[0].front-2.f && a[1].front<a[2].front-2.f) ++court;
            if (group.count==2 && std::abs(a[1].front-a[0].front)>2.f) ++staggered;
        }
    CHECK(court>=30);
    CHECK(staggered>=30);
    CHECK(counts.size()==3);
    CHECK(heights.size()==9);
}

TEST_CASE("apartment wings have residential interiors, stairs, balconies and simpler distant models") {
    using namespace gen;
    std::size_t peak[3]{};
    for (int seed=0;seed<40;++seed) {
        Placement b;
        b.type=BuildingType::Loft;
        b.seed=seed;
        b.apartments=3+seed%9;
        b.lot=seed%2 ? Footprint{{-4.75f,-3.f},{4.75f,5.8f}} : Footprint{{-10.f,-11.f},{10.f,8.f}};
        b.forward={0,1};
        const auto model=b.model();
        const auto& p=model.office;
        b.footprint=footprintOf(model);
        CHECK(p.apartments);
        CHECK_FALSE(p.shops);
        CHECK(p.facade.floors==b.apartments);
        REQUIRE(p.facade.door);
        const auto plan=interiorPlan(b,{0,0});
        REQUIRE(plan);
        CHECK(plan->apartments);
        CHECK(plan->use==InteriorUse::House);
        CHECK(plan->floors.size()==b.apartments);
        REQUIRE(plan->stairs);
        CHECK(plan->door.z==doctest::Approx(p.box.max.y));
        CHECK_FALSE(interiorStairs(*plan,0).empty());
        if (plan->roofParapet>0) CHECK_FALSE(interiorStairs(*plan,b.apartments-1).empty());
        std::size_t last=0;
        for (int lod:{0,1,2}) {
            std::vector<Vertex> v;
            MeshBuilder m(v);
            generateBuilding(m,model,lod);
            mesh_checks::checkValid(v,.75f);
            float projection=0.f;
            for (const auto& vert:v) projection=std::max(projection,vert.pos.z-p.box.max.y);
            CHECK(projection<1.41f);
            if (!lod) {
                CHECK(projection>1.25f);
                const auto mesh=pack::indexedCell(v);
                REQUIRE(mesh.lamps.size()==1);
                const auto door=plan->door;
                CHECK(std::abs(mesh.lamps.front().x-door.x)<.45f);
                CHECK(mesh.lamps.front().z>door.z);
                CHECK(mesh.lamps.front().y>2.65f);
            }
            if (lod) CHECK(v.size()<last);
            peak[lod]=std::max(peak[lod],v.size());
            last=v.size();
        }
    }
    MESSAGE("Peak apartment vertices by distance ",peak[0]," / ",peak[1]," / ",peak[2]);
}

TEST_CASE("apartment landmarks are real occupied lots with walks, never village infill") {
    const auto& plan=plan42();
    int populated=0;
    for (const auto& place:plan.towns()) {
        if (!place.village) continue;
        const auto cell=grid::cellAt(place.centre.x,place.centre.y);
        const auto plots=plan.plotsAt(cell);
        for (const auto& ref:plots.plots) {
            if (!ref.hood->village) continue;
            CHECK_FALSE(gen::apartments::eligible(plan,ref));
            ++populated;
        }
        if (populated>30) break;
    }
    CHECK(populated>0);
    int wings=0,sites=0,mixed=0,retail=0;
    std::set<std::uint64_t> ids;
    const auto& cities=plan.metro().metros();
    for (std::size_t n=0;n<std::min<std::size_t>(6,cities.size());++n) {
        const auto& city=cities[n];
        const auto centre=grid::cellAt(city.centre.x,city.centre.y);
        for (int dx=-1;dx<=1;++dx) for (int dz=-1;dz<=1;++dz) {
            const grid::CellCoord cell{centre.x+dx,centre.z+dz};
            std::set<int> plots;
            for (const auto& p:gen::planCell(plan,cell)) {
                if (!p.apartments) continue;
                CAPTURE(n); CAPTURE(p.seed);
                CHECK(gen::apartments::selected(plan.seed(),n));
                CHECK(p.walk.gate.y>p.walk.start.y);
                CHECK(p.walk.width>=1.f);
                REQUIRE(ids.insert(p.seed).second);
                const auto plan=gen::interiorPlan(p,grid::cellOrigin(cell));
                REQUIRE(plan);
                CHECK(std::abs(plan->door.x-p.walk.start.x)<.1f);
                CHECK(plan->floors.size()==p.apartments);
                CHECK(plan->residentialBlock);
                CHECK(plan->shaft);
                if (p.street!=gen::StreetLevel::Housing) {
                    const bool exclusive=p.street==gen::StreetLevel::Shops;
                    CHECK(plan->shopDoors.size()==(exclusive ? 2 : 1));
                    CHECK(p.entry.count==0);
                    if (exclusive) ++retail; else ++mixed;
                }
                CHECK_FALSE(p.fuel);
                if (plots.insert(p.plot).second) ++sites;
                ++wings;
            }
        }
    }
    MESSAGE("Residential wings ",wings," on ",sites," sites in the first six city centres");
    CHECK(sites>0);
    CHECK(wings>sites);
    MESSAGE(mixed<<" mixed-use and "<<retail<<" all-retail ground floors");
    CHECK(mixed>0);
    CHECK(retail>0);
}

TEST_CASE("row house terraces share blind party walls and keep independent addresses, tenures and entrances") {
    const auto& plan=plan42();
    int groups=0,homes=0,owners=0;
    std::set<std::uint64_t> ids;
    std::vector<std::uint64_t> keys;
    const auto& districts=plan.metro().districts();
    for (const auto& [key,tile]:districts) {
        if (tile.use==town::District::InnerResidential || tile.use==town::District::Suburb)
            keys.push_back(key);
    }
    std::sort(keys.begin(),keys.end());
    constexpr int n=town::kCellsPerLayoutSide;
    for (auto key:keys) {
        const auto tile=districts.at(key).cell;
        for (int z=0;z<n && groups<10;++z) for (int x=0;x<n && groups<10;++x) {
            const grid::CellCoord cell{tile.x*n+x,tile.y*n+z};
            const auto buildings=gen::planCell(plan,cell);
            for (std::size_t k=0;k<buildings.size();++k) {
                const auto& b=buildings[k];
                if (b.type!=gen::BuildingType::RowHouse) continue;
                CAPTURE(b.seed); CAPTURE(b.plot);
                ++homes;
                CHECK(ids.insert(b.seed).second);
                CHECK(b.rowHouse!=gen::RowHouse::None);
                owners+=b.rowHouse==gen::RowHouse::Owned;
                REQUIRE(b.partyWalls);
                CHECK((b.partyWalls&5)==0);
                if (!(b.partyWalls&8)) ++groups;
                else {
                    REQUIRE(k>0);
                    const auto& left=buildings[k-1];
                    CHECK(left.plot==b.plot);
                    CHECK((left.partyWalls&2)!=0);
                    CHECK(left.base==b.base);
                    CHECK(left.row.number+2==b.row.number);
                    CHECK(left.row.floors==b.row.floors);
                    CHECK(left.row.style==b.row.style);
                    CHECK(glm::length(b.centre-left.centre-b.walk.right()*b.footprint.size().x)<.001f);
                    CHECK(glm::length(b.centre+b.walk.at(1)-left.centre-left.walk.at(1))>6.f);
                }
                if (b.partyWalls&2) {
                    REQUIRE(k+1<buildings.size());
                    CHECK(buildings[k+1].plot==b.plot);
                    CHECK((buildings[k+1].partyWalls&8)!=0);
                }
                auto home=gen::interiorPlan(b,grid::cellOrigin(cell));
                REQUIRE(home);
                CHECK(home->use==gen::InteriorUse::House);
                CHECK(home->rowHouse==b.rowHouse);
                CHECK(home->partyWalls==b.partyWalls);
                CHECK(std::abs(home->door.x-b.walk.start.x)<.001f);
                CHECK(home->floors.size()==b.row.floors);
                CHECK(bool(home->stairs)==(b.row.floors>1));
                for (int floor=0;floor<b.row.floors;++floor) {
                    const auto layout=gen::interiorLayout(*home,floor);
                    CHECK(layout.rooms.size()>=3);
                    CHECK_FALSE(layout.parts.empty());
                }
                const auto model=b.model();
                for (int lod=0;lod<3;++lod) {
                    std::vector<Vertex> vertices;
                    MeshBuilder mesh(vertices);
                    gen::generateBuilding(mesh,model,lod);
                    mesh_checks::checkValid(vertices,.51f);
                    int hiddenGlass=0;
                    for (const auto& v:vertices) {
                        if (v.material!=unsigned(Material::Glass) && v.material!=unsigned(Material::CarGlass)) continue;
                        const int mask=v.normal.x>.9f ? 2 : v.normal.x<-.9f ? 8 : 0;
                        if (b.partyWalls&mask) ++hiddenGlass;
                    }
                    CHECK(hiddenGlass==0);
                }
            }
        }
        if (groups>=10) break;
    }
    MESSAGE("Row houses "<<homes<<" on "<<groups<<" sites, "<<owners<<" owned");
    CHECK(groups>=10);
    CHECK(homes>=2*groups);
    CHECK(owners>0);
    CHECK(owners<homes);
}

TEST_CASE("one, two and three storeys are common and taller row houses are rare") {
    int floors[5]{};
    for (int i=0;i<1000;++i) {
        const auto row=gen::row::details(i);
        REQUIRE(row.floors>0);
        REQUIRE(row.floors<=4);
        ++floors[row.floors];
    }
    for (int i=1;i<=3;++i) CHECK(floors[i]>100);
    CHECK(floors[4]>0);
    CHECK(floors[4]<40);
}

TEST_CASE("apartment suites vary across floors from studios to seven-room plans") {
    apartments_test::sectioning();
}

TEST_CASE("apartment entry halls connect stairs, elevators and every room but stay separate from retail") {
    apartments_test::paths();
}

TEST_CASE("apartment stairs are reachable from the lift and return to the next hall on compact and deep blocks") {
    apartments_test::stairs();
}

TEST_CASE("street-level shops have individual walkable and rendered door openings") {
    apartments_test::shopDoors();
}

TEST_CASE("placed apartment entrances lead to every floor via stairs and lift landings" * doctest::test_suite("full")) {
    apartments_test::navigation();
}

TEST_CASE("occupied row house landings stay accessible on every floor" * doctest::test_suite("full")) {
    apartments_test::navigation(true);
}

TEST_CASE("apartment wall prints leave doorways open and use interior walls") {
    using namespace gen;
    int total=0,prints=0;
    for (int seed=0;seed<25;++seed) {
        Placement wing;
        wing.seed=seed;
        wing.type=BuildingType::Loft;
        wing.apartments=4;
        wing.lot={{-12,-12},{12,8}};
        const auto plan=interiorPlan(wing,{0,0});
        REQUIRE(plan);
        const auto layout=interiorLayout(*plan,1);
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        const auto base=plan->floors[1].base;
        const int mounted=apartments::prints(m,layout,base,seed);
        if (!mounted) continue;
        mesh_checks::checkValid(mesh);
        CHECK(mesh.size()<=std::size_t(mounted)*225);
        const auto onWall=[&](const Vertex& v) {
            for (const auto& unit:layout.units) {
                const auto point=glm::vec2(v.pos.x,v.pos.z);
                if (point!=glm::clamp(point,unit.bounds.min,unit.bounds.max)) continue;
                return std::abs(point.x-unit.entry.x)<.15f && std::abs(point.y-unit.entry.y)>.68f &&
                       v.pos.y>base+1.3f && v.pos.y<base+2.36f;
            }
            return false;
        };
        CHECK(std::all_of(mesh.begin(),mesh.end(),onWall));
        total+=int(layout.units.size());
        prints+=mounted;
    }
    CHECK(prints>40);
    CHECK(prints<=total);
}
