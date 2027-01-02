#include "gen/forest.hpp"
#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "gen/colliders.hpp"
#include "gen/tree_habitat.hpp"
#include "street_tree_checks.hpp"
#include "gen/trails.hpp"
#include "gen/grass_style.hpp"
#include "gen/grass.hpp"
#include "drainage.hpp"
#include "metro_land.hpp"
#include "gen/lake_surface.hpp"
#include "plan.hpp"
#include "shared_plan.hpp"
#include "meadows.hpp"

#include <doctest.h>
#include <cmath>

TEST_CASE("drainage fills an enclosed basin to its lowest spill and conserves runoff") {
    constexpr std::array<float, 25> height{
        9, 9, 9, 9, 9,
        9, 7, 7, 7, 9,
        9, 7, 1, 3, 2,
        9, 7, 7, 7, 9,
        9, 9, 9, 9, 9,
    };
    const auto basin = town::drainHeightfield({5, 5}, height);
    CHECK(basin.spill[12] == 3.0f);
    CHECK(basin.downstream[12] == 13);
    CHECK(basin.downstream[13] == 14);
    std::size_t discharged = 0;
    for (std::size_t i = 0; i < height.size(); ++i) {
        const auto receiver = basin.downstream[i];
        if (receiver == town::Drainage::kOutlet) discharged += basin.catchment[i];
        else CHECK(basin.spill[receiver] <= basin.spill[i]);
    }
    CHECK(discharged == height.size());
    CHECK(town::drainHeightfield({2, 3}, height).spill.empty());
}

TEST_CASE("seed 42 has a natural upland lake with matching surface and depth queries") {
    const auto& plan = plan42();
    REQUIRE(plan.lake());
    const auto& lake = *plan.lake();
    const auto deepest = std::max_element(lake.depths.begin(), lake.depths.end());
    const auto i = std::size_t(deepest - lake.depths.begin());
    const auto p = lake.origin + glm::dvec2(i % town::Lake::kSide, i / town::Lake::kSide) * town::Lake::kPitch;
    CHECK(plan.lakeDepth(p) == doctest::Approx(*deepest));
    CHECK(*deepest > 4.0f);
    CHECK_FALSE(plan.farmland(p));
    CHECK(gen::forestDensity(plan, p) == 0.0f);
    CHECK(plan.lakeDepth(lake.hi + 1.0) == 0.0);
    const auto cell = grid::cellAt(p.x, p.y);
    const auto origin = grid::cellOrigin(cell);
    std::vector<Vertex> vertices;
    gen::addLakeSurface(vertices, plan, origin, grid::kCellSize);
    REQUIRE_FALSE(vertices.empty());
    for (const auto& v : vertices) {
        CHECK(v.pos.y == lake.surface);
        CHECK(v.uv.x >= 0.0f);
    }
}

