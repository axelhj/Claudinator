#include "world.hpp"

#include "gen/metro_skyline.hpp"

#include "gen/forest.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/vegetation.hpp"
#include "mesh.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>

namespace world {

double cellDistance(grid::CellCoord c, glm::dvec2 p) {
    const glm::dvec2 mn = grid::cellOrigin(c), mx = mn + glm::dvec2(grid::kCellSize);
    return glm::length(p - glm::clamp(p, mn, mx));
}

// Keep all street-view rings through low flight. At cruising altitude the outer
// ring shrinks to 1.6 km and contains only coarse cells; far tiles cover the rest.
static double flightRangeScale(double aboveGround) {
    return 1.0 - 0.68 * glm::smoothstep(175.0, 550.0, aboveGround);
}

int chooseLod(double d, int current, double aboveGround) {
    if (aboveGround > 175.0) d = std::hypot(d, aboveGround - 175.0);
    const double scale = flightRangeScale(aboveGround);
    int lod = 0;
    while (lod < gen::kLodCount && d > kLodRange[lod] * scale) ++lod;
    if (lod == gen::kLodCount) lod = kNone;
    const bool coarser = current != kNone && (lod == kNone || lod > current);
    if (coarser && d <= kLodRange[current] * scale + kHysteresis) return current;
    return lod;
}

double tileDistance(const FarTile& t, glm::dvec2 p) {
    const glm::dvec2 mn = t.origin(), mx = mn + glm::dvec2(kFarTile[std::size_t(t.level)]);
    return glm::length(p - glm::clamp(p, mn, mx));
}

std::vector<FarTile> farTiles(glm::dvec2 camera, grid::Bounds bounds, bool fillNear, double aboveGround, double detailRange) {
    std::vector<FarTile> out;
    const glm::dvec2 half = bounds.half();
    const auto inWorld = [half](const FarTile& t) {
        const glm::dvec2 mn = t.origin(), mx = mn + glm::dvec2(kFarTile[std::size_t(t.level)]);
        return mx.x > -half.x && mx.y > -half.y && mn.x < half.x && mn.y < half.y;
    };
    const auto covered = [&](const FarTile& t) {  // its far corner within the cells' reach
        const glm::dvec2 mn = t.origin(), mx = mn + glm::dvec2(kFarTile[std::size_t(t.level)]);
        const glm::dvec2 far = glm::max(glm::abs(camera - mn), glm::abs(camera - mx));
        return glm::length(far) < kLodRange.back() - grid::kCellSize;
    };
    const double range = std::clamp(aboveGround * 12.0, kFarRange[1], kFarRange.back());
    const int outer = range <= kFarRange[1] ? 1 : range <= kFarRange[2] ? 2 : 3;
    const int inner = aboveGround > 30000.0 ? 2 : aboveGround > 6000.0 ? 1 : 0;
    const auto visit = [&](const auto& self, FarTile tile) -> void {
        const double d = tileDistance(tile, camera);
        if (!inWorld(tile) || d > range) return;
        const double split = tile.level <= 1 ? detailRange : kFarRange[std::size_t(tile.level - 1)];
        if (tile.level > inner && d < split) {
            for (int z = 0; z < 4; ++z)
                for (int x = 0; x < 4; ++x)
                    self(self, {tile.level - 1, tile.x * 4 + x, tile.z * 4 + z});
        } else if (tile.level > 0 || fillNear || !covered(tile)) out.push_back(tile);
    };
    const double size = kFarTile[std::size_t(outer)];
    const glm::ivec2 c(glm::floor(camera / size));
    const int reach = int(std::ceil(range / size));
    for (int z = c.y - reach; z <= c.y + reach; ++z)
        for (int x = c.x - reach; x <= c.x + reach; ++x) visit(visit, {outer, x, z});
    return out;
}

glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest) {
    constexpr glm::vec3 kGrass{0.11f, 0.156f, 0.056f}, kForest{0.42f, 0.55f, 0.45f};  // bake_material.frag's grass
    forest = gen::forestDensity(plan, p);
    glm::vec3 tint = glm::mix(glm::vec3(1.0f), gen::kHeathTint, float(plan.land(p).heath));
    if (plan.farmland(p)) {
        const town::Farm f = plan.farmAt(p);
        const town::Crop c = town::cropOf(f, f.fieldOf(p));
        if (c != town::Crop::Pasture) tint = town::cropColour(c) / kGrass;
    }
    const auto district = plan.metro().district(p);
    if (district != town::District::Rural && district != town::District::Airport && district != town::District::Docks) {
        const bool compact = district == town::District::Downtown || district == town::District::Midtown ||
                             district == town::District::InnerResidential || district == town::District::Commercial;
        // Predominantly paved districts should not lift roofs into the raised forest layer.
        forest *= compact ? 0.20f : 0.70f;
        const glm::vec3 buildings(0.65f, .57f, 0.83f);
        tint = glm::mix(tint, buildings, (compact ? .90f : .70f) * (1.0f - .50f * forest));
    }
    return glm::mix(tint, kForest, glm::smoothstep(0.3f, 0.8f, forest));
}

