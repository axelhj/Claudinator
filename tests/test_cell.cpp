#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/field_mesh.hpp"
#include "gen/square.hpp"
#include "gen/terrain_mesh.hpp"

#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>
#include <map>

using namespace gen;

namespace {

// Its plot's zone (a farmstead's: the land's).
grid::Zone zoneOf(const town::Plan& plan, grid::CellCoord c, const Placement& p) {
    if (p.plot >= 0) return plan.plots()[std::size_t(p.plot)].zone;
    return plan.zoneAt(grid::cellOrigin(c) + glm::dvec2(p.centre));
}

// A spread of cells from downtown out to the farms.
constexpr grid::CellCoord kCells[] = {{0, 0},  {-1, -1}, {1, -2}, {2, 1},   {-3, 0},
                                      {5, 2},  {-6, -4}, {9, 3},  {-10, 7}, {13, 0}};

}  // namespace

TEST_CASE("cell plans: deterministic, inside the cell, apart, clear of the plaza") {
    const float size = float(grid::kCellSize);
    const town::Plan &plan5 = planOf(7), &plan6 = planOf(42);
    for (const grid::CellCoord c : kCells) {
        CAPTURE(c.x);
        CAPTURE(c.z);
        const std::vector<Placement> plan = planCell(plan5, c), again = planCell(plan5, c);
        REQUIRE(plan.size() == again.size());
        for (std::size_t i = 0; i < plan.size(); ++i) {
            const Placement& p = plan[i];
            CHECK(p.seed == again[i].seed);
            CHECK(p.centre == again[i].centre);
            CHECK(p.centre.x >= 0.0f);
            CHECK(p.centre.y >= 0.0f);
            CHECK(p.centre.x <= size);
            CHECK(p.centre.y <= size);
            CHECK(glm::length(p.forward) == doctest::Approx(1.0f));
            const float small = std::min(p.lot.size().x, p.lot.size().y);
            CHECK(small >= (p.type == BuildingType::Office ? 9.0f : 7.0f));
            const glm::dvec2 centre = grid::cellOrigin(c) + glm::dvec2(p.centre);
            CHECK(glm::length(centre - grid::kTownCentre) >= town::kPlazaClear);
            for (std::size_t j = 0; j < i; ++j) {  // apart: inner circles don't overlap
                if (p.type == BuildingType::Shed || plan[j].type == BuildingType::Shed) continue;  // in a yard
                const float other = std::min(plan[j].lot.size().x, plan[j].lot.size().y);
                CHECK(glm::length(p.centre - plan[j].centre) >= (small + other) * 0.5f - 2.0f);
            }
        }
    }
    // Downtown cells are built up for any seed, differently per seed.
    REQUIRE(planCell(plan5, {0, -1}).size() > 3);
    REQUIRE(planCell(plan6, {0, -1}).size() > 3);
    CHECK(planCell(plan5, {0, -1})[0].seed != planCell(plan6, {0, -1})[0].seed);
}

TEST_CASE("zones get their building types") {
    std::map<grid::Zone, std::array<int, kBuildingTypes>> count;
    std::map<grid::Zone, int> lots;
    int suburb[2] = {};  // others, villas
    std::array<int, kBuildingTypes> centre{};  // small centres
    const town::Plan& plan = planOf(7);
    for (int z = -14; z < 14; z += 1)
        for (int x = -14; x < 14; x += 1)
            for (const Placement& p : planCell(plan, {x, z})) {
                // Extras: sheds in yards, civic and flex buildings (squares, marked plots).
                if (p.type == BuildingType::Shed || p.type == BuildingType::Civic || p.type == BuildingType::Flex) continue;
                if (p.plot >= 0 && plan.hoods()[std::size_t(plan.plots()[std::size_t(p.plot)].hood)].suburb) {
                    ++suburb[p.type == BuildingType::Villa];
                    continue;
                }
                if (p.plot >= 0 && plan.plots()[std::size_t(p.plot)].hood != 0 &&
                    plan.plots()[std::size_t(p.plot)].zone == grid::Zone::Downtown) {
                    ++centre[std::size_t(p.type)];
                    continue;
                }
                ++count[zoneOf(plan, {x, z}, p)][std::size_t(p.type)];
                ++lots[zoneOf(plan, {x, z}, p)];
            }
    using T = BuildingType;
    const auto share = [&](grid::Zone zone, T t) {
        return float(count[zone][std::size_t(t)]) / float(std::max(lots[zone], 1));
    };
    CHECK(share(grid::Zone::Downtown, T::HighRise) > 0.4f);
    CHECK(share(grid::Zone::Downtown, T::Victorian) == 0.0f);
    CHECK(share(grid::Zone::Office, T::Office) > 0.7f);
    CHECK(share(grid::Zone::Residential, T::Victorian) > 0.8f);
    CHECK(share(grid::Zone::Industrial, T::Warehouse) > 0.7f);  // 0.9 expected; few lots
    CHECK(share(grid::Zone::Rural, T::HighRise) == 0.0f);
    CHECK(share(grid::Zone::Rural, T::Barn) >= 0.4f);  // farmsteads: a barn and a house
    CHECK(lots[grid::Zone::Rural] > 4);
    CHECK(suburb[1] > 4 * suburb[0]);  // suburbs: villas
    // Small centres: lofts and offices, nothing tall, no houses.
    const int inCentres = centre[std::size_t(T::Loft)] + centre[std::size_t(T::Office)];
    MESSAGE(inCentres, " lofts and offices in small centres");
    CHECK(inCentres > 20);
    CHECK(centre[std::size_t(T::HighRise)] == 0);
    CHECK(centre[std::size_t(T::Victorian)] == 0);
    // Some downtown plots are wide (they run 18-34 m).
    int big = 0;
    for (int z = -2; z <= 1; ++z)
        for (int x = -2; x <= 1; ++x)
            for (const Placement& p : planCell(plan, {x, z})) big += p.lot.size().x > 30.0f;
    CHECK(big > 0);
}

