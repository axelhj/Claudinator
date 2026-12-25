#include "world.hpp"

#include "gen/vegetation.hpp"
#include "gen/terrain_mesh.hpp"
#include "mesh.hpp"
#include "terrain_lod.hpp"

#include <cstdio>

namespace {

class GeneratedWorldContent final : public WorldContent {
public:
    explicit GeneratedWorldContent(const town::RegionFrame& frame) : plan_(frame) {}
    GeneratedWorldContent(const town::RegionFrame& frame, town::Showcase showcase) : plan_(frame, showcase) {}
    const town::Plan& plan() const override { return plan_; }
    grid::Bounds bounds() const override { return plan_.bounds(); }
    bool urban(glm::dvec2 at) const override { return plan_.metro().tile(town::layoutAt(at)) != nullptr; }

    CellMesh makeCell(grid::CellCoord cell, int lod) const override {
        CellMesh mesh{cell, lod, pack::indexedCell(gen::generateCell(plan_, cell, lod)), {}};
        if (plan_.showcase() == town::Showcase::None || plan_.showcase() == town::Showcase::Farms ||
            plan_.showcase() == town::Showcase::Dirt) mesh.plants = gen::plantCell(plan_, cell, lod);
        mesh.terrainError = terrain::projectedErrorOfCell(plan_.island(), cell);
        return mesh;
    }

    FarMesh makeFar(const world::FarTile& tile) const override {
        if (plan_.showcase() != town::Showcase::None) {
            std::vector<Vertex> ground;
            const double size = world::kFarTile[std::size_t(tile.level)];
            gen::addTerrainPatch(ground, plan_.island(), tile.origin(), size, world::kFarQuads,
                                 tile.level ? 200.0f : 60.0f, 0.0, nullptr, tile.level == 0);
            if (tile.level == 0 && plan_.showcase() == town::Showcase::Airports) {
                MeshBuilder mesh(ground);
                mesh.surface = {Material::Asphalt, {0.64f, 0.64f, 0.64f}};
                const auto origin = tile.origin();
                for (const auto& a : plan_.showcaseAirfields(origin, origin + size)) {
                    const auto p = a.centre - origin;
                    if (p.x < 0.0 || p.y < 0.0 || p.x >= size || p.y >= size) continue;
                    mesh.quad({float(p.x), float(a.height + 0.3), float(p.y)},
                              glm::vec3(-a.along.x, 0.0, -a.along.y) * float(a.length * 0.5),
                              glm::vec3(a.side.x, 0.0, a.side.y) * float(a.width * 0.5));
                }
            }
            return {tile, pack::indexedCell(ground)};
        }
        return {tile, pack::indexedCell(world::farTerrain(plan_, tile))};
    }

private:
    const town::Plan plan_;
};

}              

World::World(const town::RegionFrame& frame, int threads, town::Showcase showcase)
    : World(showcase == town::Showcase::None ? std::make_shared<GeneratedWorldContent>(frame)
                                           : std::make_shared<GeneratedWorldContent>(frame, showcase),
            threads, true) {}

World::World(std::uint64_t seed, int threads, bool far)
    : World(town::RegionFrame{.worldSeed = seed, .terrainSeed = seed}, threads, far) {}

World::World(const town::RegionFrame& frame, int threads, bool far, bool profile, std::chrono::steady_clock::time_point started)
    : World(std::make_shared<GeneratedWorldContent>(frame), threads, far) {
    if (profile) std::printf("world plan ready in %.2f s\n",
                             std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
}
