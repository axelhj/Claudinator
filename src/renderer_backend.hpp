#pragma once

#include "renderer.hpp"
#include "flight_preview.hpp"
#include "tree_atlas.hpp"
#include "vehicle_shadows.hpp"
#include "showrooms.hpp"
#include "gen/military.hpp"
#include "shader_src.hpp"
#include "shadow_clip.hpp"
#include "street_visibility.hpp"
#include "vulkan_buffer.hpp"
#include "vulkan_bake.hpp"
#include "sh.hpp"
#include "vulkan_draw_bindings.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_mesh.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_texture.hpp"

#include <deque>
#include <map>
#include <optional>
#include <tuple>
#include <string_view>

struct MeshDraw {
    glm::dvec3 origin;
    cull::Aabb bounds;
    std::unique_ptr<vk::PackedMesh> mesh;
    int lod = 0;
    std::optional<double> fadeStart = std::nullopt;
    bool retiring = false;
    bool samplesFarFade = false;
    bool replacesFar = false;
    bool samplesNearFade = false;
    bool mountain = false;
    std::vector<cull::Building> buildings{};
    std::vector<glm::vec4> lamps{};
    std::vector<gen::armoury::Site> counters{};
    std::uint32_t crowns=0;
};

// One F5 generation. Keep the last working pipelines and their baked
// textures together until all replacements, including presentation, succeed.
struct RendererShaders {
    std::unique_ptr<vk::GraphicsPipeline> shadowPipeline, plantShadowPipeline;
    std::unique_ptr<vk::GraphicsPipeline> oceanPipeline;
    std::unique_ptr<vk::GraphicsPipeline> marchPipeline, blurPipeline, upPipeline;
    std::unique_ptr<vk::GraphicsPipeline> atlasOpaque, atlasAlpha, leafOpaque, leafAlpha, barkOpaque, barkAlpha;
    std::unique_ptr<vk::GraphicsPipeline> alphaMesh, alphaPlant, alphaRoots, alphaComposite, contacts;
    std::unique_ptr<vk::GraphicsPipeline> pipeline, groundBackupPipeline;
    std::unique_ptr<vk::GraphicsPipeline> skinPipeline, skinShadowPipeline;
    std::unique_ptr<vk::GraphicsPipeline> additiveEffects, particlePipeline, precipitationPipeline;
    std::unique_ptr<vk::GraphicsPipeline> plantPipeline, skyPipeline;
    std::unique_ptr<vk::GraphicsPipeline> treeBakePipeline;
    std::unique_ptr<vk::BakeTarget> materials, leaves, cloudMap, environment, impostors;
    sh::Coeffs irradiance{};
};

struct Renderer::Backend : RendererShaders {
    void buildShaders(const ShaderLoader& load);
    void initClouds(const ShaderLoader& load);
    void bindMaterials();
    struct PlantDraw {
        glm::dvec3 origin;
        cull::Aabb bounds;
        std::vector<gen::InstanceGroup> groups;
        std::vector<glm::vec4> treeRoots; // Local root and scale.
        std::unique_ptr<vk::UploadBuffer> instances;
        int lod;
        std::uint32_t firstScorch=0, scorches=0;
        tree_batch::AtlasEnds atlasEnds{};
        float rootRadius = 0.f;
        bool hasSnags = false;
    };
    void drawVegetation(VkCommandBuffer commands, const cull::Frustum& frustum, glm::vec3 eye,
                        glm::dvec3 origin, vk::DrawUniforms& uniforms, int phase, const std::function<void()>& begin);
    struct ActorDraw {
        const vk::PackedMesh* mesh;
        glm::dvec3 origin;
        glm::mat4 transform;
        glm::vec3 tint;
        bool carPaintOnly = false, cabinGlass = false;
        float radius = 0.f;
        bool aircraft = false;
        float burnAge = -1.f;
        bool visibleIn(const cull::Frustum& frustum, glm::vec3 offset) const {
            return radius == 0.f || cull::visible(frustum, {offset - radius, offset + radius});
        }
    };

