#include "gen/cell.hpp"
#include "gen/patio.hpp"
#include "gen/public_space.hpp"
#include "crowd/sidewalks.hpp"
#include "regional_style.hpp"
#include "road_components.hpp"
#include <unordered_set>
#include "gen/interior.hpp"
#include "gen/square.hpp"
#include "mesh.hpp"
#include "gen/hillside.hpp"
#include "gen/colliders.hpp"
#include "gen/vegetation.hpp"
#include "shared_plan.hpp"
#include "road_mesh_samples.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

using namespace gen;

TEST_CASE("a hillside front stair joins the threshold to the ground within the plot") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 45.0 - .06 * p.y; });
    Placement p;
    p.type = BuildingType::Villa;
    p.lot = {{-12, -15}, {12, 15}};
    p.seed = 42;
    p.base = 46.4f;
    REQUIRE(fitEntrance(land, {0, 0}, p, 16.f));
    REQUIRE(p.entry.count >= 2);
    const auto last = p.entry.step(p.entry.count - 1);
    CHECK(last.max.z <= 16.25f);
    CHECK(p.entry.rise <= .31f);
    CHECK(last.max.y + p.base - land.ground({last.max.x, last.max.z}) == doctest::Approx(p.entry.rise).epsilon(.0001));
}

TEST_CASE("benches: on wide sidewalks and in parks downtown, off the carriageways, each with a collider" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(42);
    float seatHeight = 0.f;
    for (int lod : {0,1}) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        bench(m, glm::vec3(0), {0,1}, lod);
        float top = 0.f;
        for (const auto& v : vertices)
            if (v.normal.y > .99f && v.pos.z > .05f && std::abs(v.pos.x) > .9f)
                top = std::max(top,v.pos.y);
        CHECK(top == doctest::Approx(.47f));
        seatHeight = top;
    }
    int benches = 0, paved = 0;
    road_mesh_test::RoadMeshes meshes;
    for (int cz = -2; cz <= 1; ++cz)
        for (int cx = -2; cx <= 1; ++cx) {
            const grid::CellCoord cell{cx, cz};
            const glm::dvec2 o = grid::cellOrigin(cell);
            const gen::Instances in = gen::plantCell(plan, cell, 0);
            int here = 0;
            for (const gen::InstanceGroup& g : in.groups) {
                if (g.model != gen::Model::Bench) continue;
                for (std::uint32_t i = g.first; i < g.first + g.count; ++i, ++here) {
                    const glm::dvec2 p(in.data[i].pos.x + o.x, in.data[i].pos.z + o.y);
                    const bool sidewalk = meshes.covered(p, Material::Paving);
                    const double base = sidewalk ? meshes.top : plan.island().ground(p);
                    const double seat = in.data[i].pos.y + seatHeight;
                    CHECK(std::abs(seat-base-.47) < .035);
                    paved += sidewalk;
                    for (const town::Road& r : plan.roads().roads)
                        for (std::size_t k = 1; k < r.pts.size(); ++k)
                            CHECK(town::segmentDistance(p, r.pts[k - 1], r.pts[k]) > r.width * 0.5);
                }
            }
            benches += here;
            if (here == 0) continue;
            const gen::CellColliders c = gen::cellColliders(plan, cell);
            int boxes = 0;
            for (const gen::ColliderBox& b : c.boxes) boxes += b.half == glm::vec3(0.95f, 0.45f, 0.3f);
            CHECK(boxes == here);
        }
    MESSAGE(paved, " sidewalk benches of ", benches);
    CHECK(benches > 100);
    CHECK(paved > 50);
}

TEST_CASE("narrow megacity plots never produce unbounded foundations" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(town::catalogue(43).front());
    grid::CellCoord cell{};
    std::vector<Placement> placements;
    bool narrow = false;
    for (const auto& metro : plan.metro().metros()) {
        const auto centre = grid::cellAt(metro.centre.x, metro.centre.y);
        for (int z = -4; z <= 4 && !narrow; ++z)
            for (int x = -4; x <= 4 && !narrow; ++x) {
                cell = {centre.x + x, centre.z + z};
                placements = planCell(plan, cell);
                narrow = std::any_of(placements.begin(), placements.end(), [](const Placement& p) {
                    const auto size = p.footprint.size();
                    return std::min(size.x, size.y) < float(grid::kTileSize);
                });
            }
        if (narrow) break;
    }
    CAPTURE(cell.x);
    CAPTURE(cell.z);
    REQUIRE(narrow);
    REQUIRE_FALSE(placements.empty());
    for (const Placement& p : placements) {
        CHECK(p.base > -10000.0f);
        CHECK(p.footing < p.base);
        CHECK(p.base - p.footing <= kMaxPadDrop + 0.6f);
    }
    const auto mesh = generateCell(plan, cell, 2);
    CHECK(std::none_of(mesh.begin(), mesh.end(), [](const Vertex& v) {
        return !(std::abs(v.pos.y) < 10000.0f);
    }));
}

