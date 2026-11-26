// Cell residency (pure, no GL). Each frame World picks a LOD for every cell around the camera
// from distance rings with hysteresis, generates missing meshes on worker threads (nearest
// first), and hands finished meshes to the renderer within an upload budget. Cells past the
// last ring are evicted. A cell keeps drawing its old LOD until the new one is uploaded.
#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "grid.hpp"
#include "terrain.hpp"
#include "vertex_pack.hpp"
#include "workers.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace world {

inline constexpr int kNone = -1;  // no LOD: not resident / not wanted
// Outer distance of each LOD ring, from the camera to the nearest point of the cell (m).
// A built-up LOD0 cell is 30-50 MB (LOD1 2-4, LOD2 < 1), so LOD0 covers about 3×3 cells.
inline constexpr std::array<double, gen::kLodCount> kLodRange{250.0, 1000.0, 5000.0};
inline constexpr double kHysteresis = 64.0;  // m past a ring before a cell coarsens

double cellDistance(grid::CellCoord c, glm::dvec2 p);
// The LOD a cell at distance d should have, given the one it has now (or kNone). Refining
// happens at the ring; coarsening (and eviction) only kHysteresis past it, so a camera on a
// boundary does not make cells flip every frame.
int chooseLod(double d, int current);

}  // namespace world

struct CellMesh {
    grid::CellCoord cell;
    int lod;
    std::vector<PackedVertex> vertices;  // cell-local, see gen::generateCell
    gen::Instances plants;         // see gen::plantCell
    std::size_t bytes() const { return vertices.size() * sizeof(PackedVertex) + plants.bytes(); }
};

class World {
public:
    struct Changes {
        std::vector<CellMesh> uploads;            // replace the cell's mesh with this one
        std::vector<grid::CellCoord> evictions;  // free the cell's mesh
    };
    struct Stats {
        std::array<int, gen::kLodCount> resident{};
        int pending = 0;            // generating or waiting for upload budget
        std::size_t bytes = 0;      // vertex + instance bytes resident
    };

    World(std::uint64_t seed, int threads) : plan_(seed), workers_(threads) {}

    // camera = world xz. At least one mesh is uploaded per call even if it exceeds the budget.
    Changes update(glm::dvec2 camera, std::size_t uploadBudget);
    // True once every wanted cell is resident at its target LOD and nothing is in flight.
    bool idle() const { return idle_; }
    int residentLod(grid::CellCoord c) const;
    const Stats& stats() const { return stats_; }
    const town::Plan& plan() const { return plan_; }
    const terrain::Island& island() const { return plan_.island(); }

private:
    struct State {
        grid::CellCoord cell;
        int resident = world::kNone, target = world::kNone, requested = world::kNone;
        std::size_t bytes = 0;
    };
    void request(State& s);

    const town::Plan plan_;  // read by the workers
    std::unordered_map<std::uint64_t, State> cells_;
    std::mutex doneMutex_;
    std::vector<CellMesh> done_;   // written by workers under doneMutex_
    std::vector<CellMesh> ready_;  // generated, waiting for upload budget
    bool idle_ = false;
    Stats stats_;
    Workers workers_;  // last: its threads stop before the members they write are freed
};
