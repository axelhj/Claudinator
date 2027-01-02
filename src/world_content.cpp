#include "world.hpp"
#include "flight_preview.hpp"
#include "fire_scars.hpp"
#include "gen/colliders.hpp"
#include "region_cache.hpp"

#include "gen/airfield.hpp"
#include "gen/metro_skyline.hpp"
#include "gen/dugout.hpp"
#include "gen/dugout_cut.hpp"
#include "gen/ruins.hpp"
#include "gen/vegetation.hpp"
#include "gen/terrain_mesh.hpp"
#include "terrain_lod.hpp"

#include <cstdio>
#include <limits>

pack::Mesh world::FlightPreview::mesh(const terrain::Island& land,grid::Bounds bounds) const {
    constexpr int radius=20, row=2*radius+1;
    pack::Mesh out;
    out.vertices.reserve(row*row);
    out.indices.reserve(6*(row-1)*(row-1));
    const auto low=land.desert() ? glm::vec3(.44f,.31f,.16f) : glm::vec3(.09f,.15f,.055f);
    for (int z=-radius;z<=radius;++z) for (int x=-radius;x<=radius;++x) {
        const auto local=glm::dvec2(x,z)*pitch;
        const auto p=centre+local;
        const bool inside=glm::all(glm::lessThanEqual(glm::abs(p),bounds.half()));
        const auto s=inside ? land.sample(p) : terrain::Sample{-80.,-pitch,{}};
        const auto tint=glm::mix(low,glm::vec3(.55f),glm::smoothstep(400.f,2000.f,float(s.height)));
        const float y=std::clamp(float(s.height)*.25f,1.f,120.f);
        // Interpolate signed shore distance across the coarse triangles.
        const float shore=float(std::clamp(s.shore/pitch,-1.,1.));
        const auto i=std::uint32_t(out.vertices.size());
        out.vertices.push_back(pack::vertex({{float(local.x),y,float(local.y)},{0,1,0},{0,shore},tint,
                                            std::uint32_t(Material::Ground)}));
        if (x>-radius && z>-radius)
            out.indices.insert(out.indices.end(),{i-row-1,i-1,i-row,i-row,i-1,i});
    }
    // Reuse the sampled grid. Its height is compressed to sit below
    // incoming tiles, so recover the original gradient for lighting.
    for (int z=1;z+1<row;++z) for (int x=1;x+1<row;++x) {
        const auto i=z*row+x;
        const auto y=[&](int k){return out.vertices[k].pos.y;};
        const auto n=glm::normalize(glm::vec3(y(i-1)-y(i+1),float(pitch*.5),y(i-row)-y(i+row)));
        out.vertices[i].normalMaterial=pack::octNormal(n) | (std::uint32_t(Material::Ground)<<24);
    }
    out.groundIndices=out.surfaceIndices=out.opaqueIndices=out.translucentOffset=out.indices.size();
    return out;
}

bool World::loadingAhead(glm::dvec2 forward) const {
    if (!far_ || idle_ || !previousCamera_) return false;
    const auto ahead=[&](glm::dvec2 p) { return world::distantAhead(p-*previousCamera_,forward); };
    for (const auto& [id,s]:farTiles_)
        if (!s.resident && s.requested && ahead(s.tile.origin()+.5*world::kFarTile[s.tile.level])) return true;
    for (const auto& [id,s]:cells_)
        if (s.resident==world::kNone && s.requested!=world::kNone &&
            ahead(grid::cellOrigin(s.cell)+.5*grid::kCellSize)) return true;
    return false;
}

fire::Snapshot World::damage(grid::CellCoord cell) const {
    return damage_.get(grid::key(cell));
}

std::shared_ptr<const world::Ruins> World::ruinsFor(const world::FarTile& tile) const {
    return skyline_.get(tile.key());
}

void World::recordDamageAt(double time) {
    endDamageReplay();
    damage_.record(time);
    if (far_) skyline_.record(time);
}

void World::showDamageAt(double time) {
    damage_.seek(time, [this](auto id) { invalidateCell(id, true); });
    if (far_) skyline_.seek(time, [this](auto id) { invalidateSkyline(id); });
}

void World::endDamageReplay() {
    if (damage_.replaying() || skyline_.replaying())
        showDamageAt(std::numeric_limits<double>::infinity());
}

