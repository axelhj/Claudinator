#include "world.hpp"

#include "gen/airfield.hpp"
#include "gen/ruins.hpp"
#include "gen/vegetation.hpp"
#include "gen/terrain_mesh.hpp"
#include "terrain_lod.hpp"

#include <cstdio>

std::shared_ptr<const world::Ruins> World::ruinsFor(const world::FarTile& tile) const {
    const auto it=skyline_.find(tile.key());
    return it==skyline_.end() ? nullptr : it->second;
}

// Only shape changes invalidate the two far levels that still place
// individual buildings. Firing windows, ground marks and trees stay local.
// Keep the previous tile resident while workers build the new silhouette.
void World::updateSkyline(const fire::Cell& cell) {
    const auto old=damage(cell.coord);
    const auto newRuin=[&](const auto& building) {
        const auto* previous=old ? old->find(building.seed) : nullptr;
        return building.ruined() && (!previous || !previous->ruined());
    };
    if (std::none_of(cell.buildings.begin(),cell.buildings.end(),newRuin)) return;
    auto destroyed=std::make_shared<fire::Cell>();
    destroyed->coord=cell.coord;
    for (const auto& b:cell.buildings) if (b.ruined()) destroyed->buildings.push_back(b);
    const auto origin=grid::cellOrigin(cell.coord);
    for (int level=0;level<2;++level) {
        const auto coord=glm::ivec2(glm::floor(origin/world::kFarTile[level]));
        const auto tile=world::FarTile{level,coord.x,coord.y};
        auto& current=skyline_[tile.key()];
        auto next=std::make_shared<world::Ruins>();
        if (current) *next=*current;
        (*next)[grid::key(cell.coord)]=destroyed;
        current=std::move(next);
        if (auto it=farTiles_.find(tile.key());it!=farTiles_.end()) {
            auto& state=it->second;
            if (state.requested) workers_.cancel(tile.key());
            state.requested=false;
            state.dirty=true;
        }
    }
}

CellMesh damagedCell(const town::Plan& plan,grid::CellCoord cell,int lod,fire::Snapshot damage) {
    auto vertices=gen::generateCell(plan,cell,lod,damage.get());
    gen::Instances plants;
    if (plan.showcase()==town::Showcase::None || plan.showcase()==town::Showcase::Farms ||
        plan.showcase()==town::Showcase::Dirt) plants=gen::plantCell(plan,cell,lod);
    if (damage) gen::burntTrees(vertices,plants,*damage,lod);
    CellMesh mesh{cell,lod,pack::indexedCell(vertices),std::move(plants)};
    mesh.terrainError=terrain::projectedErrorOfCell(plan.island(),cell);
    mesh.damage=std::move(damage);
    return mesh;
}

namespace {

class GeneratedWorldContent final : public WorldContent {
public:
    explicit GeneratedWorldContent(const town::RegionFrame& frame) : plan_(frame) {}
    GeneratedWorldContent(const town::RegionFrame& frame, town::Showcase showcase) : plan_(frame, showcase) {}
    const town::Plan& plan() const override { return plan_; }
    grid::Bounds bounds() const override { return plan_.bounds(); }
    bool urban(glm::dvec2 at) const override { return plan_.metro().tile(town::layoutAt(at)) != nullptr; }

    CellMesh makeCell(grid::CellCoord cell, int lod) const override {
        return damagedCell(plan_,cell,lod,{});
    }

    FarMesh makeFar(const world::FarTile& tile) const override {
        if (plan_.showcase() != town::Showcase::None) {
            std::vector<Vertex> ground;
            const double size = world::kFarTile[std::size_t(tile.level)];
            const bool airports = plan_.showcase() == town::Showcase::Airports;
            gen::TerrainSurface terrain(ground, world::kFarQuads, size);
            gen::addTerrainPatch(ground, plan_.island(), tile.origin(), size, world::kFarQuads,
                                 tile.level ? 200.0f : 60.0f, 0.0, nullptr, tile.level == 0, airports ? &terrain : nullptr);
            if (airports) gen::addFarAirfields(ground, plan_, tile.origin(), size, terrain);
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
