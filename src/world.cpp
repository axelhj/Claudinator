#include "world.hpp"

#include "gen/vegetation.hpp"

#include <algorithm>
#include <cmath>

namespace world {

double cellDistance(grid::CellCoord c, glm::dvec2 p) {
    const glm::dvec2 mn = grid::cellOrigin(c), mx = mn + glm::dvec2(grid::kCellSize);
    return glm::length(p - glm::clamp(p, mn, mx));
}

int chooseLod(double d, int current) {
    int lod = 0;
    while (lod < gen::kLodCount && d > kLodRange[lod]) ++lod;
    if (lod == gen::kLodCount) lod = kNone;
    const bool coarser = current != kNone && (lod == kNone || lod > current);
    if (coarser && d <= kLodRange[current] + kHysteresis) return current;
    return lod;
}

}  // namespace world

using world::kNone;

namespace {

std::uint64_t key(grid::CellCoord c, int lod = 0) {
    return std::uint64_t(std::uint16_t(c.x)) << 32 | std::uint64_t(std::uint16_t(c.z)) << 16 |
           std::uint64_t(lod);
}

glm::dvec2 cellCentre(grid::CellCoord c) {
    return grid::cellOrigin(c) + glm::dvec2(grid::kCellSize * 0.5);
}

}  // namespace

int World::residentLod(grid::CellCoord c) const {
    const auto it = cells_.find(key(c));
    return it == cells_.end() ? kNone : it->second.resident;
}

void World::request(State& s) {
    if (s.requested != kNone) workers_.cancel(key(s.cell, s.requested));
    s.requested = s.target;
    const grid::CellCoord c = s.cell;
    const int lod = s.target;
    workers_.submit(key(c, lod), cellCentre(c), [this, c, lod] {
        CellMesh m{c, lod, pack::vertices(gen::generateCell(plan_, c, lod)),
                    gen::plantCell(plan_, c, lod)};
        std::lock_guard lock(doneMutex_);
        done_.push_back(std::move(m));
    });
}

World::Changes World::update(glm::dvec2 camera, std::size_t uploadBudget) {
    workers_.setFocus(camera);
    // Read before done_: once no job is busy, every finished job has already pushed its mesh.
    const bool workersBusy = workers_.busy() > 0;
    Changes out;

    // 1. Target LOD of every cell in range; everything else is unwanted.
    for (auto& [k, s] : cells_) s.target = kNone;
    const grid::CellCoord cc = grid::cellAt(camera.x, camera.y);
    const int reach = static_cast<int>(std::ceil(
                          (world::kLodRange.back() + world::kHysteresis) / grid::kCellSize)) + 1;
    for (int z = cc.z - reach; z <= cc.z + reach; ++z)
        for (int x = cc.x - reach; x <= cc.x + reach; ++x) {
            const grid::CellCoord c{x, z};
            if (!grid::inWorld(c)) continue;
            const auto it = cells_.find(key(c));
            // Hysteresis also applies to a LOD still being generated, so it is not resubmitted.
            int current = kNone;
            if (it != cells_.end())
                current = it->second.resident != kNone ? it->second.resident
                                                       : it->second.requested;
            const int target = world::chooseLod(world::cellDistance(c, camera), current);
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
            if (s.requested != kNone) workers_.cancel(key(s.cell, s.requested));
            if (s.resident != kNone) out.evictions.push_back(s.cell);
            it = cells_.erase(it);
            continue;
        }
        if (s.target == s.resident && s.requested != kNone) {
            workers_.cancel(key(s.cell, s.requested));  // a running job's result is dropped
            s.requested = kNone;
        } else if (s.target != s.resident && s.target != s.requested) {
            request(s);
        }
        ++it;
    }

    // 3. Drop meshes nobody wants any more, then upload the nearest within budget.
    std::erase_if(ready_, [this](const CellMesh& m) {
        const auto it = cells_.find(key(m.cell));
        return it == cells_.end() || it->second.target != m.lod || it->second.resident == m.lod;
    });
    std::sort(ready_.begin(), ready_.end(), [&](const CellMesh& a, const CellMesh& b) {
        return world::cellDistance(a.cell, camera) < world::cellDistance(b.cell, camera);
    });
    std::size_t bytes = 0, n = 0;
    for (; n < ready_.size(); ++n) {
        const std::size_t b = ready_[n].bytes();
        if (n > 0 && bytes + b > uploadBudget) break;
        bytes += b;
        State& s = cells_.at(key(ready_[n].cell));
        s.resident = ready_[n].lod;
        s.requested = kNone;
        s.bytes = b;
    }
    out.uploads.assign(std::make_move_iterator(ready_.begin()),
                       std::make_move_iterator(ready_.begin() + std::ptrdiff_t(n)));
    ready_.erase(ready_.begin(), ready_.begin() + std::ptrdiff_t(n));

    // 4. Stats and the idle flag.
    stats_ = {};
    bool settled = !workersBusy && ready_.empty();
    for (const auto& [k, s] : cells_) {
        if (s.resident != kNone) {
            ++stats_.resident[std::size_t(s.resident)];
            stats_.bytes += s.bytes;
        }
        if (s.requested != kNone) ++stats_.pending;
        settled = settled && s.resident == s.target && s.requested == kNone;
    }
    idle_ = settled;
    return out;
}