std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t) {
    std::vector<Vertex> out;
    const double size = kFarTile[std::size_t(t.level)], step = size / kFarQuads;
    gen::addTerrainPatch(out, plan.island(), t.origin(), size, kFarQuads, t.level ? 200.0f : 60.0f, 0.0);
    if (out.empty()) return out;
    // Tint and canopy on the grid points (skirts share their edge's).
    struct Look {
        glm::vec3 tint;
        float raise, forest;
    };
    std::vector<Look> looks(std::size_t(kFarQuads + 1) * (kFarQuads + 1));
    for (int j = 0; j <= kFarQuads; ++j)
        for (int i = 0; i <= kFarQuads; ++i) {
            const glm::dvec2 p = t.origin() + glm::dvec2(i, j) * step;
            float forest = 0.0f;
            const glm::vec3 tint = plan.island().shore(p) > 0.0 ? farTint(plan, p, forest) : glm::vec3(1.0f);
            looks[std::size_t(j * (kFarQuads + 1) + i)] = {tint, t.level < 2 ? gen::kCanopyHeight * glm::smoothstep(0.5f, 0.9f, forest) : 0.0f, forest};
        }
    for (Vertex& v : out) {
        const int i = std::clamp(int(std::lround(v.pos.x / step)), 0, kFarQuads), j = std::clamp(int(std::lround(v.pos.z / step)), 0, kFarQuads);
        const Look& l = looks[std::size_t(j * (kFarQuads + 1) + i)];
        v.color = l.tint, v.pos.y += l.raise;
    }
    gen::addFarRoads(out, plan, t.origin(), size, kFarQuads, t.level == 0);
    if (t.level >= 2) return out;
    // Small tiles: the buildings of the towns in them at the coarsest LOD (blocks with painted
    // windows), so a distant town stands up on the skyline, not just as ground.
    if (t.level == 0) {
        const int n = int(size / grid::kCellSize);
        const glm::ivec2 c0 = glm::ivec2(glm::floor(t.origin() / grid::kCellSize));
        const bool planned = gen::usePlannedSkyline(plan, t.origin(), size);
        std::vector<Vertex> b;
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                const grid::CellCoord c{c0.x + x, c0.y + z};
                if (!plan.bounds().contains(c) || (!planned && plan.plotsIn(c).empty())) continue;
                b.clear();
                gen::addCellBuildings(b, plan, c, gen::kLodCount - 1);
                const glm::vec3 shift(glm::dvec3(grid::cellOrigin(c).x - t.origin().x, 0.0, grid::cellOrigin(c).y - t.origin().y));
                for (Vertex& v : b) v.pos += shift;
                out.insert(out.end(), b.begin(), b.end());
            }
    }
    if (t.level == 0 && !plan.metro().metros().empty()) {
        // A few low-poly crowns break up the canopy when seen from above.
        MeshBuilder crowns(out);
        for (int j = 0; j < kFarQuads; ++j)
            for (int i = 0; i < kFarQuads; ++i) {
                const Look& look = looks[std::size_t(j * (kFarQuads + 1) + i)];
                if (look.forest < 0.52f) continue;
                Rng r(rng::hash(plan.seed(), 0xFA7, t.x, t.z, i, j));
                const int count = look.forest > 0.72f ? 3 : 1;
                for (int k = 0; k < count; ++k) {
                    const double x = (i + r.uniform(0.1f, 0.9f)) * step;
                    const double z = (j + r.uniform(0.1f, 0.9f)) * step;
                    const float y = float(plan.island().ground(t.origin() + glm::dvec2(x, z)));
                    if (y < 2.5f) continue;
                    const float h = r.uniform(9.0f, 17.0f);
                    crowns.surface = {Material::Leaves, glm::vec3(0.5f, 0.69f, 0.43f) * r.uniform(0.75f, 1.15f)};
                    crowns.cone({float(x), y + h * 0.22f, float(z)}, h * 0.52f, h * 0.78f, 5, false);
                }
            }
    }
    gen::addMetroSkyline(out, plan, t.origin(), size);
    return out;
}

}  // namespace world