void World::clearDamageHistory() {
    endDamageReplay();
    damage_.clear();
    skyline_.clear();
}

void World::invalidateCell(std::uint64_t id, bool replay) {
    const auto it = cells_.find(id);
    if (it == cells_.end()) return;
    auto& state = it->second;
    if (state.requested != world::kNone) workers_.cancel(id);
    state.requested = world::kNone;
    state.dirty = state.resident != world::kNone && state.version != damage_.get(id);
    // An opening must replace the unbroken exterior atomically, just as
    // a replay seek replaces a later version of the same building.
    const auto next=damage_.get(id);
    const bool breached=state.dirty && next && std::any_of(next->buildings.begin(),next->buildings.end(),[&](const auto& b) {
        const auto* old=state.version ? state.version->find(b.seed) : nullptr;
        return (gen::ruinCandidate(b) && (!old || old->stage!=b.stage)) ||
               b.breaches.size()>(old ? old->breaches.size() : 0u);
    });
    state.replaySwap = state.dirty && (replay || breached);
    idle_ = false;
}

void World::invalidateSkyline(std::uint64_t id) {
    const auto it = farTiles_.find(id);
    if (it == farTiles_.end()) return;
    auto& state = it->second;
    if (state.requested) workers_.cancel(id);
    state.requested = false;
    const auto version = skyline_.get(id);
    state.dirty = state.resident && state.version != version;
    idle_ = false;
    if (state.dirty) {
        if (const auto* cached = skyline_.cached(id, state.tile.level, version)) {
            std::lock_guard lock(doneMutex_);
            farDone_.push_back(*cached);
            state.requested = true;
        }
    }
}

void World::applyDamage(std::vector<fire::Snapshot> updates) {
    if (!updates.empty()) endDamageReplay();
    for (const auto& snapshot : updates) {
        if (!snapshot) continue;
        const auto id = grid::key(snapshot->coord);
        if (far_) updateSkyline(*snapshot);
        if (damage_.set(id,snapshot->unloaded ? nullptr : snapshot)) invalidateCell(id);
    }
}

void World::updateSkyline(const fire::Cell& cell) {
    const auto old = damage(cell.coord);
    const auto changed = [&](const auto& building) {
        const auto* previous = old ? old->find(building.seed) : nullptr;
        return (gen::ruinCandidate(building) && (!previous || previous->stage != building.stage)) ||
            (!building.breaches.empty() && (!previous || previous->breaches.size()!=building.breaches.size() ||
                previous->settled()!=building.settled()));
    };
    const auto removed = [&](const auto& building) {
        if (!gen::ruinCandidate(building) && building.breaches.empty()) return false;
        const auto* current = cell.find(building.seed);
        return !current || (!gen::ruinCandidate(*current) && current->breaches.empty());
    };
    if (std::none_of(cell.buildings.begin(), cell.buildings.end(), changed) &&
        (!old || std::none_of(old->buildings.begin(), old->buildings.end(), removed))) return;
    auto destroyed = std::make_shared<fire::Cell>();
    destroyed->coord = cell.coord;
    for (const auto& b : cell.buildings) if (gen::ruinCandidate(b) || !b.breaches.empty()) destroyed->buildings.push_back(b);
    const auto origin = grid::cellOrigin(cell.coord);
    const auto block = town::layoutAt(origin);
    // At level 1 these blocks contain district masses with no individual
    // building identities. Match the skip in farTerrain.
    const bool proxy = plan().metro().tile(block) && gen::hasLayoutBuildings(plan(),block);
    for (int level = 0; level < (proxy ? 1 : 2); ++level) {
        const auto coord = glm::ivec2(glm::floor(origin / world::kFarTile[level]));
        const auto tile = world::FarTile{level, coord.x, coord.y};
        const auto current = ruinsFor(tile);
        auto next = std::make_shared<world::Ruins>();
        if (current) *next = *current;
        if (destroyed->buildings.empty()) next->erase(grid::key(cell.coord));
        else (*next)[grid::key(cell.coord)] = destroyed;
        if (skyline_.set(tile.key(), next->empty() ? nullptr : next)) invalidateSkyline(tile.key());
    }
}

