                                                                                              
                                                                                              
                                                                                                                                                                                                                            
                                                                                      
                                                                                        
                                                                                              
                                                                                                
                                                                                        
                                                     
#pragma once

#include "camera.hpp"
#include "tree_detail.hpp"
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
    static constexpr int kMsaaSamples = 2;

                                                                       
                                                                                         
    bool init(const std::string& shaderDir, std::function<void()> pump = {});
                                                                                               
                          
    void reloadShaders();
    void setLandscape(const town::Plan& plan);
                                                                                            
                                                                                              
    void uploadCell(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar) {
        cells_.upload(cell, lod, std::move(mesh), std::move(plants), replacesFar);
    }
    void evictCell(grid::CellCoord cell) {
        const auto at = grid::cellOrigin(cell);
        cells_.evict(cell, plants_, now_, groundAt({at.x, 0.0, at.y}));
    }
    bool cellCoverageComplete(grid::CellCoord cell) const {
        const auto it = cells_.cells().find(grid::key(cell));
        return it != cells_.cells().end() && it->second.farMask(now_) == 255;
    }
                                                                                                
                                                                                      
    void uploadFar(const world::FarTile& tile, const pack::Mesh& mesh);
    void evictFar(std::uint64_t key);
    void stream(std::size_t budget, double seconds, glm::dvec2 camera) {
        now_ = seconds;
        stats_.streamedBytes = farUploads_ + cells_.stream(budget, plants_, now_, camera, [this](glm::dvec3 at) { return groundAt(at); });
        farUploads_ = 0;
    }
    bool fadingCells() const { return cells_.fading() || farFading_; }
                                                                                           
                                           
                                                                                                    
    static constexpr double kCloseRange = 15.0;
    void initCharacters(const std::vector<anim::Rig>& variants, const std::vector<std::vector<anim::SkinVertex>>& close,
                        const std::vector<anim::SkinVertex>& extra, int joints, const std::function<void()>& pump = {});
                                                                                          
    void setInterior(const gen::InteriorPlan* plan, int detail);
    void setHealthGrade(float health, float fade) { healthGrade_ = health; deathFade_ = fade; }
    void setBoatWake(const std::vector<BoatWake>& wake) { boatWake_ = wake; }
    void setVehicles(const std::vector<VehicleDraw>& vehicles, const std::vector<AircraftDraw>& aircraft = {},
                     const std::vector<TrainDraw>& trains = {}, const std::vector<BoatDraw>& boats = {},
                     const std::vector<weapons::Draw>& items = {},
                     const std::vector<weapons::Table>& tables = {});
                                                                                             
    void setFences(const std::vector<phys::FenceDraw>& panels, const std::vector<phys::FenceHole>& holes);
    static constexpr std::size_t kFenceHoles = 48;                              
                                                                                                
    void setHiddenCars(const std::vector<glm::dvec3>& slots) { plants_.setHiddenCars(slots); }
    void setBends(const std::vector<phys::BushBend>& bends) { plants_.setBends(bends); }
                                                                                               
    void setCharacters(const std::vector<int>& variants, const std::vector<glm::dvec3>& origins,
                       const std::vector<glm::mat4>& joints, glm::dvec3 eye);
                                                
    void setMarkers(std::vector<missions::Marker> m) { markers_.set(std::move(m)); }
    void setParticles(const std::vector<fx::Particle>& p) { particles_.set(p); }
                                     
    void setPlazaHeight(double y);
    void updateTreeDetail(float cpuMs, float seconds);
                                                                             
    enum DebugOff : unsigned { kNoShadows = 1, kNoMullions = 2, kNoInterior = 4, kNoPainted = 8 };
    void setDebugOff(unsigned mask) { debugOff_ = mask; }
                                                                 
    void setDaylight(const dayclock::Light& light) { daylight_ = light; }
                                                                                           
                                                                                                
    void draw(const Camera& camera, int width, int height, bool lodTint = false,
              double seconds = 0.0, double cloudSeconds = 0.0);

                                                                              
    static constexpr int kPasses = 1 + shadow::kCascades;
                                                                               
    enum GpuSection { kGpuShadowMeshes, kGpuShadowPlants, kGpuMeshes, kGpuPlants, kGpuSky, kGpuOcean, kGpuClouds,
                      kGpuTonemap, kGpuSections };
    static constexpr const char* kGpuNames[kGpuSections] = {"shadow meshes", "shadow plants", "meshes",
                                                            "plants", "sky", "ocean", "clouds", "tonemap"};
    struct Stats {
        std::array<int, kPasses> meshes{};                                        
        std::array<long long, kPasses> triangles{};                              
        std::array<long long, kPasses> plants{};                       
        int total = 0;                                                          
        std::size_t streamedBytes = 0;                                                            
        std::array<float, kGpuSections> gpuMs{};                                               
    };
    glm::ivec2 sceneSize() const { return targetSize_; }
    const Stats& stats() const { return stats_; }
                                                                            
    bool busy() const { return cells_.busy(); }
    int uploadsQueued() const { return cells_.queued(); }

