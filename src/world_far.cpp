#include "gen/far_terrain.hpp"

#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/lake_surface.hpp"
#include "gen/river_surface.hpp"
#include "gen/metro_skyline.hpp"
#include "gen/distant_building.hpp"
#include "rng.hpp"

#include "gen/forest.hpp"
#include "gen/terrain_mesh.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace world {
namespace {

int skylineMasses(town::District district) {
    switch (district) {
        case town::District::Downtown: return 3;
        case town::District::Midtown: return 3;
        case town::District::Commercial: return 2;
        case town::District::InnerResidential: return 2;
        case town::District::Industrial: return 2;
        case town::District::Upscale: case town::District::Suburb: return 1;
        default: return 0;
    }
}

gen::BuildingType skylineType(town::District district, int index) {
    if (district == town::District::Downtown && index < 2) return gen::BuildingType::HighRise;
    if (district == town::District::Midtown && index == 0) return gen::BuildingType::HighRise;
    if (district == town::District::Industrial) return gen::BuildingType::Warehouse;
    if (district == town::District::Upscale || district == town::District::Suburb) return gen::BuildingType::Villa;
    if (index % 2 == 0) return gen::BuildingType::Office;
    return gen::BuildingType::Loft;
}

glm::vec2 skylineLot(gen::BuildingType type) {
    switch (type) {
        case gen::BuildingType::HighRise: return {260.0f, 320.0f};
        case gen::BuildingType::Warehouse: return {360.0f, 230.0f};
        case gen::BuildingType::Villa: return {84.0f, 112.0f};
        case gen::BuildingType::Loft: return {140.0f, 180.0f};
        default: return {160.0f, 205.0f};
    }
}

void addMetroMasses(std::vector<Vertex>& out, const town::Plan& plan, const FarTile& tile) {
    const glm::dvec2 origin = tile.origin(), end = origin + kFarTile[std::size_t(tile.level)];
    std::vector<const town::DistrictTile*> districts;
    for (const auto& [key, district] : plan.metro().districts()) {
        const auto centre = town::layoutCentre(district.cell);
        if (centre.x >= origin.x && centre.y >= origin.y && centre.x < end.x && centre.y < end.y &&
            skylineMasses(district.use) > 0)
            districts.push_back(&district);
    }
    std::sort(districts.begin(), districts.end(), [](const auto* a, const auto* b) {
        return grid::pack(a->cell.x, a->cell.y) < grid::pack(b->cell.x, b->cell.y);
    });
    MeshBuilder mesh(out);
    for (const auto* district : districts) {
        const glm::dvec2 centre = town::layoutCentre(district->cell);
        Rng placement(rng::hash(plan.seed(), 0xC17A, district->cell.x, district->cell.y));
        const int count = skylineMasses(district->use);
        for (int i = 0; i < count; ++i) {
            const auto type = skylineType(district->use, i);
            const double spread = type == gen::BuildingType::HighRise ? 460.0 : 650.0;
            const glm::dvec2 at = centre + glm::dvec2(placement.uniform(-float(spread), float(spread)),
                                                       placement.uniform(-float(spread), float(spread)));
            if (plan.metro().builtCoverage(at) < .2f || plan.parkCoverage(at) > 0.55f || plan.waterReserved(at, 48.0)) continue;
            const std::uint64_t seed = rng::hash(plan.seed(), 0xC17B, district->cell.x, district->cell.y, i);
            const glm::vec2 half = skylineLot(type) * 0.5f;
            const gen::Footprint lot{-half, half};
            const auto model = gen::randomBuilding(type, seed, lot, 0);
            gen::Placement building;
            building.type = type;
            building.seed = seed;
            building.lot = lot;
            building.footprint = gen::footprintOf(model);
            const float angle = placement.uniform(0.0f, 6.2831853f);
            building.forward = {std::sin(angle), std::cos(angle)};

            const std::size_t first = out.size();
            gen::addDistantBuilding(mesh, building);
            const glm::vec2 local(float(at.x - origin.x), float(at.y - origin.y));
            const glm::vec2 right(building.forward.y, -building.forward.x);
            const float base = float(plan.island().ground(at));
            for (std::size_t v = first; v < out.size(); ++v) {
                const glm::vec3 p = out[v].pos;
                const glm::vec2 xz = local + right * p.x + building.forward * p.z;
                out[v].pos = {xz.x, p.y + base, xz.y};
                const glm::vec3 n = out[v].normal;
                out[v].normal = {right.x * n.x + building.forward.x * n.z, n.y,
                                 right.y * n.x + building.forward.y * n.z};
            }
        }
    }
}

}              