    struct SkinInfluence {
        glm::u8vec4 joints;
        glm::vec4 weights;
        bool operator==(const SkinInfluence&) const = default;
    };
    static constexpr VkVertexInputBindingDescription kSkinBinding{1, sizeof(SkinInfluence), VK_VERTEX_INPUT_RATE_VERTEX};
    static constexpr VkVertexInputAttributeDescription kSkinJoints{8, 1, VK_FORMAT_R8G8B8A8_UINT, offsetof(SkinInfluence, joints)};
    static constexpr VkVertexInputAttributeDescription kSkinWeights{9, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SkinInfluence, weights)};
    struct CharacterModel {
        std::vector<anim::SkinVertex> source;
        std::unique_ptr<vk::PackedMesh> mesh;
        std::unique_ptr<vk::UploadBuffer> influences;
        void upload(int jointCount);
    };
    struct CharacterDraw {
        const CharacterModel* model;
        glm::dvec3 origin;
        int jointBase;
        float radius=4.f;
    };
    void drawCharacters(VkCommandBuffer commands, const cull::Frustum& frustum, glm::dvec3 origin,
                        vk::DrawUniforms& uniforms, bool shadowPass);

    struct PendingCell {
        grid::CellCoord cell;
        int lod;
        pack::Mesh mesh;
        gen::Instances plants;
        std::unique_ptr<vk::PackedMesh> gpu;
        std::size_t uploaded = 0;
        bool replacesFar = false;
        bool arrivingVisible = false;
        bool replaySwap = false;
    };

    std::string shaderDir;
    ~Backend();
    std::unique_ptr<vk::DrawBindings> bindings;
    std::array<std::unique_ptr<vk::SceneTarget>, shadow::kCascades> shadows;
    VkDevice shadowDevice = VK_NULL_HANDLE;
    VkDescriptorSetLayout shadowLayout = VK_NULL_HANDLE;
    VkDescriptorPool shadowPool = VK_NULL_HANDLE;
    VkDescriptorSet shadowSet = VK_NULL_HANDLE;
    VkSampler shadowSampler = VK_NULL_HANDLE, linearSampler = VK_NULL_HANDLE, clampSampler = VK_NULL_HANDLE, compareSampler = VK_NULL_HANDLE;
    std::unique_ptr<vk::BakeTarget> parks, emptyArray;
    std::unique_ptr<vk::UploadBuffer> parkBounds;
    int parkLayers = 0;
    void bakeTrees(const ShaderLoader& load);
    void loadPlant(gen::Model model, int detail);
    void bakeMaterials(const ShaderLoader& load);
    void writeTexture(std::uint32_t binding, VkSampler sampler, VkImageView view, VkDescriptorSet set = VK_NULL_HANDLE);
    std::unique_ptr<vk::BakeTarget> cloudMarch, cloudBlur;
    VkDescriptorSet blurSet = VK_NULL_HANDLE, compositeSet = VK_NULL_HANDLE;
    void prepareCloudTargets();
    void renderCloudTargets(VkCommandBuffer commands, const glm::mat4& invViewProj, glm::vec3 eye,
                            glm::vec2 origin, float time);
    void drawClouds(VkCommandBuffer commands, const glm::mat4& invViewProj, glm::vec3 eye);
    static constexpr int kCabinGlassPhase = 3;
    std::array<std::unique_ptr<vk::BakeTarget>, kCabinGlassPhase + 1> alphaTargets;
    std::array<bool, kCabinGlassPhase + 1> alphaNeedsClear{};
    VkDescriptorSetLayout alphaLayout = VK_NULL_HANDLE;
    VkDescriptorPool alphaPool = VK_NULL_HANDLE;
    VkPipelineLayout alphaPipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSet alphaSet = VK_NULL_HANDLE;
    void prepareAlphaTargets();
    void initAlpha(const ShaderLoader& load, const ShaderSource& vertex, const ShaderSource& instanced,
                   std::span<const VkVertexInputBindingDescription> plantBindings,
                   std::span<const VkVertexInputAttributeDescription> attributes,
                   std::span<const VkVertexInputAttributeDescription> plantAttributes);
    void drawAlphaComposite(VkCommandBuffer commands, const glm::mat4& projection);
    VkImageView lastSceneDepth = VK_NULL_HANDLE, lastCoast = VK_NULL_HANDLE;
    float coastReflection = 0.f;
    void bindSceneSnapshots();
    void prepareCoast(VkCommandBuffer commands);
    void initOcean(const ShaderLoader& load);
    void drawOcean(VkCommandBuffer commands, const glm::mat4& viewProj, glm::vec3 localEye,
                   glm::dvec2 origin, double seconds);
    static constexpr int kCoverageSize = 160;
    std::unique_ptr<vk::Texture2D> coverage;
    std::unique_ptr<vk::UploadBuffer> coverageUpload;
    bool coveragePending = false;
    glm::ivec2 coverageOrigin{};
    bool coverageDirty = true;
    bool nearFading = false;
    static constexpr int kFarCoverageSize = 64;
    std::unique_ptr<vk::BakeTarget> farCoverage;
    std::unique_ptr<vk::UploadBuffer> farCoverageUpload;
    bool farCoveragePending = false;
    static constexpr double kFarFadeSeconds = .65;
    std::array<glm::ivec2, world::kFarTile.size()> farOrigins{};
    bool farCoverageDirty = true;
    void updateFarCoverage(glm::dvec2 eye);
    void updateCoverage(glm::dvec3 eye);
    void recordCoverage(VkCommandBuffer commands);
    unsigned debugOff = 0;
    DrawDistance drawDistance;
    float distanceScale = 1.0f, vegetationScale = 1.0f;
    void initShadow();
    std::array<shadow::Cascade, shadow::kCascades> cachedCascades{};
    std::array<shadow::Sample, shadow::kCascades> shadowSamples{};
    double previousShadowTime = -1.;
    void drawShadows(VkCommandBuffer commands, const std::array<shadow::Cascade, shadow::kCascades>& cascades,
                     const shadow::Sample& view, unsigned refresh);

    void collectGpuTimes();
    void timestamp(VkCommandBuffer commands, Renderer::GpuSection section, bool end) const;
    VkQueryPool gpuQueries = VK_NULL_HANDLE;
    float timestampMs = 0.0f;
    std::uint64_t timestampMask = 0;
    bool queriesReady = false;
    GpuSamples timing;

    std::map<std::uint64_t, MeshDraw> cells, leaving, far;
    world::FlightPreview preview;
    std::unique_ptr<vk::PackedMesh> previewMesh;
    std::optional<glm::dvec3> lastEye;
    bool showPreview=false;
    cull::StreetVisibility street;
    void prepareStreet(const glm::mat4& vp, glm::vec3 eye, glm::dvec3 origin);
    void drawCell(VkCommandBuffer commands,const MeshDraw& item,const cull::Frustum& frustum,
                  glm::vec3 offset,glm::vec3 eye,std::uint32_t first,std::uint32_t end,bool opaque);
    void drawShadowCell(VkCommandBuffer command,const MeshDraw& item,const cull::ShadowVolume& light,
                        glm::vec3 offset,std::uint32_t first,std::uint32_t end,int level,float texel);
    double now = 0.0;
    static constexpr double kFadeSeconds = .85;
    float terrainMorph(std::uint64_t key, const MeshDraw& item, bool outgoing,
                       glm::vec2* delta=nullptr) const {
        if (!item.mountain || !item.fadeStart) return -1.f;
        const auto& other = outgoing ? cells : leaving;
        const auto it = other.find(key);
        if (it==other.end() || !it->second.mountain || std::abs(item.lod-it->second.lod)!=1) return -1.f;
        if (item.lod>it->second.lod) return -2.f;
        return shadow::terrainMorph(now,*item.fadeStart,kFadeSeconds,outgoing,shadowSamples,delta);
    }
    tree_batch::AtlasFrames atlasFrames{};
    std::map<std::uint64_t, PlantDraw> plants, leavingPlants;
    struct PlantModel {
        std::unique_ptr<vk::PackedMesh> mesh;
        cull::Aabb bounds;
        cull::Aabb instanceBounds(const gen::InstanceGroup& group, glm::vec2 bend = {}) const;
    };
    std::array<std::array<PlantModel,gen::kPlantLods+2>,gen::kModelCount> plantModels;
    PlantModel& plantModel(gen::Model model,int lod) {
        return plantModels.at(std::size_t(model)).at(std::size_t(lod+2));
    }
    struct CarModel {
        using Part = std::unique_ptr<vk::PackedMesh>;
        Part body, wheel, steering;
        std::vector<Part> loader;
        std::array<Part,2> doors;
        Part rear, fork, axle, needle, rider, torso, hands;
        std::array<Part,2> upper, lower, flash;
    };
    std::map<std::tuple<gen::Model, bool, bool, bool, bool>, CarModel> carModels;
    std::map<std::pair<gen::Craft, bool>, std::vector<std::unique_ptr<vk::PackedMesh>>> aircraftModels;
    std::array<std::unique_ptr<vk::PackedMesh>, 6> trainModels;
    struct BoatModel { std::unique_ptr<vk::PackedMesh> hull, mainsail; };
    std::map<std::tuple<gen::BoatKind, std::uint64_t, bool, bool>, BoatModel> boatModels;
    std::map<std::tuple<std::uint32_t, float, float>, std::unique_ptr<vk::PackedMesh>> fenceModels;
    using MilitaryParts = std::array<std::unique_ptr<vk::PackedMesh>, std::size_t(gen::MilitaryPart::Count)>;
    std::map<std::tuple<MilitaryKind, int, bool>, MilitaryParts> militaryModels;
    struct WeaponModel {
        std::unique_ptr<vk::PackedMesh> body, barrels;
    };
    std::map<std::pair<weapons::Id, weapons::Visual>, WeaponModel> weaponModels;
    std::unique_ptr<vk::PackedMesh> tableModel;
    struct Headlights {
        glm::dvec3 origin;
        glm::vec3 forward;
        float halfWidth;
        double distance;
    };
    std::vector<Headlights> headlights;
    std::vector<glm::dvec4> beacons;
    std::vector<ActorDraw> actors, fences;
    shadow::VehicleCasters vehicleCasters;
    std::vector<CharacterDraw> characters;
    std::vector<CharacterModel> characterModels, closeCharacterModels;
    std::array<CharacterModel,2> horseModels;
    std::unique_ptr<vk::UploadBuffer> skinJoints;
    std::unique_ptr<vk::PackedMesh> interiorMesh;
    std::optional<ActorDraw> interior;
    float lobbyVisibility=0.f;
    std::vector<town::ShowroomSite> showrooms;
    struct CounterLamp { glm::dvec3 at; glm::vec2 front; float lip; };
    std::optional<CounterLamp> counterLamp;
    std::vector<weapons::Draw> counterStock;
    std::optional<gen::InteriorPlan> interiorPlan;
    glm::vec4 reception{};
    int interiorDetail = 0;
    int characterJoints = 0;
    std::vector<missions::Marker> markers;
    std::vector<fx::Particle> particles;
    float fireTime = 0.f;
    std::vector<phys::FenceHole> fenceHoles;
    void writeFenceHoles(vk::DrawUniforms& uniforms,glm::dvec3 origin) const {
        uniforms.uFenceHoleCount = int(std::min(fenceHoles.size(), kFenceHoles));
        for (int i = 0; i < uniforms.uFenceHoleCount; ++i) {
            const auto& hole = fenceHoles[i];
            uniforms.uFenceHoles[2 * i].value = {glm::vec3(hole.a - origin), 0.0f};
            uniforms.uFenceHoles[2 * i + 1].value = {glm::vec3(hole.b - origin), hole.height};
        }
    }
    phys::PlantBends bends;
    std::vector<BoatWake> wake;
    std::vector<glm::dvec3> hiddenCars;
    struct EffectVertex {
        glm::vec4 position, color;
        glm::vec4 bounds{};
        float height=0.f;
    };
    std::unique_ptr<vk::UploadBuffer> effects;
    void drawPrecipitation(VkCommandBuffer commands, const glm::mat4& viewProj, glm::vec3 right,
                           glm::vec3 up, glm::dvec3 eye, double seconds);
    std::uint32_t markerVertices = 0, particleCount = 0;
    void initEffects(const ShaderLoader& load);
    void updateEffects(const Camera& camera, double seconds, const glm::mat4& projection);
    void drawEffects(VkCommandBuffer commands, const glm::mat4& viewProj,
                     glm::vec3 right, glm::vec3 up, glm::vec3 eye, float far, bool drawParticles);
    std::deque<PendingCell> pending;
    gen::TreeLook treeLook{};
    glm::vec4 forestTone() const;
    bool stageRoots = true;
    int stageLod = -1;
    VkQueryPool stageQuery = VK_NULL_HANDLE;
    bool stagePipeline = false;
    Stats stats;
    dayclock::Light light;
    std::vector<fire::FacadeLight> facades;
    TreeDetail trees;
    std::optional<glm::dvec3> treeViewer;
    float treeAltitude = 0.f;
    glm::ivec2 size{};
    std::size_t farBytes = 0;
    float health = 1.0f;
    float fade = 0.0f;
};