// A cell has at most one queued job (the requested LOD), so the cell key names it too.
using grid::key;
using world::kNone;

namespace {

glm::dvec2 cellCentre(grid::CellCoord c) {
    return grid::cellOrigin(c) + glm::dvec2(grid::kCellSize * 0.5);
}

}  // namespace

World::World(const town::RegionFrame& frame, int threads, bool far, bool profile, std::chrono::steady_clock::time_point started)
    : plan_(frame), far_(far), workers_(threads) {
    if (profile) std::printf("world plan ready in %.2f s\n",
                             std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
}

int World::residentLod(grid::CellCoord c) const {
    const auto it = cells_.find(key(c));
    return it == cells_.end() ? kNone : it->second.resident;
}

void World::request(State& s, int lod) {
    if (s.requested != kNone) workers_.cancel(key(s.cell));
    s.requested = lod;
    const grid::CellCoord c = s.cell;
    workers_.submit(key(c), cellCentre(c), [this, c, lod] {
        CellMesh m{c, lod, pack::indexedCell(gen::generateCell(plan_, c, lod)),
                    gen::plantCell(plan_, c, lod)};
        std::lock_guard lock(doneMutex_);
        done_.push_back(std::move(m));
    });
}

World::Changes World::update(glm::dvec2 camera, std::size_t uploadBudget, bool warming, double aboveGround) {
    const double height = far_ ? aboveGround : 0.0;
    const double scale = world::flightRangeScale(height);
    const bool metro = plan_.metro().tile(town::layoutAt(camera)) != nullptr;
    const bool stage = warming && far_ && metro;
    const bool coarseFirst = far_ && (metro || scale < 1.0);
    workers_.setFocus(camera);
    // Read before done_: once no job is busy, every finished job has already pushed its mesh.
    const bool workersBusy = workers_.busy() > 0;
    Changes out;

    // 1. Target LOD of every cell in range; everything else is unwanted.
    for (auto& [k, s] : cells_) s.target = kNone;
    const grid::CellCoord cc = grid::cellAt(camera.x, camera.y);
    const int reach = static_cast<int>(std::ceil(
                          (world::kLodRange.back() * scale + world::kHysteresis) / grid::kCellSize)) + 1;
    for (int z = cc.z - reach; z <= cc.z + reach; ++z)
        for (int x = cc.x - reach; x <= cc.x + reach; ++x) {
            const grid::CellCoord c{x, z};
            if (!plan_.bounds().contains(c)) continue;
            const auto it = cells_.find(key(c));
            // Hysteresis also applies to a LOD still being generated, so it is not resubmitted.
            int current = kNone;
            if (it != cells_.end())
                current = it->second.resident != kNone ? it->second.resident
                                                       : it->second.requested;
            const int target = world::chooseLod(world::cellDistance(c, camera), current, height);
            if (target == kNone) continue;
            State& s = it != cells_.end() ? it->second : cells_[key(c)];
            s.cell = c;
            s.target = target;
        }

    {
        std::lock_guard lock(doneMutex_);
        for (CellMesh& m : done_) ready_.push_back(std::move(m));
        done_.clear();
    }

    // 2. Evict unwanted cells, request missing LODs, forget requests that are no longer needed.
    for (auto it = cells_.begin(); it != cells_.end();) {
        State& s = it->second;
        if (s.target == kNone) {
            if (s.requested != kNone) workers_.cancel(key(s.cell)), s.requested = kNone;
            // Past the range, still drawn till the far ground there is in (flying fast, a hole
            // opened between them); not if the camera jumped away.
            if (s.resident != kNone && far_ && !farCovers(s.cell) &&
                world::cellDistance(s.cell, camera) < world::kFarRange[0]) {
                ++it;
                continue;
            }
            if (s.resident != kNone) out.evictions.push_back(s.cell);
            it = cells_.erase(it);
            continue;
        }
        // The loading screen conceals the first near meshes, so build their target LOD directly.
        const int next = coarseFirst && !stage && s.resident == kNone ? gen::kLodCount - 1 : s.target;
        if (s.target == s.resident && s.requested != kNone) {
            workers_.cancel(key(s.cell));  // a running job's result is dropped
            s.requested = kNone;
        } else if ((!stage || s.target == 0) && s.target != s.resident && next != s.requested) {
            request(s, next);
        }
        ++it;
    }

    // 3. Drop meshes nobody wants any more, then upload the nearest within budget.
    std::erase_if(ready_, [this](const CellMesh& m) {
        const auto it = cells_.find(key(m.cell));
        return it == cells_.end() || it->second.requested != m.lod || it->second.resident == m.lod;
    });
    std::sort(ready_.begin(), ready_.end(), [&](const CellMesh& a, const CellMesh& b) {
        return world::cellDistance(a.cell, camera) < world::cellDistance(b.cell, camera);
    });
    std::size_t bytes = 0, n = 0;
    for (; n < ready_.size(); ++n) {
        CellMesh& m = ready_[n];
        State& s = cells_.at(key(m.cell));
        if (s.requested != m.lod) continue;  // duplicate completion after a cancelled request
        const std::size_t b = m.bytes();
        if (n > 0 && bytes + b > uploadBudget) break;
        bytes += b;
        m.replacesFar = !stage && s.resident == kNone && farCovers(m.cell);
        s.resident = m.lod;
        s.requested = kNone;
        s.bytes = b;
        out.uploads.push_back(std::move(m));
    }
    ready_.erase(ready_.begin(), ready_.begin() + std::ptrdiff_t(n));

    // 4. Stats and the idle flag.
    stats_ = {};
    bool settled = !workersBusy && ready_.empty();
    bool farReady = true;
    updateFar(camera, out, farReady, coarseFirst, height, stage);
    farReady_ = farReady;
    settled = settled && farReady;
    startupReady_ = farReady;
    for (const auto& [k, s] : cells_) {
        if (s.resident != kNone) {
            ++stats_.resident[std::size_t(s.resident)];
            stats_.bytes += s.bytes;
        }
        if (s.requested != kNone) ++stats_.pending;
        settled = settled && s.resident == s.target && s.requested == kNone;
        if (s.target == 0) startupReady_ = startupReady_ && s.resident == s.target;
    }
    idle_ = settled;
    if (!stage) startupReady_ = idle_;
    return out;
}

bool World::farCovers(grid::CellCoord c) const {
    const glm::dvec2 o = grid::cellOrigin(c);
    for (int level = 0; level < int(world::kFarTile.size()); ++level) {
        const double size = world::kFarTile[std::size_t(level)];
        const world::FarTile t{level, int(std::floor(o.x / size)), int(std::floor(o.y / size))};
        const auto it = farTiles_.find(t.key());
        if (it != farTiles_.end() && it->second.resident) return true;
    }
    return false;
}

// An unwanted far tile stays drawn while what replaces it is not in yet: a cell in it that is
// wanted (the cells came nearer) or a far tile over it (small for big, or back).
bool World::farNeeded(const world::FarTile& t) const {
    const double size = world::kFarTile[std::size_t(t.level)];
    const int n = int(size / grid::kCellSize);
    const glm::ivec2 c0 = glm::ivec2(glm::floor(t.origin() / grid::kCellSize));
    if (t.level < 2)
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                const auto it = cells_.find(key({c0.x + x, c0.y + z}));
                if (it != cells_.end() && it->second.target != kNone && it->second.resident == kNone) return true;
            }
    for (const auto& [k, o] : farTiles_) {
        if (o.tile.level < 0 || o.resident) continue;  // unwanted, or in
        const double os = world::kFarTile[std::size_t(o.tile.level)];
        const glm::dvec2 a = o.tile.origin(), b = t.origin();
        if (a.x < b.x + size && b.x < a.x + os && a.y < b.y + size && b.y < a.y + os) return true;
    }
    return false;
}