std::optional<glm::vec3> farCropTint(const town::Plan& plan, glm::dvec2 p) {
    if (!plan.farmland(p)) return std::nullopt;
    const auto farm = plan.farmAt(p);
    const auto field = farm.fieldOf(p);
    const auto crop = town::cropOf(farm, field);
    if (crop == town::Crop::Pasture || !farm.contains(field, p)) return std::nullopt;
    constexpr glm::vec3 grass{0.11f, 0.156f, 0.056f};
    return town::cropColour(crop) / grass;
}

glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest, double pitch) {
    forest = gen::canopyCoverage(plan, p);
    if (pitch > 64.0) {
                                                                             
                                                                       
        forest *= 2.0f;
        for (const glm::dvec2 offset : {glm::dvec2(-1, -1), {-1, 1}, {1, -1}, {1, 1}})
            forest += gen::canopyCoverage(plan, p + offset * (pitch * 0.32));
        forest /= 6.0f;
    }
    glm::vec3 tint = glm::mix(glm::vec3(1.0f), gen::kHeathTint, float(plan.land(p).heath));
    if (const auto crop = farCropTint(plan, p)) tint = *crop;
    else tint *= gen::regionalTint(plan,p);
    if (plan.island().nearRiver(p, 48.0))
        tint *= gen::riverbankTint(plan.island().watershed(), p, plan.island().ground(p));
    return tint;
}