TEST_CASE("hedge crowns follow the slope and keep a consistent collision run at distance") {
    FenceSpec hedge;
    hedge.style = FenceStyle::Hedge;
    hedge.seed = 89;
    const auto ground = [](glm::vec2 p) { return p.x*.15f; };
    std::vector<Vertex> near, far;
    MeshBuilder a(near), b(far);
    std::vector<FencePanel> panels, distant;
    fenceRun(a,{{0,0},{9,0}},hedge,ground,0,&panels);
    fenceRun(b,{{0,0},{9,0}},hedge,ground,1,&distant);
    REQUIRE_FALSE(panels.empty());
    REQUIRE(panels.size() == distant.size());
    CHECK(near.size() > far.size());
    CHECK(std::any_of(near.begin(),near.end(),[](auto& v) { return isCutout(v); }));
    for (std::size_t i = 0; i < panels.size(); ++i) {
        CHECK(panels[i].solid);
        CHECK(panels[i].height == distant[i].height);
    }
}

TEST_CASE("large sites accommodate estates, industrial halls and landmark towers" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    int homes=0, manors=0, warehouses=0, offices=0, towers=0;
    for (const auto& plot : plan.plots()) {
        if (plot.size.x < 34. || plot.size.y < 34.) continue;
        for (const auto& b : planCell(plan,grid::cellAt(plot.centre.x,plot.centre.y))) {
            if (b.plot != int(&plot - plan.plots().data()) || b.fuel) continue;
            const auto size = b.footprint.size();
            const float area = size.x * size.y;
            homes += b.type==BuildingType::Villa && area>=300 && area<1900;
            if (b.type==BuildingType::Villa && area>=1900) {
                ++manors;
                CHECK(b.walk.width>0);
                CHECK(b.drive.width>0);
                const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
                const auto home=interiorPlan(b,grid::cellOrigin(cell));
                REQUIRE(home);
                REQUIRE(home->stairs);
                REQUIRE(home->floors.size()==2);
                CHECK(interiorLayout(*home,0).rooms.size()>=12);
                CHECK(interiorLayout(*home,1).rooms.size()>=16);
                CHECK_FALSE(interiorStairs(*home,0).empty());
            }
            warehouses += b.type==BuildingType::Warehouse && area>=2300;
            offices += b.type==BuildingType::Office && area>=1500;
            towers += b.type==BuildingType::HighRise && area>=1100;
        }
    }
    MESSAGE("large footprints ", homes, " estates, ", manors, " grand estates, ", warehouses, " warehouses, ", offices, " offices, ", towers, " towers");
    CHECK(homes>0);
    CHECK(manors>0);
    CHECK(warehouses>0);
    CHECK(offices>0);
    CHECK(towers>0);
}

TEST_CASE("grand estates offer five times the footprint of the same regular estate") {
    for (int seed=0; seed<64; ++seed) {
        const auto regular=randomBuilding(BuildingType::Villa,seed,{{-21,-21},{21,21}},seed%4);
        const auto grand=randomBuilding(BuildingType::Villa,seed,{{-45,-45},{45,45}},seed%4);
        CHECK_FALSE(regular.villa.grand);
        CHECK(grand.villa.grand);
        const auto footprint=footprintOf(grand);
        const auto a=footprintOf(regular).size(), b=footprint.size();
        CHECK(b.x*b.y == doctest::Approx(5.f*a.x*a.y));
        CHECK(glm::all(glm::greaterThan(footprint.min,glm::vec2(-45.f))));
        CHECK(glm::all(glm::lessThan(footprint.max,glm::vec2(45.f))));
    }
}