static gen::Instances plantLayout(const town::Plan& plan,grid::CellCoord cell,int lod) {
    if (plan.showcase()==town::Showcase::None || plan.showcase()==town::Showcase::Farms ||
        plan.showcase()==town::Showcase::Dirt) return gen::plantCell(plan,cell,lod);
    return {};
}

static CellMesh buildCell(const town::Plan& plan,grid::CellCoord cell,int lod,fire::Snapshot damage,
                          const gen::Instances* original) {
    // Building spans already include cuts and rubble. Tree damage only
    // appends or recolours vertices, but dugouts recut the finished mesh.
    const bool recut=damage && !damage->excavations.empty();
    std::vector<cull::Building> blocks;
    std::vector<glm::vec4> lamps;
    std::vector<gen::armoury::Site> counters;
    auto vertices=gen::generateCell(plan,cell,lod,damage.get(),recut ? nullptr : &blocks,&lamps,&counters);
    auto plants=original ? *original : plantLayout(plan,cell,lod);
    if (damage && damage->burntPatches) {
        auto expanded=*damage;
        fire::expandScars(expanded,gen::fireRoots(plants));
        gen::burntTrees(vertices,plants,expanded,lod);
    } else if (damage) gen::burntTrees(vertices,plants,*damage,lod);
    if (damage) for (const auto& d:damage->excavations) {
        gen::cutDugout(vertices,cell,d);
        if (grid::cellAt(d.centre.x,d.centre.z)!=cell) continue;
        const auto first=vertices.size();
        gen::addDugout(vertices,d,lod);
        const auto origin=grid::cellOrigin(cell);
        for (auto i=first;i<vertices.size();++i) {
            auto& v=vertices[i];
            v.pos=glm::vec3(d.world(v.pos)-glm::dvec3(origin.x,0,origin.y));
            auto n=d.right()*double(v.normal.x)+d.front*double(v.normal.z);
            v.normal={n.x,v.normal.y,n.y};
        }
    }
    CellMesh mesh{cell,lod,pack::indexedCell(vertices,std::move(blocks)),std::move(plants)};
    mesh.mesh.counters=std::move(counters);
    mesh.mesh.lamps.insert(mesh.mesh.lamps.end(),lamps.begin(),lamps.end());
    mesh.terrainError=terrain::projectedErrorOfCell(plan.island(),cell);
    mesh.damage=std::move(damage);
    return mesh;
}

CellMesh World::rebuild(grid::CellCoord cell,int lod,fire::Snapshot damage,CellPlanting* planting) const {
    if (planting) std::call_once(planting->ready,[&] { planting->original=plantLayout(plan(),cell,lod); });
    return buildCell(plan(),cell,lod,std::move(damage),planting ? &planting->original : nullptr);
}

CellMesh damagedCell(const town::Plan& plan,grid::CellCoord cell,int lod,fire::Snapshot damage) {
    return buildCell(plan,cell,lod,std::move(damage),nullptr);
}

namespace {

class GeneratedWorldContent final : public WorldContent {
public:
    explicit GeneratedWorldContent(const town::RegionFrame& frame, town::Survey* survey=nullptr)
        : plan_(frame,{},survey) {}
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

std::shared_ptr<const WorldContent> generateRegion(const town::RegionFrame& frame) {
    return std::make_shared<GeneratedWorldContent>(frame);
}

std::shared_ptr<const WorldContent> surveyRegion(const town::RegionFrame& frame,town::Survey& survey) {
    return std::make_shared<GeneratedWorldContent>(frame,&survey);
}

World::World(const town::RegionFrame& frame, int threads, town::Showcase showcase)
    : World(showcase == town::Showcase::None ? std::make_shared<GeneratedWorldContent>(frame)
                                           : std::make_shared<GeneratedWorldContent>(frame, showcase),
            threads, true) {}

World::World(std::uint64_t seed, int threads, bool far)
    : World(town::RegionFrame{.worldSeed = seed, .terrainSeed = seed}, threads, far) {}

World::World(const town::RegionFrame& frame, int threads, bool far, bool profile, std::chrono::steady_clock::time_point started)
    : World(generateRegion(frame), threads, far) {
    if (profile) std::printf("world plan ready in %.2f s\n",
                             std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
}