std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t) {
    std::vector<Vertex> out;
    const double size = kFarTile[std::size_t(t.level)], step = size / kFarQuads;
    // Spend geometry on regional ridgelines while keeping land-use sampling at its usual pitch.
    int quads = kFarQuads;
    if (t.level <= 1) {
        const auto& land = plan.island();
        const auto lo = t.origin(), hi = lo + size;
        const auto& mountain = land.massif();
        bool highland = mountain.placed &&
            glm::distance(mountain.summit, glm::clamp(mountain.summit, lo, hi)) < terrain::Massif::kReach;
        const bool alpine = highland;
        for (int j = 0; j < 3 && !highland; ++j)
            for (int i = 0; i < 3 && !highland; ++i)
                highland = land.ground(lo + glm::dvec2(i, j) * (size * .5)) > 450.0;
        if (highland) quads *= alpine ? 4 : 2;
    }
    gen::TerrainSurface surface(out, quads, size);
    gen::addTerrainPatch(out, plan.island(), t.origin(), size, quads, t.level ? 200.0f : 60.0f,
                         0.0, nullptr, t.level == 0, &surface, t.level == 0 ? 1 : quads / kFarQuads);
    if (out.empty()) return out;
                                                                      
    struct Look {
        glm::vec3 tint;
        float paved, forest;
    };
    std::unordered_map<std::uint64_t, gen::CityGround> groundByCell;
    const auto paving = [&](glm::dvec2 p) {
        const bool district = gen::pavedDistrict(plan.metro().district(p));
        if (t.level != 0)
            return district && !plan.waterReserved(p, step * 0.3)
                ? .93f + .12f * float(noise::fbm(plan.seed(), p / 290.0, 2)) : 0.0f;
        const auto cell = grid::cellAt(p.x, p.y);
        if (!district && !town::cityAt(plan.hoods(), plan.region(p), p) && plan.plotsIn(cell).empty())
            return 0.0f;
        const auto& ground = groundByCell.try_emplace(grid::key(cell), plan, cell).first->second;
        return ground.paved(p);
    };
    std::vector<Look> looks(std::size_t(kFarQuads + 1) * (kFarQuads + 1));
    for (int j = 0; j <= kFarQuads; ++j)
        for (int i = 0; i <= kFarQuads; ++i) {
            const glm::dvec2 p = t.origin() + glm::dvec2(i, j) * step;
            float forest = 0.0f;
            const glm::vec3 tint = plan.island().shore(p) > 0.0 ? farTint(plan, p, forest, step) : glm::vec3(1.0f);
            const double elevation = plan.island().ground(p);
            if (elevation < 2.5) forest = 0.0f;
            const float pave = elevation > 1.8 ? paving(p) : 0.0f;
            looks[std::size_t(j * (kFarQuads + 1) + i)] = {tint, pave, forest * (1.0f - pave)};
        }
    const auto mixLook = [](const Look& a, const Look& b, float t) {
        return Look{glm::mix(a.tint, b.tint, t), glm::mix(a.paved, b.paved, t), glm::mix(a.forest, b.forest, t)};
    };
    const auto look = [&](int x, int z) -> const Look& { return looks[std::size_t(z * (kFarQuads + 1) + x)]; };
    for (Vertex& v : out) {
        const glm::vec2 at = glm::clamp(glm::vec2(v.pos.x, v.pos.z) / float(step), glm::vec2(0), glm::vec2(kFarQuads));
        const glm::ivec2 lo = glm::min(glm::ivec2(at), glm::ivec2(kFarQuads - 1));
        const glm::vec2 f = at - glm::vec2(lo);
        const Look l = mixLook(mixLook(look(lo.x, lo.y), look(lo.x + 1, lo.y), f.x),
                               mixLook(look(lo.x, lo.y + 1), look(lo.x + 1, lo.y + 1), f.x), f.y);
        v.color = l.tint;
        v.uv.x = l.forest;
        v.uv.y = t.level == 0 ? l.paved :
            -l.paved * glm::smoothstep(2.0f, 12.0f, v.pos.y) * glm::smoothstep(.94f, .987f, v.normal.y);
    }
    gen::addLakeSurface(out, plan, t.origin(), size);
    gen::addRiverSurface(out, plan.island().watershed(), t.origin(), size, false, &surface);
    gen::addFarRoads(out, plan, t.origin(), size, surface, t.level == 0);
    gen::addFarAirfields(out, plan, t.origin(), size, surface);
    if (t.level == 1 || t.level == 2) addMetroMasses(out, plan, t);
    if (t.level >= 2) return out;
                                                                              
                                                                              
    const int blocks = int(size / town::kLayoutSize);
    const auto first = town::layoutAt(t.origin());
    std::vector<Vertex> buildings;
    for (int z = 0; z < blocks; ++z)
        for (int x = 0; x < blocks; ++x) {
            const glm::ivec2 block = first + glm::ivec2(x, z);
            const bool urban = gen::hasLayoutBuildings(plan, block);
            // Regional tiles use district silhouettes. Only the local tile needs its street layout.
            if (t.level == 1 && urban && plan.metro().tile(block)) continue;
            constexpr int side = town::kCellsPerLayoutSide;
            for (int cz = 0; cz < side; ++cz)
                for (int cx = 0; cx < side; ++cx) {
                    const grid::CellCoord cell{block.x * side + cx, block.y * side + cz};
                    const auto origin = grid::cellOrigin(cell);
                    if (!plan.bounds().contains(cell) || (!urban && plan.plotsIn(cell).empty() &&
                        (t.level != 0 || !plan.farmland(origin + grid::kCellSize * .5)))) continue;
                    buildings.clear();
                    gen::addCellBuildings(buildings, plan, cell, gen::kLodCount - 1, urban || t.level > 0, t.level > 0);
                    const auto delta = origin - t.origin();
                    const glm::vec3 shift(float(delta.x), 0.0f, float(delta.y));
                    for (Vertex& v : buildings) v.pos += shift;
                    out.insert(out.end(), buildings.begin(), buildings.end());
                }
        }
    return out;
}

}                    
