// Cell residency (pure, no GL). Each frame World picks a LOD for every cell around the camera
// from distance rings with hysteresis, generates missing meshes on worker threads (nearest
// first), and hands finished meshes to the renderer within an upload budget. Cells past the
// last ring are evicted once the far ground there is in. A cell keeps drawing its old LOD
// until the new one is uploaded; a far tile stays till the cells or tiles replacing it are in.
// Past the cells lies the far ground: coast, roads, forest and skyline in far tiles (kFarTile, kFarQuads a side),
// small ones out to kFarRange[0], big ones (16 small ones each) out to kFarRange[1], made on
// the same workers (last, being furthest) and handed over whole.
#pragma once

#include "gen/cell.hpp"
#include "gen/far_terrain.hpp"
#include "gen/plants.hpp"
#include "grid.hpp"
#include "terrain.hpp"
#include "vertex_pack.hpp"
#include "workers.hpp"

#include <glm/glm.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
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
int chooseLod(double d, int current, double aboveGround = 0.0, double terrainError = 0.0);

double tileDistance(const FarTile& t, glm::dvec2 p);
// The far tiles round the camera, covering each spot once: every big tile in range, or, where
// it comes within kFarRange[0], its 16 small ones instead; inside the world, and not those
// the cells cover all of (within kLodRange.back()).
std::vector<FarTile> farTiles(glm::dvec2 camera, grid::Bounds bounds = {}, bool fillNear = false, double aboveGround = 0.0,
                              double detailRange = kFarRange[0], bool overview = false);
}  // namespace world

struct FarMesh {
    world::FarTile tile;
    pack::Mesh mesh;  // relative to tile.origin()
};

struct CellMesh {
    grid::CellCoord cell;
    int lod;
    pack::Mesh mesh;               // cell-local, see gen::generateCell
    gen::Instances plants;         // see gen::plantCell
    bool replacesFar = false;
    float terrainError = 0.0f;
    std::size_t bytes() const { return mesh.bytes() + plants.bytes(); }
};

// Jobs request immutable content from a source. The scheduler owns only the
// requests, priorities and residency of the returned meshes.
class WorldContent {
public:
    virtual ~WorldContent() = default;
    virtual const town::Plan& plan() const = 0;
    virtual grid::Bounds bounds() const = 0;
    virtual bool urban(glm::dvec2 at) const = 0;
    virtual CellMesh makeCell(grid::CellCoord cell, int lod) const = 0;
    virtual FarMesh makeFar(const world::FarTile& tile) const = 0;
};

class World {
public:
    struct Changes {
        std::vector<CellMesh> uploads;            // replace the cell's mesh with this one
        std::vector<grid::CellCoord> evictions;  // free the cell's mesh
        std::vector<FarMesh> farUploads;
        std::vector<world::FarTile> farEvictions;
    };
    struct Stats {
        std::array<int, gen::kLodCount> resident{};
        int pending = 0;            // generating or waiting for upload budget
        std::size_t bytes = 0;      // vertex + instance bytes resident
        std::size_t uploaded = 0;   // cell and far mesh bytes handed to the renderer this frame
        int far = 0;                // far tiles resident, including fallback
        std::size_t farBytes = 0;
    };

    // far: also the far ground (tests of the cells alone leave it out).
    World(std::uint64_t seed, int threads, bool far = true);
    World(std::shared_ptr<const WorldContent> source, int threads, bool far = true);

    World(const town::RegionFrame& frame, int threads, bool far = true, bool profile = false,
          std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now());

    World(const town::RegionFrame& frame, int threads, town::Showcase showcase);

    // Camera = region-local xz. The renderer reports where cell coverage is already complete.
    // Without a callback, uploads are assumed to provide coverage immediately.
    using CellCoverage = std::function<bool(grid::CellCoord)>;
    Changes update(glm::dvec2 camera, std::size_t uploadBudget, bool warming = false, double aboveGround = 0.0,
                   const CellCoverage& covered = {});
    bool farReady() const { return farReady_; }
    bool startupReady() const { return startupReady_; }
    // True once every wanted cell is resident at its target LOD and nothing is in flight.
    bool idle() const { return idle_; }
    int residentLod(grid::CellCoord c) const;
    const Stats& stats() const { return stats_; }
    const town::Plan& plan() const { return source_->plan(); }
    const terrain::Island& island() const { return plan().island(); }

private:
    struct State {
        grid::CellCoord cell;
        int resident = world::kNone, target = world::kNone, requested = world::kNone;
        std::size_t bytes = 0;
        float terrainError = 0.0f;
    };
    void request(State& s, int lod);
    void updateFar(glm::dvec2 camera, Changes& out, bool& settled, bool fillNear, double aboveGround, bool stage,
                   std::size_t budget, const CellCoverage& covered);
    bool farCovers(grid::CellCoord c) const;
    bool farNeeded(const world::FarTile& t, const CellCoverage& covered) const;
    struct FarState {
        world::FarTile tile;
        bool resident = false, requested = false;
        std::size_t bytes = 0;
    };

    const std::shared_ptr<const WorldContent> source_;
    std::unordered_map<std::uint64_t, State> cells_;
    std::mutex doneMutex_;
    std::vector<CellMesh> done_;   // written by workers under doneMutex_
    std::vector<CellMesh> ready_;  // generated, waiting for upload budget
    bool far_;
    std::unordered_map<std::uint64_t, FarState> farTiles_;
    std::vector<FarMesh> farDone_;  // written by workers under doneMutex_
    std::optional<glm::dvec2> previousCamera_;
    bool idle_ = false, startupReady_ = false, farReady_ = false;
    Stats stats_;
    Workers workers_;  // last: its threads stop before the members they write are freed
};