TEST_CASE("lake cottages face open water from dry forest banks and retain accessible porches") {
    const auto& plan = plan42();
    REQUIRE(plan.lake());
    const auto& lake = *plan.lake();
    const auto lo = lake.lo-gen::kBankReach, hi = lake.hi+gen::kBankReach;
    const auto first = grid::cellAt(lo.x,lo.y), last = grid::cellAt(hi.x,hi.y);
    std::vector<glm::dvec2> sites;
    for (int z=first.z; z<=last.z; ++z) for (int x=first.x; x<=last.x; ++x) {
        const grid::CellCoord cell{x,z};
        const auto origin = grid::cellOrigin(cell);
        for (const auto& p : gen::planCell(plan,cell)) {
            if (!p.cottage) continue;
            const auto at = origin+glm::dvec2(p.centre);
            CAPTURE(at.x);
            CAPTURE(at.y);
            CHECK(gen::lakeBorderCell(plan,cell));
            CHECK(p.footing >= lake.surface);
            CHECK(lake.depth(at) == 0.);
            CHECK(lake.depth(at+glm::dvec2(p.forward)*gen::kBankReach) > 0.);
            CHECK(gen::forestDensity(plan,at) > .15f);
            CHECK_FALSE(plan.farmland(at));
            CHECK(p.walk.gate.y > p.walk.start.y);
            CHECK(p.walk.gate.y <= gen::kBankReach);
            const auto beach = at+glm::dvec2(p.walk.at(1.f));
            CHECK(lake.depth(beach) == 0.);
            const auto beyond = at+glm::dvec2(p.forward)*(p.walk.gate.y+1.5);
            const glm::dvec2 right(p.walk.right());
            CHECK(std::max({lake.depth(beyond),lake.depth(beyond+right*(p.walk.gate.x+.5)),
                            lake.depth(beyond+right*(p.walk.gate.x-.5))}) > 0.);
            CHECK(p.entry.start.z == doctest::Approx(p.footprint.max.y));
            CHECK(p.entry.rise <= .31f);
            const auto interior = gen::interiorPlan(p,origin);
            REQUIRE(interior);
            const auto model = p.model();
            CHECK(interior->door.z == doctest::Approx(model.villa.box.max.y));
            CHECK(interior->door.x == doctest::Approx(0.).epsilon(.0001));
            const auto boxes = gen::buildingBoxes(p);
            REQUIRE(boxes.size() >= 4);
            for (const auto q : sites) CHECK(glm::distance(q,at) >= 60.);
            sites.push_back(at);
            float peak = -1;
            for (int lod=0; lod<gen::kLodCount; ++lod) {
                std::vector<Vertex> mesh;
                MeshBuilder builder(mesh);
                gen::generateBuilding(builder,model,lod);
                REQUIRE_FALSE(mesh.empty());
                float top = 0;
                for (const auto& v : mesh) top = std::max(top,v.pos.y);
                if (!lod) peak = top;
                CHECK(top == doctest::Approx(peak));
                CHECK(top > 6.f);
            }
        }
    }
    REQUIRE_FALSE(sites.empty());
}

TEST_CASE("wild land: farmed round the town, wild (forest and heath) beyond" * doctest::test_suite("full")) {
    const town::Plan& plan = plan42();
    const town::RoadNet& roads = plan.roads();
                                                              
    REQUIRE(roads.towns.size() == plan.towns().size());
    for (const town::RoadNet::Box& b : roads.towns)
        for (int j = 0; j <= 8; ++j)
            for (int i = 0; i <= 8; ++i) {
                const glm::dvec2 p = glm::mix(b.lo, b.hi, glm::dvec2(i, j) / 8.0);
                CHECK(plan.land(p).cultivation == 1.0);
                CHECK(plan.land(p).heath == 0.0);
            }
                                                                                       
    int land = 0, wild = 0, heath = 0, forest = 0, farmed = 0;
    for (int j = -35; j <= 35; ++j)
        for (int i = -35; i <= 35; ++i) {
            const glm::dvec2 p = plan.island().mainCentre() + glm::dvec2(i, j) * 1100.0;
            double out = 1e18;                                  
            for (const town::RoadNet::Box& b : roads.towns)
                out = std::min(out, glm::length(glm::max(glm::max(b.lo - p, p - b.hi), glm::dvec2(0.0))));
            if (out < 2.0 * town::kFarmBelt || plan.island().shore(p) < 50.0 ||
                plan.metro().district(p) != town::District::Rural ||
                plan.metro().reserveAt(town::layoutAt(p)) != town::ReserveUse::None) continue;
            ++land;
            const town::Land l = plan.land(p);
            if (l.cultivation > 0.5) {
                const auto cell = town::layoutAt(p);
                CHECK(town::settlementDistrict(plan, cell) == town::District::Farmstead);
                CHECK(plan.farmstead(plan.farmAt(town::layoutCentre(cell))));
            }
            wild += l.cultivation <= 0.5;
            heath += l.heath > 0.5;
            forest += gen::forestDensity(plan, p) > 0.5f;
            farmed += plan.farmland(p, false);
        }
    MESSAGE(land, " points: ", heath, " heath, ", forest, " forest");
    REQUIRE(land > 400);
    CHECK(wild > land * .98);
    CHECK(farmed < land * .02);
    CHECK(heath > land / 10);
    CHECK(heath < land * 7 / 10);
    CHECK(forest > land / 6);
}

