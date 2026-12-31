#include "world.hpp"
#include "flight_horizon.hpp"

#include <algorithm>
#include <cmath>

namespace world {

double cellDistance(grid::CellCoord c, glm::dvec2 p) {
    const glm::dvec2 mn = grid::cellOrigin(c), mx = mn + glm::dvec2(grid::kCellSize);
    return glm::length(p - glm::clamp(p, mn, mx));
}

                                                                                
                                                                                   
static double flightRangeScale(double aboveGround) {
    return 1.0 - 0.68 * glm::smoothstep(175.0, 550.0, aboveGround);
}


static double cellRange(int lod, double scale, double drawDistanceScale) {
    const double range = kLodRange[lod] * scale;
    return lod == gen::kLodCount - 1 ? std::max(range, gen::kTreeCanopyEnd * drawDistanceScale) : range;
}

int chooseLod(double d, int current, double aboveGround, double terrainError, double drawDistanceScale) {
    if (aboveGround > 175.0) d = std::hypot(d, aboveGround - 175.0);
    const double scale = flightRangeScale(aboveGround) * drawDistanceScale;
    int lod = 0;
    while (lod < gen::kLodCount && d > cellRange(lod, scale, drawDistanceScale)) ++lod;
    if (lod > 0 && lod < gen::kLodCount) {
        const double pixels = terrainError * 935.0 / std::max(1.0, d);
        const bool retaining = current != kNone && current < lod;
                                                                         
                                                                            
        const double extent = (retaining ? 1.31 : 1.23) * kLodRange[lod - 1] * scale;
        if (d < extent && pixels > (retaining ? 0.9 : 1.4)) --lod;
    }
    if (lod == gen::kLodCount) lod = kNone;
    const bool coarser = current != kNone && (lod == kNone || lod > current);
    if (coarser && d <= cellRange(current, scale, drawDistanceScale) + kHysteresis) return current;
    return lod;
}

double tileDistance(const FarTile& t, glm::dvec2 p) {
    const glm::dvec2 mn = t.origin(), mx = mn + glm::dvec2(kFarTile[std::size_t(t.level)]);
    return glm::length(p - glm::clamp(p, mn, mx));
}

std::vector<FarTile> farTiles(glm::dvec2 camera, grid::Bounds bounds, bool fillNear, double aboveGround,
                              double detailRange, bool overview, double drawDistanceScale) {
    std::vector<FarTile> out;
    const glm::dvec2 half = bounds.half();
    const auto inWorld = [half](const FarTile& t) {
        const glm::dvec2 mn = t.origin(), mx = mn + glm::dvec2(kFarTile[std::size_t(t.level)]);
        return mx.x > -half.x && mx.y > -half.y && mn.x < half.x && mn.y < half.y;
    };
    const auto covered = [&](const FarTile& t) {                                           
        const glm::dvec2 mn = t.origin(), mx = mn + glm::dvec2(kFarTile[std::size_t(t.level)]);
        const glm::dvec2 far = glm::max(glm::abs(camera - mn), glm::abs(camera - mx));
        return glm::length(far) < kLodRange.back() * drawDistanceScale - grid::kCellSize;
    };
    static_assert(kFarRange[1]==kLowHorizon);
    const double skyRange=flightHorizon(aboveGround);
    const double range = std::clamp(aboveGround * 12.0, skyRange, kFarRange.back());
    const int outer = range <= kFarRange[1] && !overview ? 1 : range <= kFarRange[2] ? 2 : 3;
    const int inner = aboveGround > 30000.0 ? 2 : aboveGround > 6000.0 ? 1 : 0;
    const auto visit = [&](const auto& self, FarTile tile) -> void {
        const double d = tileDistance(tile, camera);
        if (!inWorld(tile) || d > range) return;
        const double split = tile.level <= 1 ? detailRange : kFarRange[std::size_t(tile.level - 1)];
        if (!overview && tile.level > inner && d < split) {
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
    if (overview) {
        const double localSize = kFarTile[0];
        const glm::ivec2 lo(glm::floor((camera - detailRange) / localSize));
        const glm::ivec2 hi(glm::floor((camera + detailRange) / localSize));
        for (int z = lo.y; z <= hi.y; ++z)
            for (int x = lo.x; x <= hi.x; ++x) {
                const FarTile t{0, x, z};
                if (inWorld(t) && tileDistance(t, camera) <= detailRange) out.push_back(t);
            }
    }
    return out;
}

}                    

                                                                                       
using grid::key;
using world::kNone;

namespace {

glm::dvec2 cellCentre(grid::CellCoord c) {
    return grid::cellOrigin(c) + glm::dvec2(grid::kCellSize * 0.5);
}

}              

World::World(std::shared_ptr<const WorldContent> source, int threads, bool far)
    : source_(std::move(source)), far_(far), workers_(threads) {}

int World::residentLod(grid::CellCoord c) const {
    const auto it = cells_.find(key(c));
    return it == cells_.end() ? kNone : it->second.resident;
}

void World::request(State& s, int lod) {
    if (s.requested != kNone) workers_.cancel(key(s.cell));
    s.requested = lod;
    const grid::CellCoord c = s.cell;
    const auto state = damage(c);
    const bool replay = s.replaySwap || (s.resident == kNone && damage_.overridden(key(c)));
    if (s.planting && (s.planting->lod!=lod || !state)) s.planting.reset();
    if (s.dirty || state || replay) {
        if (const auto* cached = damage_.cached(key(c), lod, state)) {
            ready_.push_back(*cached);
            ready_.back().replaySwap = replay;
            return;
        }
    }
    // Bound retention to the small inner rings and only cells with damage.
    if (state && lod<2 && !s.planting) s.planting=std::make_shared<CellPlanting>(lod);
    workers_.submit(key(c), cellCentre(c), [this, c, lod, state, replay, planting=s.planting] {
        CellMesh m = state ? rebuild(c,lod,state,planting.get()) : source_->makeCell(c, lod);
        m.replaySwap = replay;
        std::lock_guard lock(doneMutex_);
        done_.push_back(std::move(m));
    });
}

World::Changes World::update(glm::dvec2 camera, std::size_t uploadBudget, bool warming, double aboveGround,
                             const CellCoverage& covered, double drawDistanceScale) {
    const double height = far_ ? aboveGround : 0.0;
    const double scale = world::flightRangeScale(height) * drawDistanceScale;
    const bool metro = source_->urban(camera);
    const bool stage = warming && far_;
    const auto motion = previousCamera_ ? camera - *previousCamera_ : glm::dvec2(0.0);
    const double moved = glm::length(motion);
    const bool fastTravel = moved >= grid::kCellSize * 0.25;
    const auto lookAhead = moved > 1.5 ? motion * std::min(9.0, 384.0 / moved) : glm::dvec2(0.0);
    previousCamera_ = camera;
    const bool coarseFirst = far_ && (stage || fastTravel || metro || scale < 1.0);
    const auto neededAtStartup = [&](const State& s) {
        return s.target == 0 && s.cell == grid::cellAt(camera.x, camera.y);
    };
    workers_.setFocus(camera, stage ? glm::dvec2(0.0) : lookAhead);
    const auto priority = [&](grid::CellCoord cell) {
        const double current = world::cellDistance(cell, camera);
        if (stage) return current;
        return std::min(current, 1.10 * world::cellDistance(cell, camera + lookAhead));
    };
                                                                                              
    const bool workersBusy = workers_.busy() > 0;
    Changes out;

                                                                         
    for (auto& [k, s] : cells_) s.target = kNone;
    const grid::CellCoord cc = grid::cellAt(camera.x, camera.y);
    const int reach = static_cast<int>(std::ceil(
                          (world::cellRange(gen::kLodCount - 1, scale, drawDistanceScale) + world::kHysteresis) / grid::kCellSize)) + 1;
    for (int z = cc.z - reach; z <= cc.z + reach; ++z)
        for (int x = cc.x - reach; x <= cc.x + reach; ++x) {
            const grid::CellCoord c{x, z};
            if (!source_->bounds().contains(c)) continue;
            const auto it = cells_.find(key(c));
                                                                                                
            int current = kNone;
            if (it != cells_.end())
                current = it->second.resident != kNone ? it->second.resident
                                                       : it->second.requested;
            const float terrainError = it == cells_.end() ? 0.0f : it->second.terrainError;
            const int target = world::chooseLod(world::cellDistance(c, camera), current, height, terrainError, drawDistanceScale);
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

                                                                                                
    std::vector<std::pair<double, State*>> outer;
    int outerPending = 0;
    for (auto it = cells_.begin(); it != cells_.end();) {
        State& s = it->second;
        if (s.target == kNone) {
            if (s.requested != kNone) workers_.cancel(key(s.cell)), s.requested = kNone;
                                                                                               
                                                                   
            if (s.resident != kNone && far_ && !farCovers(s.cell) &&
                world::cellDistance(s.cell, camera) < world::kFarRange[0]) {
                ++it;
                continue;
            }
            if (s.resident != kNone) out.evictions.push_back(s.cell);
            it = cells_.erase(it);
            continue;
        }
                                                                                                 
        const int next = s.target;
        if (!s.dirty && s.target == s.resident && s.requested != kNone) {
            workers_.cancel(key(s.cell));                                      
            s.requested = kNone;
        } else if ((!stage || neededAtStartup(s)) && (s.dirty || s.target != s.resident) && next != s.requested) {
            if (coarseFirst && next == 2 && !s.dirty)
                outer.emplace_back(priority(s.cell), &s);
            else request(s, next);
        }
        outerPending += s.target == 2 && s.requested == 2;
        ++it;
    }
                                                                                       
    const auto count = std::min(outer.size(), std::size_t(std::max(0, 48 - outerPending)));
    if (count > 0) {
        std::partial_sort(outer.begin(), outer.begin() + std::ptrdiff_t(count), outer.end(), [](const auto& a, const auto& b) {
            return a.first == b.first ? key(a.second->cell) < key(b.second->cell) : a.first < b.first;
        });
        for (std::size_t i = 0; i < count; ++i) request(*outer[i].second, 2);
    }

                                                                                   
    std::erase_if(ready_, [this](const CellMesh& m) {
        const auto it = cells_.find(key(m.cell));
        return it == cells_.end() || it->second.requested != m.lod || damage(m.cell)!=m.damage ||
               (!it->second.dirty && it->second.resident == m.lod);
    });
    std::sort(ready_.begin(), ready_.end(), [&](const CellMesh& a, const CellMesh& b) {
        if (a.replaySwap != b.replaySwap) return a.replaySwap;
        const auto before = priority(a.cell), after = priority(b.cell);
        return before == after ? key(a.cell) < key(b.cell) : before < after;
    });
    std::size_t bytes = 0, n = 0;
    for (; uploadBudget != 0 && n < ready_.size(); ++n) {
        CellMesh& m = ready_[n];
        State& s = cells_.at(key(m.cell));
        if (s.requested != m.lod) continue;                                                   
        const std::size_t b = m.bytes();
        if (n > 0 && bytes + b > uploadBudget) break;
        bytes += b;
        m.replacesFar = !stage && s.resident == kNone && farCovers(m.cell);
        if (s.dirty || m.damage) damage_.remember(key(m.cell), m.lod, m.damage, m);
        s.version = m.damage;
        s.dirty = s.replaySwap = false;
        s.resident = m.lod;
        s.requested = kNone;
        s.bytes = b;
        s.terrainError = m.terrainError;
        out.uploads.push_back(std::move(m));
    }
    ready_.erase(ready_.begin(), ready_.begin() + std::ptrdiff_t(n));

                                  
    stats_ = {};
    bool settled = !workersBusy && ready_.empty();
    bool farReady = true;
    stats_.uploaded = bytes;
    updateFar(camera, out, farReady, coarseFirst, height, stage, uploadBudget / 2, covered, drawDistanceScale);
    farReady_ = farReady;
    settled = settled && farReady;
    startupReady_ = farCovers(cc);
    for (const auto& [k, s] : cells_) {
        if (s.resident != kNone) {
            ++stats_.resident[std::size_t(s.resident)];
            stats_.bytes += s.bytes;
        }
        if (s.requested != kNone) ++stats_.pending;
        settled = settled && !s.dirty && s.resident == s.target && s.requested == kNone;
        if (stage && neededAtStartup(s)) startupReady_ = startupReady_ && !s.dirty && s.resident == s.target;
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

                                                                                              
                                                                                 
bool World::farNeeded(const world::FarTile& t, const CellCoverage& covered) const {
    const double size = world::kFarTile[std::size_t(t.level)];
    const int n = int(size / grid::kCellSize);
    const glm::ivec2 c0 = glm::ivec2(glm::floor(t.origin() / grid::kCellSize));
    if (t.level < 2)
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                const grid::CellCoord cell{c0.x + x, c0.y + z};
                const auto it = cells_.find(key(cell));
                if (it != cells_.end() && it->second.target != kNone &&
                    (covered ? !covered(cell) : it->second.resident == kNone)) return true;
            }
    for (const auto& [k, o] : farTiles_) {
        if (o.tile.level < 0 || o.resident) continue;                    
        const double os = world::kFarTile[std::size_t(o.tile.level)];
        const glm::dvec2 a = o.tile.origin(), b = t.origin();
        if (a.x < b.x + size && b.x < a.x + os && a.y < b.y + size && b.y < a.y + os) return true;
    }
    return false;
}

void World::updateFar(glm::dvec2 camera, Changes& out, bool& settled, bool fillNear, double height, bool stage,
                      std::size_t budget, const CellCoverage& covered, double drawDistanceScale) {
    for (auto& [k, s] : farTiles_) s.tile.level = -1 - s.tile.level;                                
    constexpr double kStartupDetail = 1500.0;
    for (const world::FarTile& t : far_ ? world::farTiles(camera, source_->bounds(), fillNear, height,
            stage ? kStartupDetail : world::kFarRange[0] * drawDistanceScale, stage, drawDistanceScale) : std::vector<world::FarTile>{}) {
        FarState& s = farTiles_[t.key()];
        s.tile = t;
    }
    {
        std::lock_guard lock(doneMutex_);
        std::size_t bytes = 0;
        std::erase_if(farDone_, [&](FarMesh& m) {
            const auto it = farTiles_.find(m.tile.key());
            if (it == farTiles_.end() || it->second.tile.level < 0 ||
                (it->second.resident && !it->second.dirty) || m.ruins!=ruinsFor(m.tile)) return true;
            const std::size_t size = m.mesh.bytes();
            if (budget == 0 || (bytes > 0 && bytes + size > budget)) return false;
            bytes += size;
            m.changed = it->second.dirty || skyline_.overridden(m.tile.key());
            if (m.changed || m.ruins) skyline_.remember(m.tile.key(), m.tile.level, m.ruins, m);
            it->second.version = m.ruins;
            it->second.resident = true, it->second.requested = false;
            it->second.bytes = size;
            it->second.dirty = false;
            out.farUploads.push_back(std::move(m));
            return true;
        });
        stats_.uploaded += bytes;
    }
    for (auto it = farTiles_.begin(); it != farTiles_.end();) {
        FarState& s = it->second;
        if (s.tile.level < 0) {
            if (s.requested) workers_.cancel(it->first), s.requested = false;
            s.tile.level = -1 - s.tile.level;
            if (s.resident && world::tileDistance(s.tile, camera) < world::kFarRange.back() && farNeeded(s.tile, covered)) {
                s.tile.level = -1 - s.tile.level;                                              
                ++it;
                continue;
            }
            if (s.resident) out.farEvictions.push_back(s.tile);
            it = farTiles_.erase(it);
            continue;
        }
        if ((!s.resident || s.dirty) && !s.requested) {
            s.requested = true;
            const world::FarTile t = s.tile;
            const double half = world::kFarTile[std::size_t(t.level)] * 0.5;
            workers_.submit(t.key(), t.origin() + glm::dvec2(half), [this, t, ruins=ruinsFor(t)] {
                FarMesh m = ruins ? FarMesh{t,pack::indexedCell(world::farTerrain(source_->plan(),t,ruins.get())),ruins}
                                  : source_->makeFar(t);
                std::lock_guard lock(doneMutex_);
                farDone_.push_back(std::move(m));
            });
        }
        settled = settled && s.resident && !s.dirty;
        ++it;
    }
    for (auto& [k, s] : farTiles_) {
        stats_.far += s.resident;
        stats_.farBytes += s.bytes;
    }
    for (auto& [k, s] : farTiles_)                                                        
        if (s.tile.level < 0) {
            s.tile.level = -1 - s.tile.level;
                                                                                 
                                                                               
            if (!stage) settled = false;
        }
}