TEST_CASE("cell vertex budget per LOD (52-byte vertices)") {
    constexpr std::size_t kMaxBytes[kLodCount] = {64u << 20, 8u << 20, 3u << 19};
    const town::Plan& plan = planOf(7);
    for (const grid::CellCoord c : kCells)
        for (int lod = 0; lod < kLodCount; ++lod) {
            CAPTURE(c.x);
            CAPTURE(c.z);
            CAPTURE(lod);
            CHECK(generateCell(plan, c, lod).size() * sizeof(Vertex) <= kMaxBytes[lod]);
        }
}

TEST_CASE("downtown ground is paved but the plaza and parks; parks stay unbuilt") {
    const town::Plan& plan = plan42();
    int parks = 0, downtown = 0;
    for (const town::Plot& p : plan.plots()) downtown += p.zone == grid::Zone::Downtown, parks += gen::isPark(p);
    MESSAGE(parks << " parks of " << downtown << " downtown plots");
    CHECK(parks >= 2);
    const grid::CellCoord cell = grid::cellAt(-234.0, -150.0);
    const gen::CityGround city(plan, cell);
    CHECK(city.paved({-238.0, -158.0}) == doctest::Approx(1.0f));  // a downtown junction's corner
    CHECK(gen::CityGround(plan, grid::cellAt(0.0, 0.0)).paved({0.0, 10.0}) == 0.0f);  // the plaza
    CHECK(gen::CityGround(plan, grid::cellAt(-1610.0, -804.0)).paved({-1610.0, -804.0}) == 0.0f);  // a suburb
    for (std::uint32_t i = 0; i < plan.plots().size(); ++i) {
        const town::Plot& p = plan.plots()[i];
        if (!gen::isPark(p)) continue;
        const grid::CellCoord c = grid::cellAt(p.centre.x, p.centre.y);
        CHECK(gen::CityGround(plan, c).paved(p.centre) == 0.0f);
        for (const gen::Placement& b : gen::planCell(plan, c)) CHECK(b.plot != int(i));
    }
}

TEST_CASE("farm tracks: drawn as dirt in the cells they cross; no crop on them") {
    const town::Plan& plan = plan42();
    REQUIRE(!plan.tracks().empty());
    const town::Track& t = plan.tracks().front();
    const glm::dvec2 mid = (t.pts[t.pts.size() / 2 - 1] + t.pts[t.pts.size() / 2]) * 0.5;
    const grid::CellCoord cell = grid::cellAt(mid.x, mid.y);
    const glm::dvec2 o = grid::cellOrigin(cell);
    std::vector<Vertex> terrain, v;
    gen::TerrainSurface surface(terrain, gen::terrainQuads(0), grid::kCellSize);
    gen::addTerrain(terrain, plan.island(), cell, 0, nullptr, &surface);
    gen::addTracks(v, plan, cell, 0, surface);
    CHECK(!v.empty());
    std::vector<Vertex> fields;
    gen::addFields(fields, plan, cell, 0, surface);
    for (const Vertex& p : fields)
        CHECK(town::trackDistance(plan.tracks(), o + glm::dvec2(p.pos.x, p.pos.z)) >= town::kTrackHalf);
}