TEST_CASE("backyard decks respect lot edges, support furniture and retain water at distance" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    int homes=0, pools=0, dining=0, pergolas=0;
    std::unordered_set<std::uint64_t> seen;
    for (const auto& plot : plan.plots()) {
        if (plot.zone!=grid::Zone::Residential) continue;
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        if (!seen.insert(grid::key(cell)).second) continue;
        for (const auto& b : planCell(plan,cell)) {
            if (b.plot<0 || (b.type!=BuildingType::Villa && b.type!=BuildingType::Victorian)) continue;
            ++homes;
            const auto& patio=b.patio;
            if (!patio.present()) continue;
            const auto& lot=plan.plots()[b.plot];
            CHECK_FALSE(b.mediterranean);
            CHECK(patio.bounds.max.y<b.footprint.min.y);
            CHECK(patio.top>patio.bottom);
            CHECK(patio.rise<=.215f);
            const auto f=glm::dvec2(b.forward), r=glm::dvec2(f.y,-f.x);
            for (float x : {patio.bounds.min.x,patio.bounds.max.x})
                for (float z : {patio.bounds.min.y,patio.bounds.max.y}) {
                    const auto d=grid::cellOrigin(cell)+glm::dvec2(b.centre)+r*double(x)+f*double(z)-lot.centre;
                    CHECK(std::abs(glm::dot(d,lot.right()))<lot.size.x*.5-1.4);
                    CHECK(std::abs(glm::dot(d,lot.front))<lot.size.y*.5-1.4);
                }
            const auto boxes=patioBoxes(b);
            REQUIRE_FALSE(boxes.empty());
            CHECK(boxes.front().max.y==patio.top);
            if (patio.pool) {
                ++pools;
                REQUIRE(boxes.size()>=7);
                CHECK(boxes[4].max.y==doctest::Approx(patio.top-.43f));
                CHECK(boxes[4].max.y<boxes[5].max.y);
                CHECK(boxes[5].max.y<boxes[6].max.y);
            } else {
                ++dining;
                pergolas+=b.seed%3==0 && patio.bounds.size().x>7.f;
            }
            if ((patio.pool ? pools : dining)>3) continue;
            for (int lod=0;lod<3;++lod) {
                std::vector<Vertex> mesh;
                MeshBuilder builder(mesh);
                drawPatio(builder,b,lod);
                int water=0;
                for (const auto& v : mesh) if (v.material==std::uint32_t(Material::LakeWater)) {
                    ++water;
                    CHECK(v.windowId==2);
                    CHECK(v.pos.y==doctest::Approx(b.base+patio.top-.105f));
                }
                CHECK(water==(patio.pool ? 6 : 0));
            }
        }
    }
    MESSAGE("Seed 42 home plots ",homes,", pools ",pools,", dining patios ",dining,", including pergolas ",pergolas);
    CHECK(pools>=3);
    CHECK(dining>10);
    CHECK(pergolas>=2);
}

