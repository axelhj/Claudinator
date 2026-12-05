#include "gen/far_terrain.hpp"

#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/lake_surface.hpp"
#include "gen/metro_skyline.hpp"

#include "gen/forest.hpp"
#include "gen/terrain_mesh.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace world {

glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest, double pitch) {
    constexpr glm::vec3 kGrass{0.11f, 0.156f, 0.056f}, kForest{0.28f, 0.42f, 0.30f};
    const auto coverage = [&](glm::dvec2 q) {
        const auto district = plan.metro().district(q);
        const float amount = gen::forestDensity(plan, q);
        if (district == town::District::Rural) return amount;
        return amount * (gen::pavedDistrict(district) ? 0.20f : 0.70f);
    };
    forest = coverage(p);
    if (pitch > 64.0) {
        // Filter area coverage before shading. A single sample can fall in a
        // glade, making an entire kilometre of woodland read as grass.
        forest *= 2.0f;
        for (const glm::dvec2 offset : {glm::dvec2(-1, -1), {-1, 1}, {1, -1}, {1, 1}})
            forest += coverage(p + offset * (pitch * 0.32));
        forest /= 6.0f;
    }
    glm::vec3 tint = glm::mix(glm::vec3(1.0f), gen::kHeathTint, float(plan.land(p).heath));
    if (plan.farmland(p)) {
        const town::Farm f = plan.farmAt(p);
        const town::Crop c = town::cropOf(f, f.fieldOf(p));
        if (c != town::Crop::Pasture) tint = town::cropColour(c) / kGrass;
    }
    return glm::mix(tint, kForest, glm::smoothstep(0.08f, 0.65f, forest));
}

std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t) {
    std::vector<Vertex> out;
    const double size = kFarTile[std::size_t(t.level)], step = size / kFarQuads;
    gen::addTerrainPatch(out, plan.island(), t.origin(), size, kFarQuads, t.level ? 200.0f : 60.0f, 0.0);
    if (out.empty()) return out;
    // Tint and canopy on the grid points (skirts share their edge's).
    struct Look {
        glm::vec3 tint;
        float raise, paved;
    };
    std::vector<Look> looks(std::size_t(kFarQuads + 1) * (kFarQuads + 1));
    for (int j = 0; j <= kFarQuads; ++j)
        for (int i = 0; i <= kFarQuads; ++i) {
            const glm::dvec2 p = t.origin() + glm::dvec2(i, j) * step;
            float forest = 0.0f;
            const glm::vec3 tint = plan.island().shore(p) > 0.0 ? farTint(plan, p, forest, step) : glm::vec3(1.0f);
            const bool paved = gen::pavedDistrict(plan.metro().district(p));
            const float pave = paved ? .93f + .12f * float(noise::fbm(plan.seed(), p / 290.0, 2)) : 0.0f;
            const float raise = t.level < 2 ? gen::kCanopyHeight * glm::smoothstep(0.5f, 0.9f, forest) : 0.0f;
            looks[std::size_t(j * (kFarQuads + 1) + i)] = {tint, raise, pave};
        }
    for (Vertex& v : out) {
        const int i = std::clamp(int(std::lround(v.pos.x / step)), 0, kFarQuads), j = std::clamp(int(std::lround(v.pos.z / step)), 0, kFarQuads);
        const Look& l = looks[std::size_t(j * (kFarQuads + 1) + i)];
        v.color = l.tint, v.pos.y += l.raise;
        v.uv.y = -l.paved * glm::smoothstep(2.0f, 12.0f, v.pos.y) * glm::smoothstep(.94f, .987f, v.normal.y);
    }
    gen::addLakeSurface(out, plan, t.origin(), size);
    gen::addFarRoads(out, plan, t.origin(), size, kFarQuads, t.level == 0);
    if (t.level >= 2) return out;
    // Both tile scales reuse the placement used by the streamed cells. At the
    // broader scale a seeded subset retains the outline without dense blocks.
    const int blocks = int(size / town::kLayoutSize);
    const auto first = town::layoutAt(t.origin());
    std::vector<Vertex> buildings;
    for (int z = 0; z < blocks; ++z)
        for (int x = 0; x < blocks; ++x) {
            const glm::ivec2 block = first + glm::ivec2(x, z);
            const bool urban = gen::hasLayoutBuildings(plan, block);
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

}  // namespace world
