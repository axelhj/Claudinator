#include "world.hpp"

#include "gen/vegetation.hpp"

#include <cstdio>

namespace {

class GeneratedWorldContent final : public WorldContent {
public:
    explicit GeneratedWorldContent(const town::RegionFrame& frame) : plan_(frame) {}
    const town::Plan& plan() const override { return plan_; }
    grid::Bounds bounds() const override { return plan_.bounds(); }
    bool urban(glm::dvec2 at) const override { return plan_.metro().tile(town::layoutAt(at)) != nullptr; }

    CellMesh makeCell(grid::CellCoord cell, int lod) const override {
        return {cell, lod, pack::indexedCell(gen::generateCell(plan_, cell, lod)),
                gen::plantCell(plan_, cell, lod)};
    }

    FarMesh makeFar(const world::FarTile& tile) const override {
        return {tile, pack::indexed(world::farTerrain(plan_, tile))};
    }

private:
    const town::Plan plan_;
};

}  // namespace

World::World(std::uint64_t seed, int threads, bool far)
    : World(town::RegionFrame{.worldSeed = seed, .terrainSeed = seed}, threads, far) {}

World::World(const town::RegionFrame& frame, int threads, bool far, bool profile, std::chrono::steady_clock::time_point started)
    : World(std::make_shared<GeneratedWorldContent>(frame), threads, far) {
    if (profile) std::printf("world plan ready in %.2f s\n",
                             std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
}
