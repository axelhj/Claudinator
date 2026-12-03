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
#include "gen/plants.hpp"
#include "grid.hpp"
#include "terrain.hpp"
#include "vertex_pack.hpp"
#include "workers.hpp"

#include <glm/glm.hpp>

#include <array>
#include <chrono>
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
int chooseLod(double d, int current, double aboveGround = 0.0);

inline constexpr std::array<double, 4> kFarTile{2048.0, 8192.0, 32768.0, 131072.0};  // m a side: small, big
inline constexpr std::array<double, 4> kFarRange{20000.0, 60000.0, 230000.0, 1000000.0};
inline constexpr int kFarQuads = 32;
struct FarTile {
    int level = 0, x = 0, z = 0;  // tile (x, z) covers [x, x + 1) * kFarTile[level]
    glm::dvec2 origin() const { return glm::dvec2(x, z) * kFarTile[std::size_t(level)]; }
    std::uint64_t key() const { return grid::pack(x + (level + 1) * (1 << 20), z); }  // apart from cells'
    friend bool operator==(const FarTile&, const FarTile&) = default;
};
double tileDistance(const FarTile& t, glm::dvec2 p);
// The far tiles round the camera, covering each spot once: every big tile in range, or, where
// it comes within kFarRange[0], its 16 small ones instead; inside the world, and not those
// the cells cover all of (within kLodRange.back()).
std::vector<FarTile> farTiles(glm::dvec2 camera, grid::Bounds bounds = {}, bool fillNear = false, double aboveGround = 0.0,
                              double detailRange = kFarRange[0]);
// A far tile's terrain and coarse landmarks, standing in for what the cells would
// draw: tinted by the crop of each farm field, and where forest grows darker and raised by
// its canopy (gen::kCanopyHeight).
std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t);
// The far ground's tint at p: 1 on grass, crop over grass albedo, forest green; and the
// forest's density there.
glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest);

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
    std::size_t bytes() const { return mesh.bytes() + plants.bytes(); }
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
        int far = 0;                // far tiles resident
    };

    // far: also the far ground (tests of the cells alone leave it out).
    World(std::uint64_t seed, int threads, bool far = true) : plan_(seed), far_(far), workers_(threads) {}

    World(const town::RegionFrame& frame, int threads, bool far = true, bool profile = false,
          std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now());

    // camera = region-local xz. At least one mesh is uploaded per call even if it exceeds the budget.
    Changes update(glm::dvec2 camera, std::size_t uploadBudget, bool warming = false, double aboveGround = 0.0);
    bool farReady() const { return farReady_; }
    bool startupReady() const { return startupReady_; }
    // True once every wanted cell is resident at its target LOD and nothing is in flight.
    bool idle() const { return idle_; }
    int residentLod(grid::CellCoord c) const;
    int targetLod(grid::CellCoord c) const;
    const Stats& stats() const { return stats_; }
    const town::Plan& plan() const { return plan_; }
    const terrain::Island& island() const { return plan_.island(); }

private:
    struct State {
        grid::CellCoord cell;
        int resident = world::kNone, target = world::kNone, requested = world::kNone;
        std::size_t bytes = 0;
    };
    void request(State& s, int lod);
    void updateFar(glm::dvec2 camera, Changes& out, bool& settled, bool fillNear, double aboveGround, bool stage,
                   std::size_t budget);
    bool farCovers(grid::CellCoord c) const;
    bool farNeeded(const world::FarTile& t) const;
    struct FarState {
        world::FarTile tile;
        bool resident = false, requested = false;
    };

    const town::Plan plan_;  // read by the workers
    std::unordered_map<std::uint64_t, State> cells_;
    std::mutex doneMutex_;
    std::vector<CellMesh> done_;   // written by workers under doneMutex_
    std::vector<CellMesh> ready_;  // generated, waiting for upload budget
    bool far_;
    std::unordered_map<std::uint64_t, FarState> farTiles_;
    std::vector<FarMesh> farDone_;  // written by workers under doneMutex_
    bool idle_ = false, startupReady_ = false, farReady_ = false;
    Stats stats_;
    Workers workers_;  // last: its threads stop before the members they write are freed
};