TEST_CASE("crop plants: on the rows of the fields, none on the roads crossing them") {
    const town::Plan& plan = plan42();
    std::vector<const town::Road*> roads;
    for (const town::Road& r : plan.roads().roads) roads.push_back(&r);
    int heads = 0, stalks = 0;
    // Seed 42: a wheat field a country road crosses, and a field of greens.
    for (const glm::dvec2 at : {glm::dvec2(-299.5, 518.9), glm::dvec2(-1811.5, -1462.4)}) {
        const grid::CellCoord cell = grid::cellAt(at.x, at.y);
        const glm::dvec2 o = grid::cellOrigin(cell);
        std::vector<gen::CropField> fields;
        gen::forEachField(plan, cell, [&](const gen::CropField& f) { fields.push_back(f); });
        std::vector<gen::Plant> plants;
        gen::addCropPlants(plants, plan, cell, roads);
        for (const gen::Plant& p : plants) {
            const glm::dvec2 w = o + glm::dvec2(p.pos.x, p.pos.z);
            for (const town::Road* r : roads)
                for (std::size_t k = 1; k < r->pts.size(); ++k)
                    REQUIRE(town::segmentDistance(w, r->pts[k - 1], r->pts[k]) > r->halfCorridor());
            // On a row of a field of its kind (rows kCropRow apart across it).
            bool onRow = false;
            for (const gen::CropField& f : fields) {
                const double u = glm::dot(w - f.site, f.across) / gen::kCropRow;
                onRow = onRow || (std::abs(u - std::round(u)) < 0.1 && (f.crop == town::Crop::Greens) == (p.model == gen::Model::CropHead));
            }
            CHECK(onRow);
            (p.model == gen::Model::CropHead ? heads : stalks)++;
        }
    }
    MESSAGE(heads << " heads, " << stalks << " stalk clumps");
    CHECK(heads > 1000);
    CHECK(stalks > 1000);
}

TEST_CASE("squares: a street on every side, the civic building facing it across the back one") {
    const town::Plan& plan = plan42();
    int hoods = 0, squares = 0, civic = 0, centres = 0;
    for (const town::Neighbourhood& h : plan.hoods())
        hoods += (h.zone == grid::Zone::Residential || h.zone == grid::Zone::Office) && !h.suburb && !h.village;
    for (std::uint32_t i = 0; i < plan.plots().size(); ++i) {
        const town::Plot& sq = plan.plots()[i];
        if (!sq.square) continue;
        ++squares;
        CAPTURE(sq.hood);
        const town::Neighbourhood& nb = plan.hoods()[std::size_t(sq.hood)];
        centres += nb.centreReach > 0.0;
        // A street just off the middle of every side (its corridor within 3 m of the edge).
        for (const glm::dvec2 side : {glm::dvec2(0, 1), glm::dvec2(0, -1), glm::dvec2(1, 0), glm::dvec2(-1, 0)}) {
            const glm::dvec2 edge = onPlot(sq, side * sq.size * 0.5);
            double d = 1e18;
            for (const town::Road& r : plan.roads().roads)
                for (std::size_t k = 1; k < r.pts.size(); ++k)
                    d = std::min(d, town::segmentDistance(edge, r.pts[k - 1], r.pts[k]) - r.halfCorridor());
            CHECK(d < 3.0);
            CHECK(d > -0.5);  // no street over it
        }
        // No other plot on it.
        for (const town::Plot& o : plan.plots()) {
            if (&o == &sq) continue;
            const glm::dvec2 dd = o.centre - sq.centre, h = sq.size * 0.5;
            CHECK(!(std::abs(glm::dot(dd, sq.right())) < h.x && std::abs(glm::dot(dd, sq.front)) < h.y));
        }
        // Its civic building: behind the back street, facing the square.
        for (std::uint32_t k = 0; k < plan.plots().size(); ++k) {
            const town::Plot& c = plan.plots()[k];
            if (!c.civic || c.hood != sq.hood) continue;
            CHECK(glm::dot(c.front, sq.front) > 0.99);
            const double behind = glm::dot(sq.centre - c.centre, sq.front);
            CHECK(behind > sq.size.y * 0.5 + 10.0);
            CHECK(behind < sq.size.y * 0.5 + 60.0);
            for (const Placement& b : planCell(plan, grid::cellAt(c.centre.x, c.centre.y)))
                if (b.plot == int(k)) {
                    CHECK(b.type == BuildingType::Civic);
                    ++civic;
                }
        }
        const grid::CellCoord cell = grid::cellAt(sq.centre.x, sq.centre.y);
        for (const Placement& b : planCell(plan, cell)) CHECK(b.plot != int(i));  // open
        std::vector<Vertex> v;
        addSquares(v, plan, cell, 0);
        mesh_checks::checkValid(v, 0.5f);
    }
    MESSAGE(squares, " squares in ", hoods, " neighbourhoods (", centres, " in small centres), ", civic, " civic buildings");
    CHECK(squares >= hoods * 2 / 3);
    CHECK(centres >= 2);
    CHECK(civic >= squares * 3 / 4);
}

