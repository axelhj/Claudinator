// Draws the scene: 2 sun shadow cascades (depth array, see shadow.hpp), then forward PBR into
// a 4x MSAA HDR target (textured geometry lit by sun + baked sky light, with height fog, then
// the sky and clouds into the pixels left empty), then the sea over it (ocean.hpp), then tonemap to the window. Meshes are the streamed cells (world.hpp). Rendering is camera-relative: each mesh keeps a double-precision
// origin, and the shaders get it relative to the camera's cell, so floats stay small.
// Every pass culls meshes by their bounding box against its own frustum; for the shadow
// cascades that frustum is the light's ortho box, so only cells near the camera cast shadows.
// Cell meshes stream in through CellMeshes (a few MB per frame). A cell whose LOD changes keeps
// its old mesh for kLodFadeSeconds: the camera pass dithers from the old to the new one
// (lod_fade.glsl); shadows show the new one at once.
#pragma once

#include "camera.hpp"
#include "cell_meshes.hpp"
#include "cull.hpp"
#include "daylight.hpp"
#include "far_mask.hpp"
#include "fence_draw.hpp"
#include "gen/far_terrain.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "gpu_timer.hpp"
#include "grid.hpp"
#include "impostors.hpp"
#include "instancing.hpp"
#include "markers.hpp"
#include "particle_pass.hpp"
#include "materials.hpp"
#include "cloud_pass.hpp"
#include "ocean.hpp"
#include "scene.hpp"
#include "shadow.hpp"
#include "skinned.hpp"
#include "sky.hpp"
#include "vehicle_draw.hpp"
#include "weapons.hpp"
#include "gen/interior.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace town { class Plan; }

class Renderer {
public:
    static constexpr int kMsaaSamples = 4;

    // Loads shaders from `shaderDir` and bakes. False if shaders fail.
    // `pump` runs between the compiles and bakes (the window keeps answering meanwhile).
    bool init(const std::string& shaderDir, std::function<void()> pump = {});
    // Recompiles shaders and re-bakes sky + materials (F5). Keeps the previous program or bake
    // if a new one fails.
    void reloadShaders();
    void setLandscape(const town::Plan& plan);
    // Queues one streamed cell's mesh (cell-local) and plants to replace its current ones /
    // frees them. stream() uploads up to `budget` bytes of the queue; `seconds` = fade clock.
    void uploadCell(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar) {
        cells_.upload(cell, lod, std::move(mesh), std::move(plants), replacesFar);
    }
    void evictCell(grid::CellCoord cell) { cells_.evict(cell, plants_); }
    bool cellCoverageComplete(grid::CellCoord cell) const {
        const auto it = cells_.cells().find(grid::key(cell));
        return it != cells_.cells().end() && it->second.farMask(now_) == 255;
    }
    // A far tile's ground (World::Changes::farUploads; vertices relative to `origin`), uploaded
    // at once; drawn in the camera pass only, where the cells do not draw (uFarClip).
    void uploadFar(const world::FarTile& tile, const pack::Mesh& mesh);
    void evictFar(std::uint64_t key);
    void stream(std::size_t budget, double seconds, glm::dvec2 camera) {
        now_ = seconds;
        stats_.streamedBytes = farUploads_ + cells_.stream(budget, plants_, now_, camera);
        farUploads_ = 0;
    }
    bool fadingCells() const { return cells_.fading() || farFading_; }
    // Skinned people (skinned.hpp): one mesh per variant (its rig's mesh plus `extra`, the
    // item), `joints` matrices per person.
    // Each variant's body and its detailed one (drawn within kCloseRange of the eye), with `extra`.
    static constexpr double kCloseRange = 15.0;
    void initCharacters(const std::vector<anim::Rig>& variants, const std::vector<std::vector<anim::SkinVertex>>& close,
                        const std::vector<anim::SkinVertex>& extra, int joints, const std::function<void()>& pump = {});
    // Driven or knocked cars this frame (vehicles.hpp), drawn skinned: body and 4 wheels.
    void setInterior(const gen::InteriorPlan* plan, int detail);
    void setHealthGrade(float health, float fade) { healthGrade_ = health; deathFade_ = fade; }
    void setBoatWake(const std::vector<BoatWake>& wake) { boatWake_ = wake; }
    void setVehicles(const std::vector<VehicleDraw>& vehicles, const std::vector<AircraftDraw>& aircraft = {},
                     const std::vector<TrainDraw>& trains = {}, const std::vector<BoatDraw>& boats = {},
                     const std::vector<weapons::Draw>& items = {},
                     const std::vector<weapons::Table>& tables = {});
    // Knocked fence panels (skinned, one joint each) and the holes they leave in the fences.
    void setFences(const std::vector<phys::FenceDraw>& panels, const std::vector<phys::FenceHole>& holes);
    static constexpr std::size_t kFenceHoles = 48;  // = kFenceHoles in pbr.frag
    // Parked-car slots (world xz) whose instance is not drawn: their car is among the vehicles.
    void setHiddenCars(const std::vector<glm::dvec3>& slots) { plants_.setHiddenCars(slots); }
    void setBends(const std::vector<phys::BushBend>& bends) { plants_.setBends(bends); }
    // The people this frame: each one's variant, world feet and joint matrices (Skinned::set).
    void setCharacters(const std::vector<int>& variants, const std::vector<glm::dvec3>& origins,
                       const std::vector<glm::mat4>& joints, glm::dvec3 eye);
    // Mission markers this frame (markers.hpp).
    void setMarkers(std::vector<missions::Marker> m) { markers_.set(std::move(m)); }
    void setParticles(const std::vector<fx::Particle>& p) { particles_.set(p); }
    // World y of the levelled plaza.
    void setPlazaHeight(double y);
    // Debug switches for pbr.frag: features whose bit is set are turned off.
    enum DebugOff : unsigned { kNoShadows = 1, kNoMullions = 2, kNoInterior = 4, kNoPainted = 8 };
    void setDebugOff(unsigned mask) { debugOff_ = mask; }
    // The time of day for the next draw (shaders/daylight.glsl).
    void setDaylight(const dayclock::Light& light) { daylight_ = light; }
    // Leaves the window framebuffer bound with the tonemapped image in it. lodTint colours
    // cells by LOD (red 0, green 1, blue 2); seconds animates the sea, cloudSeconds the clouds.
    void draw(const Camera& camera, int width, int height, bool lodTint = false,
              double seconds = 0.0, double cloudSeconds = 0.0);