TEST_CASE("old town streets and balconies follow the opposite continent" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    const auto& cities=plan.metro().metros();
    REQUIRE_FALSE(cities.empty());
    CHECK(town::mediterraneanSun(plan,cities[0].centre)==0.f);
    int regions=0,arenas=0,malls=0,walks=0;
    int heights[8]{};
    for (const auto& city : cities) {
        const auto pos=city.centre;
        if (town::mediterraneanSun(plan,pos)<.5f) continue;
        ++regions;
        CHECK(glm::dot(pos-plan.island().mainCentre(),plan.island().beachDir())>165000.);
        const glm::dvec3 eye(pos.x,50,pos.y);
        CHECK(town::regionalLight(plan,eye,200.).clearSun>.95f);
        CHECK(town::regionalLight(plan,eye,480.).clearSun>.95f);
        CHECK(town::regionalLight(plan,eye,dayclock::kDay+.5*dayclock::kNight).clearSun==0.f);
        const auto tile=plan.layout(town::layoutAt(pos));
        REQUIRE(tile);
        int narrow=0, broad=0, homes=0;
        int sites[6]{};
        for (const auto& plot : tile->plots) {
            if (plot.site==town::PublicSite::None) continue;
            ++sites[int(plot.site)];
            CHECK(plot.parking==town::ParkingUse::None);
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& b : planCell(plan,cell))
                CHECK(b.plot!=-int(&plot-tile->plots.data())-2);
            const auto curb=plot.centre+plot.front*(plot.size.y*.5+plot.verge);
            bool connected=false;
            for (const auto& road : tile->streets.roads) {
                if (road.hood!=plot.hood) continue;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    const double gap=town::segmentDistance(curb,road.pts[k-1],road.pts[k])-road.halfCorridor();
                    if (std::abs(gap)<.04) connected=true;
                }
            }
            CHECK(connected);
            if (plot.site==town::PublicSite::Paseo) {
                const auto roads=plan.roadsNear(plot.centre-150.,plot.centre+150.);
                const auto graph=crowd::buildSidewalks(plan,&roads);
                const auto entry=onPlot(plot,{0,plot.size.y*.5});
                for (const auto& lane : graph.lanes)
                    if (!lane.link && lane.pts.size()>3 && !lane.next.empty() &&
                        glm::distance(lane.pts.front(),entry)<.01 && glm::distance(lane.pts.back(),entry)<.01)
                        ++walks;
            }
            std::size_t detail=0;
            for (int lod : {0,2}) {
                std::vector<Vertex> vertices;
                MeshBuilder builder(vertices);
                addPublicSpace(builder,plan.island(),plot,grid::cellOrigin(cell),lod);
                REQUIRE_FALSE(vertices.empty());
                CHECK(vertices.size()%3==0);
                if (lod==0) detail=vertices.size();
                else CHECK(vertices.size()<detail);
                CHECK(std::all_of(vertices.begin(),vertices.end(),[](const auto& v) {
                    return std::isfinite(glm::length(v.pos)) && std::isfinite(glm::length(v.normal));
                }));
            }
        }
        arenas+=sites[4];
        malls+=sites[5];
        CHECK(sites[1]>0);
        CHECK(sites[2]>0);
        CHECK(sites[3]>0);
        MESSAGE("Squares ",sites[1]," parks ",sites[2]," walks ",sites[3]," arenas ",sites[4]," malls ",sites[5]);
        for (const auto& road : tile->streets.roads) {
            if (road.hood<=0 || !tile->hoods[road.hood].mediterranean) continue;
            narrow+=road.width<=5.1;
            broad+=road.width>=6.;
        }
        for (const auto& [key,refs] : tile->byCell) {
            if (refs.empty()) continue;
            const auto c=tile->plots[refs.front()].centre;
            for (const auto& b : planCell(plan,grid::cellAt(c.x,c.y))) {
                if (!b.mediterranean || b.type!=BuildingType::Loft) continue;
                const auto model=randomBuilding(b.type,b.seed,b.lot,0,true,b.avenue);
                const auto& f=model.office.facade;
                CHECK(f.frenchBalconies);
                REQUIRE(f.floors<=7);
                ++heights[f.floors];
                if (b.avenue) CHECK(f.floors>=5);
                else CHECK(f.floors<=4);
                CHECK(f.a.height>2.2f);
                CHECK(f.a.sill<.3f);
                CHECK_FALSE(randomBuilding(b.type,b.seed,b.lot,0).office.facade.frenchBalconies);
                CHECK(footprintOf(model).size()==b.footprint.size());
                ++homes;
            }
            if (homes>150 && heights[4] && heights[5] && heights[7]) break;
        }
        MESSAGE("Metro ",&city-cities.data(),", lanes ",narrow,", broader streets ",broad,", apartments sampled ",homes);
        CHECK(narrow>5);
        CHECK(broad>0);
        CHECK(homes>10);
    }
    CHECK(regions>=2);
    CHECK(arenas>=1);
    CHECK(malls>=1);
    CHECK(walks>=2);
    CHECK(heights[4]>0);
    CHECK(heights[5]>0);
    CHECK(heights[7]>0);
}

TEST_CASE("overseas cities have distinct downtowns and road-connected residential villages" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    town::RoadComponents roads(plan.roads());
    int cities=0, regions=0, villages=0;
    for (const auto& m : plan.metro().metros()) {
        if (town::mediterraneanSun(plan,m.centre)<.95f) continue;
        int connected=0, centres=0;
        for (auto p : m.centres) {
            if (plan.metro().district(p)!=town::District::Downtown) continue;
            const auto tile=plan.layout(town::layoutAt(p));
            REQUIRE(tile);
            int dense=0;
            for (const auto& plot : tile->plots) {
                if (plot.zone==grid::Zone::Downtown) ++dense;
            }
            centres+=dense>=30;
        }
        const auto network=roads.rootAt(m.centre);
        for (const auto& t : plan.towns()) {
            if (!t.continental || !t.village || glm::distance(t.centre,m.centre)>52000.) continue;
            if (!network || roads.rootAt(t.villageEntry)!=network) continue;
            const auto tile=plan.layout(town::layoutAt(t.centre));
            REQUIRE(tile);
            town::RoadComponents streets(tile->streets);
            REQUIRE(streets.rootAt(t.villageEntry));
            int homes=0;
            for (const auto& [key, refs] : tile->byCell) {
                if (refs.empty()) continue;
                const auto p=tile->plots[refs.front()].centre;
                for (const auto& b : planCell(plan,grid::cellAt(p.x,p.y)))
                    homes+=b.plot < -1 && (b.type==BuildingType::Villa || b.type==BuildingType::Victorian ||
                                           b.type==BuildingType::Loft);
                if (homes>=4) break;
            }
            if (homes>=4) ++connected;
        }
        MESSAGE("Overseas population ",m.population," downtowns ",centres," villages ",connected);
        villages+=connected;
        cities+=centres>0;
        regions+=centres>=2 && connected>=7;
    }
    CHECK(cities>=7);
    CHECK(regions>=3);
    CHECK(villages>=28);
}