TEST_CASE("low downtown patches: lofts, low offices and small warehouses, no high-rises") {
    const town::Plan& plan = plan42();
    std::map<BuildingType, int> low, high;
    for (int z = -4; z <= 3; ++z)
        for (int x = -4; x <= 3; ++x)
            for (const Placement& b : planCell(plan, {x, z})) {
                const glm::dvec2 c = grid::cellOrigin({x, z}) + glm::dvec2(b.centre);
                if (plan.zoneAt(c) != grid::Zone::Downtown) continue;
                const bool isLow = lowDowntown(plan, c);
                ++(isLow ? low : high)[b.type];
                if (!isLow) continue;
                CHECK(glm::length(c - grid::kTownCentre) >= kLowFromCentre);
                if (b.type == BuildingType::Office || b.type == BuildingType::Loft)
                    CHECK(randomBuilding(b.type, b.seed, b.lot, 0).office.facade.floors <= 5);
            }
    MESSAGE("low: ", low[BuildingType::Loft], " lofts, ", low[BuildingType::Office], " offices, ", low[BuildingType::Warehouse],
            " warehouses; elsewhere ", high[BuildingType::HighRise], " high-rises");
    CHECK(low[BuildingType::HighRise] == 0);
    CHECK(low[BuildingType::Loft] > 10);
    CHECK(low[BuildingType::Warehouse] > 3);
    CHECK(high[BuildingType::HighRise] > 100);
    CHECK(high[BuildingType::Loft] == 0);
}

TEST_CASE("flex buildings: one or two per residential and office neighbourhood, one by the square") {
    const town::Plan& plan = plan42();
    std::map<int, int> perHood;
    int built = 0, nearSquare = 0;
    for (std::uint32_t i = 0; i < plan.plots().size(); ++i) {
        const town::Plot& p = plan.plots()[i];
        if (!p.flex) continue;
        CHECK(!p.square);
        CHECK(!plan.hoods()[std::size_t(p.hood)].suburb);
        ++perHood[p.hood];
        for (const town::Plot& sq : plan.plots())
            if (sq.square && sq.hood == p.hood && glm::length(sq.centre - p.centre) < 120.0) ++nearSquare;
        for (const Placement& b : planCell(plan, grid::cellAt(p.centre.x, p.centre.y)))
            if (b.plot == int(i)) built += b.type == BuildingType::Flex;
    }
    for (const auto& [hood, n] : perHood) CHECK((n >= 1 && n <= 2));
    MESSAGE(perHood.size(), " neighbourhoods with flex plots, ", built, " built, ", nearSquare, " by a square");
    CHECK(perHood.size() >= 15);
    CHECK(nearSquare >= 12);
    CHECK(built >= int(perHood.size()));
}

TEST_CASE("buildings: what stands on the ground lies in the footprint (the pad is sampled there)") {
    const town::Plan& plan = plan42();
    int turrets = 0, checked = 0;
    for (int z = -8; z <= 8; z += 2)
        for (int x = -8; x <= 8; x += 2)
            for (const Placement& p : planCell(plan, {x, z})) {
                std::vector<Vertex> v;
                MeshBuilder m(v);
                generateBuilding(m, p.type, p.seed, p.lot, 0, 0);
                float out = 0.0f;  // (trim, steps and mullions stand a little proud)
                for (const Vertex& q : v)
                    if (q.pos.y < 0.01f)
                        out = std::max({out, p.footprint.min.x - q.pos.x, q.pos.x - p.footprint.max.x,
                                        p.footprint.min.y - q.pos.z, q.pos.z - p.footprint.max.y});
                CHECK_MESSAGE(out < 1.0f, "type ", int(p.type), " seed ", p.seed);
                const BuildingParams params = randomBuilding(p.type, p.seed, p.lot, 0);
                turrets += p.type == BuildingType::Victorian && params.victorian.turret;
                ++checked;
            }
    CHECK(checked > 200);
    CHECK(turrets >= 3);
}