    // What the last draw() submitted. Pass 0 = camera, 1.. = shadow cascades.
    static constexpr int kPasses = 1 + shadow::kCascades;
    // GPU timing (GpuTimer): sections of a frame, in the order they are drawn.
    enum GpuSection { kGpuShadowMeshes, kGpuShadowPlants, kGpuMeshes, kGpuPlants, kGpuSky, kGpuOcean, kGpuClouds,
                      kGpuTonemap, kGpuSections };
    static constexpr const char* kGpuNames[kGpuSections] = {"shadow meshes", "shadow plants", "meshes",
                                                            "plants", "sky", "ocean", "clouds", "tonemap"};
    struct Stats {
        std::array<int, kPasses> meshes{};          // drawn after frustum culling
        std::array<long long, kPasses> triangles{};  // meshes + instanced plants
        std::array<long long, kPasses> plants{};     // instances drawn
        int total = 0;                              // non-empty meshes resident
        std::size_t streamedBytes = 0;              // actual geometry/instance uploads this frame
        std::array<float, kGpuSections> gpuMs{};  // GPU time per GpuSection, a few frames late
    };
    const Stats& stats() const { return stats_; }
    // True while uploads are queued or a LOD fade runs (shots wait for it).
    bool busy() const { return cells_.busy(); }
    int uploadsQueued() const { return cells_.queued(); }

private:
    // Draws the meshes inside `frustum` (render space) with `program` (which has uOffset, and
    // uTint if tint is used); counts them in stats_ under `pass`.
    // The per-frame uniforms of pbr_, pbrSolid_ and pbrDepth_ (leaves `p` in use).
    void setPbrFrame(const gl::Program& p, const Camera& camera, const glm::mat4& viewProj,
                     const std::array<glm::mat4, shadow::kCascades>& shadowMatrix, float cloudTime, glm::vec2 origin);
    void drawMeshes(const gl::Program& program, const glm::mat4& viewProj, int pass,
                    glm::dvec3 renderOrigin, bool tint, bool lodTint);

