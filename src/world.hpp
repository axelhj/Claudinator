                                                                                              
                                                                                           
                                                                                            
                                                                                          
                                                                                               
                                                                                                                  
                                                                                             
                                                                 
#pragma once
#include "damage.hpp"
#include "replay_damage.hpp"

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

inline constexpr int kNone = -1;                                      
                                                                                         
                                                                                         
inline constexpr std::array<double, gen::kLodCount> kLodRange{250.0, 1000.0, 5000.0};
inline constexpr double kHysteresis = 64.0;                                         

double cellDistance(grid::CellCoord c, glm::dvec2 p);
                                                                                          
                                                                                            
                                                 
int chooseLod(double d, int current, double aboveGround = 0.0, double terrainError = 0.0, double drawDistanceScale = 1.0);

double tileDistance(const FarTile& t, glm::dvec2 p);
                                                                                              
                                                                                           
                                                    
std::vector<FarTile> farTiles(glm::dvec2 camera, grid::Bounds bounds = {}, bool fillNear = false, double aboveGround = 0.0,
                              double detailRange = kFarRange[0], bool overview = false, double drawDistanceScale = 1.0);
}                    

struct FarMesh {
    world::FarTile tile;
    pack::Mesh mesh;                              
    std::shared_ptr<const world::Ruins> ruins{};
    bool changed = false;
    std::size_t bytes() const { return mesh.bytes(); }
};

struct CellMesh {
    grid::CellCoord cell;
    int lod;
    pack::Mesh mesh;                                                   
    gen::Instances plants;                              
    bool replacesFar = false;
    float terrainError = 0.0f;
    fire::Snapshot damage{};
    bool replaySwap = false;
    std::size_t bytes() const { return mesh.bytes() + plants.bytes(); }
};

                                                                            
                                                             
CellMesh damagedCell(const town::Plan& plan,grid::CellCoord cell,int lod,fire::Snapshot damage);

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
        std::vector<CellMesh> uploads;                                                    
        std::vector<grid::CellCoord> evictions;                         
        std::vector<FarMesh> farUploads;
        std::vector<world::FarTile> farEvictions;
    };
    struct Stats {
        std::array<int, gen::kLodCount> resident{};
        int pending = 0;                                                      
        std::size_t bytes = 0;                                         
        std::size_t uploaded = 0;                                                               
        int far = 0;                                                         
        std::size_t farBytes = 0;
    };

                                                                        
    World(std::uint64_t seed, int threads, bool far = true);
    World(std::shared_ptr<const WorldContent> source, int threads, bool far = true);

    World(const town::RegionFrame& frame, int threads, bool far = true, bool profile = false,
          std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now());

    World(const town::RegionFrame& frame, int threads, town::Showcase showcase);

                                                                                              
                                                                               
    using CellCoverage = std::function<bool(grid::CellCoord)>;
    Changes update(glm::dvec2 camera, std::size_t uploadBudget, bool warming = false, double aboveGround = 0.0,
                   const CellCoverage& covered = {}, double drawDistanceScale = 1.0);
    bool loadingAhead(glm::dvec2 forward) const;
    bool farReady() const { return farReady_; }
    bool startupReady() const { return startupReady_; }
                                                                                          
    bool idle() const { return idle_; }
    void recordDamageAt(double time);
    void showDamageAt(double time);
    fire::Snapshot damage(grid::CellCoord c) const;
    void endDamageReplay();
    void clearDamageHistory();
    void applyDamage(std::vector<fire::Snapshot> updates);
    int residentLod(grid::CellCoord c) const;
    const Stats& stats() const { return stats_; }
    const town::Plan& plan() const { return source_->plan(); }
    const terrain::Island& island() const { return plan().island(); }

private:
    // A replacement job can start while a cancelled worker is still
    // planting the same cell. Share only the undamaged layout at this LOD.
    struct CellPlanting {
        explicit CellPlanting(int detail):lod(detail) {}
        const int lod;
        std::once_flag ready;
        gen::Instances original;
    };
    struct State {
        grid::CellCoord cell;
        int resident = world::kNone, target = world::kNone, requested = world::kNone;
        std::size_t bytes = 0;
        float terrainError = 0.0f;
        bool dirty = false, replaySwap = false;
        fire::Snapshot version{};
        std::shared_ptr<CellPlanting> planting;
    };
    world::DamageHistory<fire::Snapshot, CellMesh> damage_{24u << 20};
    void invalidateCell(std::uint64_t id, bool replay = false);
    void invalidateSkyline(std::uint64_t id);
    world::DamageHistory<std::shared_ptr<const world::Ruins>, FarMesh> skyline_{8u << 20};
    std::shared_ptr<const world::Ruins> ruinsFor(const world::FarTile& tile) const;
    void updateSkyline(const fire::Cell& cell);
    void request(State& s, int lod);
    CellMesh rebuild(grid::CellCoord cell,int lod,fire::Snapshot damage,CellPlanting* planting) const;
    void updateFar(glm::dvec2 camera, Changes& out, bool& settled, bool fillNear, double aboveGround, bool stage,
                   std::size_t budget, const CellCoverage& covered, double drawDistanceScale);
    bool farCovers(grid::CellCoord c) const;
    bool farNeeded(const world::FarTile& t, const CellCoverage& covered) const;
    struct FarState {
        world::FarTile tile;
        bool resident = false, requested = false, dirty = false;
        std::size_t bytes = 0;
        std::shared_ptr<const world::Ruins> version{};
        bool hasCrowns = false;
        bool ready() const { return resident && !dirty && (!tile.crowns || hasCrowns); }
    };

    const std::shared_ptr<const WorldContent> source_;
    std::unordered_map<std::uint64_t, State> cells_;
    std::mutex doneMutex_;
    std::vector<CellMesh> done_;                                         
    std::vector<CellMesh> ready_;                                         
    bool far_;
    std::unordered_map<std::uint64_t, FarState> farTiles_;
    std::vector<FarMesh> farDone_;                                        
    std::optional<glm::dvec2> previousCamera_;
    bool idle_ = false, startupReady_ = false, farReady_ = false;
    Stats stats_;
    Workers workers_;                                                                   
};