TEST_CASE("buildings: foundations reach from the pad down to the ground, no deeper") {
    const town::Plan& plan = plan42();
    int deep = 0, reaching = 0, placements = 0;
    for (int z = -8; z <= 8; z += 4)
        for (int x = -8; x <= 8; x += 4) {
            const grid::CellCoord c{x, z};
            const glm::dvec2 o = grid::cellOrigin(c);
            std::vector<Vertex> v;
            addCellBuildings(v, plan, c, 0);
            for (const Vertex& q : v) deep += q.pos.y < plan.island().ground(o + glm::dvec2(q.pos.x, q.pos.z)) - kMaxPadDrop - 1.0;
            for (const Placement& p : planCell(plan, c)) {
                ++placements;
                // Some concrete at the footing, under the building's corner.
                for (const Vertex& q : v)
                    if (q.material == std::uint32_t(Material::Concrete) && std::abs(q.pos.y - p.footing) < 0.01f &&
                        glm::length(glm::vec2(q.pos.x, q.pos.z) - p.centre) < 60.0f) {
                        ++reaching;
                        break;
                    }
            }
        }
    CHECK(deep == 0);
    CHECK(placements > 30);
    CHECK(reaching == placements);
}

TEST_CASE("airfields in their cells: runway and apron flat on the pad, a hangar open to the runway, its colliders") {
    const town::Plan& plan = plan42();
    REQUIRE_FALSE(plan.airfields().empty());
    for (const town::Airfield& a : plan.airfields()) {
        const Hangar h = hangarOf(a);
        const glm::dvec2 mid = a.at(h.u, (h.front + h.back) * 0.5);
        const grid::CellCoord cell = grid::cellAt(mid.x, mid.y);
        for (int lod = 0; lod < kLodCount; ++lod) {
            CAPTURE(lod);
            std::vector<Vertex> v;
            addAirfields(v, plan, cell, lod);
            REQUIRE_FALSE(v.empty());
            CHECK(v.size() % 3 == 0);
            mesh_checks::checkValid(v, 0.99f);
            int steel = 0, flat = 0, under = 0;
            for (const Vertex& x : v) {
                steel += x.material == std::uint32_t(Material::CorrugatedSteel);
                if (x.normal.y < 0.999f || x.pos.y > a.height + 0.1) continue;
                ++flat;
                under += x.pos.y < a.height;
            }
            CHECK(steel > 0);
            CHECK(flat > 0);
            CHECK(under == 0);
        }
        std::vector<ColliderBox> boxes;
        airfieldBoxes(boxes, plan, cell);
        std::size_t nearbyBarracks = 0;
        if (a.military)
            for (const auto p : barracksOf(a)) {
                const auto at = a.at(p.x, p.y);
                nearbyBarracks += grid::cellAt(at.x, at.y) == cell ? 1u : 0u;
            }
        CHECK(boxes.size() == 8 + nearbyBarracks);  // hangar, tower and barracks owned by this cell
        // Through the door: the hangar's middle at head height, and the door's, are clear.
        for (const double v : {(h.front + h.back) * 0.5, h.front + 0.15}) {
            const glm::dvec2 p = a.at(h.u, v) - grid::cellOrigin(cell);
            const glm::vec3 q(float(p.x), float(a.height + 2.0), float(p.y));
            for (const ColliderBox& b : boxes) {
                const glm::vec3 d = q - b.centre;
                const glm::vec2 f = b.forward, r(f.y, -f.x);
                const bool inside = std::abs(d.x * r.x + d.z * r.y) <= b.half.x && std::abs(d.y) <= b.half.y &&
                                    std::abs(d.x * f.x + d.z * f.y) <= b.half.z;
                CHECK_FALSE(inside);
            }
        }
    }
}

#include "gen/colliders.hpp"
#include "gen/vegetation.hpp"

TEST_CASE("benches: on wide sidewalks and in parks downtown, off the carriageways, each with a collider") {
    const town::Plan& plan = planOf(42);
    int benches = 0;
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
                    CHECK(in.data[i].pos.y == doctest::Approx(plan.island().ground(p)).epsilon(1e-4));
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
    CHECK(benches > 100);
}

TEST_CASE("narrow megacity plots never produce unbounded foundations") {
    const town::Plan plan(town::catalogue(43).front());
    const grid::CellCoord cell{42, 10};
    const auto placements = planCell(plan, cell);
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