    void drawFadingOpaque(const cull::Frustum& frustum, glm::dvec3 origin, bool lodTint,
                          int& drawn, long long& triangles);
    void drawFar(const cull::Frustum& frustum, glm::ivec2 mask, glm::dvec3 origin,
                 bool lodTint, int& drawn, long long& triangles);
    void resizeTarget(glm::ivec2 size);
    void createShadowMap();
    // Renders every cascade; returns render space -> [0,1]^3 shadow-map matrices for pbr.frag.
    std::array<glm::mat4, shadow::kCascades> drawShadows(const Camera& camera, float aspect,
                                                         glm::dvec3 renderOrigin);

    std::string shaderDir_;
    std::function<void()> pump_;  // during init only
    // pbrSolid_: plants with early depth tests; pbrDepth_: the cut-out plants' depth pre-pass.
    float healthGrade_ = 1.0f, deathFade_ = 0.0f;
    gl::Program pbr_, pbrSolid_, pbrDepth_, sky_, tonemap_, shadow_;
    CloudPass clouds_;
    Sky skyBake_;  // environment cubemap + SH irradiance
    Materials materials_;
    Ocean ocean_;
    std::vector<BoatWake> boatWake_;
    Markers markers_;
    ParticlePass particles_;

    // Sun shadow cascades: one layer of a depth array each, one FBO per layer.
    gl::Texture shadowMap_;
    std::array<gl::Framebuffer, shadow::kCascades> shadowFbos_;
    std::array<float, shadow::kCascades> shadowTexel_{};
    Stats stats_;
    GpuTimer<kGpuSections> gpuTimer_;

    std::vector<Skinned> characters_;  // per variant, then their close-up bodies
    std::size_t characterVariants_ = 0;
    int characterJoints_ = 0;
    Skinned interiorMesh_;
    std::optional<gen::InteriorPlan> interior_;
    int interiorDetail_ = 0;
    void interiorDoor(const gl::Program& program, glm::dvec3 renderOrigin, bool open) const;
    std::map<std::uint64_t, Skinned> vehicles_;  // per model, paint and detail
    std::map<std::uint64_t, Skinned> fences_;    // knocked panels, per look and length
    std::vector<phys::FenceHole> fenceHoles_;    // at most kFenceHoles, nearest first
    double plazaY_ = 0.0;
    unsigned debugOff_ = 0;
    dayclock::Light daylight_;
    gl::Buffer daylightBlock_;  // its uniform block, binding 7
    CellMeshes cells_;
    std::size_t farUploads_ = 0;
    struct FarVisual {
        world::FarTile tile;
        GpuMesh mesh;
        double changedAt;
        float initial;
        bool leaving = false, overlapping = false;
        float weight(double now) const;
    };
    std::unordered_map<std::uint64_t, FarVisual> far_;
    gl::Texture farHierarchy_;
    bool farCoverageChanged_ = false, farFading_ = false;
    std::array<glm::ivec2, world::kFarTile.size()> prepareFarCoverage();
    FarMask farMask_;  // where the cells cut the far ground away (unit 12)
    gl::Texture parkAtlas_;
    gl::Buffer parkAtlasBounds_;
    int parkAtlasLayers_ = 0;
    double now_ = 0.0;  // fade clock (s), from stream()
    double envRefreshed_ = -1e9;  // draw() seconds of the last cloud refresh of the cubemap
    static constexpr double kEnvRefreshSeconds = 0.5;
    Instancing plants_;
    Impostors impostors_;  // tree billboards, baked from plants_ (units 6 and 7)
    bool plantsReady_ = false;
    glm::vec3 eye_{0.0f};  // camera in render space (plant LODs follow it in every pass)
    glm::dvec3 worldEye_{0.0};  // the last frame's camera in the world (cars' close bodies)
    gl::VertexArray vao_;       // PackedVertex format; each mesh binds its buffer to binding 0
    gl::VertexArray emptyVao_;  // for fullscreen passes (core profile needs a VAO bound)

    // Multisampled linear HDR colour + depth.
    gl::Texture hdrColor_, hdrDepth_;
    gl::Framebuffer hdrFbo_;
    glm::ivec2 targetSize_{0, 0};
};