#include "gen/vegetation.hpp"
#include "rng.hpp"

TEST_CASE("ancient trees: now and then one very tall tree, alone on gentle open country" * doctest::test_suite("full")) {
    const town::Plan& plan = planOf(42);
    int found = 0, cells = 0;
    for (int cz = -60; cz <= 60 && found < 6; ++cz)
        for (int cx = -60; cx <= 60 && found < 6; ++cx) {
            Rng a(rng::hash(plan.seed(), 0xA9C1E, cx, cz));                 
            if (!a.chance(gen::kAncientShare)) continue;
            const glm::dvec2 o = grid::cellOrigin({cx, cz});
            const glm::dvec2 c = o + glm::dvec2(a.uniform(0.15f, 0.85f), a.uniform(0.15f, 0.85f)) * grid::kCellSize;
            if (plan.island().ground(c) < 5.0 || plan.region(c).hood >= 0) continue;
            ++cells;
            const gen::Instances in = gen::plantCell(plan, {cx, cz}, 1);
            for (const gen::InstanceGroup& g : in.groups)
                for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
                    if (g.model > gen::Model::LiveOakB || in.data[i].scale < 2.4f) continue;
                    ++found;
                    const glm::dvec2 p = o + glm::dvec2(in.data[i].pos.x, in.data[i].pos.z);
                    CHECK(glm::length(p - c) < 0.01);
                    CHECK(town::slopeAt(plan.island(), p) <= 0.3);
                    CHECK(gen::forestDensity(plan, p) <= 0.15f);
                    for (std::uint32_t j = g.first; j < g.first + g.count; ++j)                           
                        if (j != i) CHECK(glm::length(glm::vec2(in.data[j].pos.x - in.data[i].pos.x, in.data[j].pos.z - in.data[i].pos.z)) > 2.0f);
                }
        }
    MESSAGE(found << " ancient trees in " << cells << " cells tried");
    CHECK(found >= 6);
}

TEST_CASE("fields follow the contour using one invertible parcel grid") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { return 45.0 + 0.1 * p.x; });
    const auto fixed = town::farm(land, 1, -2);
    const auto nearest = town::farmAt(land, fixed.site);
    REQUIRE(fixed.contour);
    CHECK(std::abs(fixed.u.x) < 0.001);
    CHECK(fixed.u == nearest.u);
    CHECK(fixed.curvature == nearest.curvature);
    for (const glm::dvec2 q : {glm::dvec2(0.5), {-1.0, 3.2}, {2.1, -4.7}}) {
        const auto local = fixed.local(fixed.pos(q.x, q.y));
        CHECK(local.x == doctest::Approx(q.x));
        CHECK(local.y == doctest::Approx(q.y));
    }
}

TEST_CASE("regional land reserves exclude built districts" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    const auto& metro = plan.metro();
    REQUIRE_FALSE(metro.reserves().empty());
    for (const auto& [key, use] : metro.reserves()) {
        const glm::ivec2 cell{std::int32_t(key >> 32), std::int32_t(key)};
        CAPTURE(cell.x);
        CAPTURE(cell.y);
        CHECK(use != town::ReserveUse::None);
        CHECK(metro.reserveAt(cell) == use);
        CHECK_FALSE(metro.districts().contains(key));
        CHECK(town::settlementDistrict(plan, cell) == town::District::Rural);
    }
}