void World::updateFar(glm::dvec2 camera, Changes& out, bool& settled, bool fillNear, double height, bool stage) {
    for (auto& [k, s] : farTiles_) s.tile.level = -1 - s.tile.level;  // marked unwanted (level < 0)
    for (const world::FarTile& t : far_ ? world::farTiles(camera, plan_.bounds(), fillNear, height, stage ? 5000.0 : world::kFarRange[0]) : std::vector<world::FarTile>{}) {
        FarState& s = farTiles_[t.key()];
        s.tile = t;
    }
    {
        std::lock_guard lock(doneMutex_);
        for (FarMesh& m : farDone_) {
            const auto it = farTiles_.find(m.tile.key());
            if (it == farTiles_.end() || it->second.tile.level < 0) continue;
            it->second.resident = true, it->second.requested = false;
            out.farUploads.push_back(std::move(m));
        }
        farDone_.clear();
    }
    for (auto it = farTiles_.begin(); it != farTiles_.end();) {
        FarState& s = it->second;
        if (s.tile.level < 0) {
            if (s.requested) workers_.cancel(it->first), s.requested = false;
            s.tile.level = -1 - s.tile.level;
            if (s.resident && world::tileDistance(s.tile, camera) < world::kFarRange.back() && farNeeded(s.tile)) {
                s.tile.level = -1 - s.tile.level;  // still unwanted: marked till the loop ends
                ++it;
                continue;
            }
            if (s.resident) out.farEvictions.push_back(s.tile);
            it = farTiles_.erase(it);
            continue;
        }
        if (!s.resident && !s.requested) {
            s.requested = true;
            const world::FarTile t = s.tile;
            const double half = world::kFarTile[std::size_t(t.level)] * 0.5;
            workers_.submit(t.key(), t.origin() + glm::dvec2(half), [this, t] {
                FarMesh m{t, pack::indexed(world::farTerrain(plan_, t))};
                std::lock_guard lock(doneMutex_);
                farDone_.push_back(std::move(m));
            });
        }
        stats_.far += s.resident;
        settled = settled && s.resident;
        ++it;
    }
    for (auto& [k, s] : farTiles_)  // the unwanted ones kept: unmarked for the next frame
        if (s.tile.level < 0) s.tile.level = -1 - s.tile.level, settled = false;
}