private:
                                                                                              
                                                                  
                                                                                   
    void setPbrFrame(const gl::Program& p, const Camera& camera, const glm::mat4& viewProj,
                     const std::array<glm::mat4, shadow::kCascades>& shadowMatrix, float cloudTime, glm::vec2 origin);
    void drawMeshes(const gl::Program& program, const glm::mat4& viewProj, int pass,
                    glm::dvec3 renderOrigin, bool tint, bool lodTint);

    void drawFadingOpaque(const cull::Frustum& frustum, glm::dvec3 origin, bool lodTint,
                          int& drawn, long long& triangles, bool retiringOnly = false);
    void drawFar(const glm::mat4& viewProj, const cull::Frustum& frustum, glm::ivec2 mask, glm::dvec3 origin,
                 bool lodTint, int& drawn, long long& triangles);
    void resizeTarget(glm::ivec2 size);
    void resizeAlpha(glm::ivec2 size);
    void drawAlpha(const glm::mat4& viewProj, glm::dvec3 origin, bool lodTint);
    int alphaPhase_ = -1;
    gl::Program alphaComposite_, boundsProgram_;
    static constexpr int kAlphaPhases = 3;
    std::array<gl::Texture, kAlphaPhases> alphaColor_, alphaIdentity_, alphaDepth_;
    std::array<gl::Framebuffer, kAlphaPhases> alphaFbo_;
    void createShadowMap();
                                                                                               
    std::array<glm::mat4, shadow::kCascades> drawShadows(const Camera& camera, float aspect,
                                                         glm::dvec3 renderOrigin);

    std::string shaderDir_;
    std::function<void()> pump_;                     
                                                                                               
    float healthGrade_ = 1.0f, deathFade_ = 0.0f;
    gl::Program pbr_, pbrSolid_, pbrDepth_, sky_, tonemap_, shadow_;
    CloudPass clouds_;
    Sky skyBake_;                                        
    Materials materials_;
    Ocean ocean_;
    std::vector<BoatWake> boatWake_;
    Markers markers_;
    ParticlePass particles_;

                                                                               
    gl::Texture shadowMap_, shadowOpacity_;
    std::array<gl::Framebuffer, shadow::kCascades> shadowFbos_;
    std::array<glm::mat4, shadow::kCascades> cachedShadow_{};
    glm::dvec3 shadowOrigin_{};
    glm::vec2 shadowLens_{};
    glm::vec3 shadowEye_{}, shadowForward_{};
    double shadowTime_ = -1;
    std::array<float, shadow::kCascades> shadowTexel_{};
    Stats stats_;
    GpuTimer<kGpuSections> gpuTimer_;

    std::vector<Skinned> characters_;                                            
    std::size_t characterVariants_ = 0;
    int characterJoints_ = 0;
    Skinned interiorMesh_;
    std::optional<gen::InteriorPlan> interior_;
    int interiorDetail_ = 0;
    void interiorDoor(const gl::Program& program, glm::dvec3 renderOrigin, bool open) const;
    std::map<std::uint64_t, Skinned> vehicles_;                                
    std::map<std::uint64_t, Skinned> fences_;                                          
    std::vector<phys::FenceHole> fenceHoles_;                                         
    double plazaY_ = 0.0;
    unsigned debugOff_ = 0;
    dayclock::Light daylight_;
    gl::Buffer daylightBlock_;                                 
    CellMeshes cells_;
    std::size_t farUploads_ = 0;
    struct FarVisual {
        world::FarTile tile;
        GpuMesh mesh;
        double changedAt;
        gl::Query visibility;
        bool translucent;
        bool leaving = false, overlapping = false;
        float weight(double now) const;
    };
    std::unordered_map<std::uint64_t, FarVisual> far_;
    gl::Texture farHierarchy_;
    bool farCoverageChanged_ = false, farFading_ = false;
    std::array<glm::ivec2, world::kFarTile.size()> prepareFarCoverage();
    terrain::GroundSource groundAt(glm::dvec3 at, int minimumLevel = 0) const;
    glm::ivec2 farMaskOrigin_{};
    std::array<glm::ivec2, world::kFarTile.size()> farOrigins_{};
    bool farAlphaOnly_ = false;
    FarMask farMask_;                                                      
    gl::Texture parkAtlas_;
    gl::Buffer parkAtlasBounds_;
    int parkAtlasLayers_ = 0;
    double now_ = 0.0;                                  
    double envRefreshed_ = -1e9;                                                            
    static constexpr double kEnvRefreshSeconds = 0.5;
    TreeDetail treeDetail_;
    int sceneScale_ = 8;
    float scaleClock_ = 0, scaleMean_ = 10;
    Instancing plants_;
    Impostors impostors_;                                                        
    bool plantsReady_ = false;
    glm::vec3 eye_{0.0f};                                                                
    glm::dvec3 worldEye_{0.0};                                                              
    gl::VertexArray vao_;                                                                      
    gl::VertexArray emptyVao_;                                                           

                                              
    void presentScene(glm::ivec2 output, const glm::mat4& viewProj, glm::vec2 jitter, glm::dvec3 origin);
    std::array<gl::Texture, 2> history_;
    std::array<gl::Framebuffer, 2> historyFbo_;
    glm::ivec2 historySize_{}, historyInput_{};
    glm::mat4 historyView_{1};
    glm::dvec3 historyOrigin_{};
    unsigned historyFrame_ = 0;
    gl::Texture hdrColor_, hdrDepth_;
    gl::Framebuffer hdrFbo_;
    glm::ivec2 targetSize_{0, 0};
};