TEST_CASE("open-land corridors remain continuous and protect river banks") {
    terrain::Island land(42);
    land.setWatershed(terrain::buildWatershed(land));
    const town::Metro metro{0, 100000, land.mainCentre(), 4000.0, {}, {}};
    const auto axis = land.beachDir();
    const glm::dvec2 normal(-axis.y, axis.x);
    bool fields = false, woods = false;
    for (int i = -20; i <= 20; ++i) {
        const double along = metro.radius * i / 20.0;
        const double bend = metro.radius * (0.32 + 0.095 * std::sin(2.4 * along / metro.radius));
        const auto p = metro.centre + axis * along + normal * bend;
        const auto use = town::reserveUse(land, metro, p, 0.0, 0.0);
        CHECK(use != town::ReserveUse::None);
        fields = fields || use == town::ReserveUse::Fields;
        woods = woods || use == town::ReserveUse::Woodland;
    }
    CHECK(fields);
    CHECK(woods);
    REQUIRE_FALSE(land.watershed().reaches().empty());
    const auto& reach = land.watershed().reaches().front();
    const auto midpoint = (reach.from.position + reach.to.position) * 0.5;
    const town::Metro remote{0, 100000, midpoint - normal * 1e6, 4000.0, {}, {}};
    CHECK(town::reserveUse(land, remote, midpoint, 0.0, 0.0) == town::ReserveUse::River);
}

TEST_CASE("gardens keep a regional palette, with conifers concentrated in selected cities") {
    Rng r(211);
    int conifers = 0, palms = 0, coastal = 0, pineCity = 0;
    for (int i = 0; i < 1000; ++i) {
        const auto m = gen::urbanTree(r, false, false);
        conifers += gen::isPineModel(m);
        palms += gen::isPalmModel(m);
        coastal += gen::isPalmModel(gen::urbanTree(r, false, true));
        pineCity += gen::isPineModel(gen::urbanTree(r, true, true));
        const auto leaf=gen::leafyTree(r);
        CHECK((gen::deciduous(leaf) || leaf==gen::Model::LiveOakA || leaf==gen::Model::LiveOakB));
    }
    CHECK(conifers < 50);
    CHECK(palms > 200);
    CHECK(coastal > palms + 120);
    CHECK(pineCity > 600);
    CHECK(pineCity < 800);
}

TEST_CASE("grass height and coverage vary without changing the model or card count") {
    using G = gen::GrassStyle;
    Rng r(555);
    CHECK(gen::grassStyle(false, true, false, 1, 0) == G::Park);
    CHECK(gen::grassStyle(false, false, false, .8f, 0) == G::Dry);
    CHECK(gen::grassStyle(false, false, false, .2f, .8f) == G::Tall);
    CHECK(gen::grassStyle(false, false, true, .2f, .8f) == G::Medium);
    for (auto style : {G::Pitch, G::Park, G::Tall, G::Dry, G::Medium}) {
        CHECK(gen::grassCoverage(style, 0) >= .89f);
        const auto p = gen::grassPlant(style, r, {1,1,1}, 0);
        CHECK(gen::plantMesh(p.model,0).size() == gen::grassIndices(0.f).count);
        if (style == G::Pitch) CHECK(p.scale < .2f);
        if (style == G::Tall) CHECK(p.scale > 1.7f);
        if (style == G::Dry) CHECK(p.tint.r > p.tint.g * 1.5f);
        const auto batch=gen::packPlants({p});
        CHECK(batch.groups.front().maxScale >= 1.f);
        REQUIRE(batch.data.size()==1);
        CHECK(batch.data.front().pos==p.pos);
        CHECK(batch.data.front().yaw==p.yaw);
    }
}

TEST_CASE("park pitches have a clear apron, mown grass and no trees" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    int sites = 0;
    for (const auto& park : plan.parks()) if (park.pitch) {
        const auto c = *park.pitch;
        CHECK(gen::forestDensity(plan,c) == 0.f);
        for (double i : {-1.,1.}) for (double j : {-1.,1.}) {
            const auto corner = c + 26.*i*park.along + 16.*j*glm::dvec2(-park.along.y,park.along.x);
            CHECK_FALSE(gen::onTrail(&park,corner,5.));
        }
        if (++sites != 1) continue;
        const auto cell = grid::cellAt(c.x,c.y);
        const auto origin = grid::cellOrigin(cell);
        const auto plants = gen::plantCell(plan, cell, 0);
        int tufts = 0;
        for (const auto& group : plants.groups)
            for (auto i = group.first; i < group.first + group.count; ++i) {
                const auto& p = plants.data[i];
                if (!park.onPitch(origin + glm::dvec2(p.pos.x,p.pos.z))) continue;
                CHECK(gen::isGrass(group.model));
                CHECK(p.scale < .2f);
                ++tufts;
            }
        CHECK(tufts > 400);
    }
    MESSAGE(sites << " marked pitches");
    CHECK(sites > 0);
}

