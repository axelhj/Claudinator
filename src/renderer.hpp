#pragma once

#include "anim/rig.hpp"
#include "anim/skin_builder.hpp"
#include "bushes.hpp"
#include "camera.hpp"
#include "daylight.hpp"
#include "facade_light.hpp"
#include "fence_draw.hpp"
#include "fx/particles.hpp"
#include "gen/interior.hpp"
#include "gen/plants.hpp"
#include "military_draw.hpp"
#include "missions/director.hpp"
#include "shadow.hpp"
#include "plant_load.hpp"
#include "tree_detail.hpp"
#include "vehicle_draw.hpp"
#include "vertex_pack.hpp"
#include "weapons.hpp"
#include "world.hpp"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace horse { struct Pair; }
struct VkQueryPool_T;
class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) noexcept;

    bool init(const std::string& shaderDir, std::function<void()> pump = {}, unsigned renderFlags = 0, float drawDistanceScale = 1.0f,
              gen::TreeLook look = {});

    void reloadShaders();
    void setSeason(gen::TreeSeason season);
    void setLandscape(const town::Plan& plan);
    void switchLandscape(const town::Plan& plan);

    void uploadCell(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar,
                    bool arrivingVisible, bool replaySwap = false);
    void evictCell(grid::CellCoord cell);
    bool cellCoverageComplete(grid::CellCoord cell) const;
    void uploadFar(const world::FarTile& tile, const pack::Mesh& mesh, bool changed=false);
    void evictFar(std::uint64_t key);
    void stream(std::size_t budget, double seconds, glm::dvec2 camera, float aboveGround = 0.f);
    void previewTerrain(const World& world,const Camera& camera,float dt);
    bool fadingCells() const;
    void streetCullForCapture(bool enabled);

    static constexpr double kCloseRange = 15.0;
    void initCharacters(const std::vector<anim::Rig>& variants, const std::vector<std::vector<anim::SkinVertex>>& close,
                        const std::vector<anim::SkinVertex>& extra, int joints, const std::function<void()>& pump = {});

    void setInterior(const gen::InteriorPlan* plan, int detail,float visibility=1.f);
    void setHealthGrade(float health, float fade);
    void setBoatWake(const std::vector<BoatWake>& wake);
    void setVehicles(const std::vector<VehicleDraw>& vehicles, const std::vector<AircraftDraw>& aircraft = {},
                     const std::vector<TrainDraw>& trains = {}, const std::vector<BoatDraw>& boats = {},
                     const std::vector<weapons::Draw>& items = {},
                     const std::vector<weapons::Table>& tables = {}, glm::dvec3 eye = {});

    void setMilitary(const std::vector<MilitaryDraw>& draws, glm::dvec3 eye);
    void setFences(const std::vector<phys::FenceDraw>& panels, const std::vector<phys::FenceHole>& holes);
    static constexpr std::size_t kFenceHoles = 48;                              

    void setHiddenCars(const std::vector<glm::dvec3>& slots);
    void setBends(const phys::PlantBends& bends);

    void setCharacters(const std::vector<int>& variants, const std::vector<glm::dvec3>& origins,
                       const std::vector<glm::mat4>& joints, glm::dvec3 eye,
                       const horse::Pair* horses=nullptr,double seconds=0.);

    void setMarkers(std::vector<missions::Marker> m);
    void setParticles(const std::vector<fx::Particle>& p, double fireTime);

    const TreeDetail& treeDetail() const;
    float drawDistanceScale() const;
    void setTreeViewer(glm::dvec3 at);
    void updateTreeDetail(float cpuMs, float seconds);

    enum DebugOff : unsigned { kNoShadows = 1, kNoMullions = 2, kNoInterior = 4, kNoPainted = 8, kNoCloudShadows = 16, kNoForestShade = 32,
                               kNoForestView = 64, kNoTreeClose = 128,
                               kNoDistantForest = 1u << 12, kNoStreetCull = 1u << 13, kNoCoastReflection = 1u << 14,
                               kNoWoodlandShade = 1u << 15 };
    static constexpr unsigned kMountainStyle = 0xf00u;
    static_assert(((kNoForestView|kNoTreeClose|kNoDistantForest|kNoStreetCull|kNoCoastReflection|kNoWoodlandShade)&kMountainStyle)==0);

    void setFacades(const std::vector<fire::FacadeLight>& patches);
    void setDaylight(const dayclock::Light& light);

    void draw(const Camera& camera, int width, int height, bool lodTint = false,
              double seconds = 0.0, double cloudSeconds = 0.0);

    static constexpr int kPasses = 1 + shadow::kCascades;

    void collectGpuTimes();
    void stageHills(unsigned material);
    void stageTrees(int lod, struct VkQueryPool_T* query, bool pipeline, bool roots = true);
    enum GpuSection { kGpuShadows, kGpuScene, kGpuGroundBackup, kGpuAlphaLayers, kGpuClouds, kGpuOverlay, kGpuOutput, kGpuSections };
    static constexpr const char* kGpuNames[kGpuSections] = {"shadows", "opaque scene", "terrain backup", "alpha layers",
        "cloud march", "scene overlays", "tonemap and UI"};
    struct Stats {
        std::array<int, kPasses> meshes{};                                        
        std::array<long long, kPasses> triangles{};                              
        std::array<long long, kPasses> plants{};                       
        int treeDraws = 0, rootDraws = 0;
        PlantLoad plantLoad;
        std::uint32_t streetTriangles = 0, streetDraws = 0;
        std::uint32_t occludedTriangles = 0, streetProps = 0;
        std::array<std::uint32_t,shadow::kCascades> shadowSkipped{};
        float treeMeshRadius = 0.f;
        double treeSetupMs = 0, treeBakeMs = 0;
        int total = 0;                                                          
        std::size_t streamedBytes = 0;                                                            
        std::array<float, kGpuSections> gpuMs{};                                               
    };
    glm::ivec2 sceneSize() const;
    const Stats& stats() const;

    bool busy() const;

private:
    struct Backend;
    std::unique_ptr<Backend> backend_;
};