TEST_CASE("generated high forest favours pine and low farm groves favour hardwoods" * doctest::test_suite("full")) {
    const auto& plan = plan42();
    for (bool mountain : {false,true}) {
        int trees = 0, pine = 0, cells = 0, scrub = 0;
        const double step = mountain ? 1100. : 260.;
        const auto centre = mountain ? plan.island().mainCentre() : grid::kTownCentre;
        for (int j=-28; j<=28 && cells<12; ++j) for (int i=-28; i<=28 && cells<12; ++i) {
            const auto p = centre + glm::dvec2(i,j) * step;
            if (plan.metro().district(p) != town::District::Rural || plan.region(p).hood >= 0) continue;
            const double h = plan.island().ground(p);
            if (mountain ? (h < 220. || h > 490.) : (h < 4. || h > 65. || plan.land(p).cultivation < .38))
                continue;
            if (gen::forestDensity(plan,p) < .15f) continue;
            std::vector<gen::Plant> plants;
            gen::addForest(plants,plan,grid::cellAt(p.x,p.y),1);
            ++cells;
            for (const auto& t : plants) {
                if (int(t.model) < gen::kFirstBush) {
                    ++trees;
                    pine += gen::isPineModel(t.model);
                } else if (t.scale > 1.65f) ++scrub;
            }
        }
        MESSAGE(mountain << " mountain, " << cells << " cells, " << trees << " trees, " << pine << " pine, " << scrub << " large shrubs");
        CHECK(trees > 100);
        if (mountain) {
            CHECK(pine > .67 * trees);
            CHECK(scrub > 0);
        } else CHECK(pine < .24 * trees);
    }
}

TEST_CASE("short turf follows a villa across cell edges and clears its patio and drive" * doctest::test_suite("full")) {
    gen::Placement b;
    b.type = gen::BuildingType::Villa;
    int mown = 0;
    for (b.seed = 0; b.seed < 1000; ++b.seed) mown += b.mownLawn();
    CHECK(mown > 180);
    CHECK(mown < 320);
    while (!b.mownLawn()) ++b.seed;
    b.type = gen::BuildingType::Victorian;
    CHECK_FALSE(b.mownLawn());
    b.type = gen::BuildingType::Villa;
    const auto& plan = plan42();
    const auto cell = grid::cellAt(-1610., -804.);
    std::vector<gen::Plant> grass;
    const auto view = plan.roadsNear(cell, 32.);
    std::vector<const town::Road*> roads;
    for (const auto& ref : view.roads) roads.push_back(ref.road);
    b.centre = {-3,128};
    b.lot = {{-50,-110},{50,110}};
    b.footprint = {{-8,-10},{8,10}};
    b.patio.bounds = {{4,-22},{14,-10}};
    b.drive.start = {13,10};
    b.drive.gate = {13,110};
    b.drive.width = b.drive.mouth = 2;
    gen::addGrass(grass,plan,cell,roads,{b});
    int cut = 0, uncut = 0;
    for (const auto& p : grass) {
        if (p.model != gen::Model::GrassA && p.model != gen::Model::GrassB) continue;
        const auto d = glm::vec2(p.pos.x,p.pos.z) - b.centre;
        if (glm::all(glm::lessThan(glm::abs(d),b.lawnHalf()))) {
            CHECK(p.scale < .2f);
            CHECK_FALSE(b.drive.covers(d, .2f));
            CHECK(b.patio.distance(d) >= .25f);
            ++cut;
        } else if (p.scale >= .2f) ++uncut;
    }
    CHECK(cut > 100);
    CHECK(uncut > 100);
}
TEST_CASE("meadows open irregular woodland glades and most rural lakeshores") {
    meadow_tests::openings(plan42());
}
TEST_CASE("meadows grow tall tufts, low shrubs and leafy stream banks" * doctest::test_suite("full")) {
    meadow_tests::banks(plan42());
}
