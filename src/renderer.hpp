// Draws the scene: 2 sun shadow cascades (depth array, see shadow.hpp), then forward PBR into
// a 4x MSAA HDR target (sky first, then textured geometry lit by sun + baked sky light, with
// height fog), then the sea over it (ocean.hpp), then tonemap to the window. Meshes are the streamed cells (world.hpp) plus the
// test scene (scene.hpp). Rendering is camera-relative: each mesh keeps a double-precision
// origin, and the shaders get it relative to the camera's cell, so floats stay small.
// Every pass culls meshes by their bounding box against its own frustum; for the shadow
// cascades that frustum is the light's ortho box, so only cells near the camera cast shadows.
// A cell whose LOD changes keeps its old mesh for kLodFadeSeconds: the camera pass dithers from
// the old to the new one (lod_fade.glsl); shadows show the new one at once.
#pragma once

#include "camera.hpp"
#include "cull.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "gpu_timer.hpp"
#include "grid.hpp"
#include "impostors.hpp"
#include "instancing.hpp"
#include "materials.hpp"
#include "ocean.hpp"
#include "scene.hpp"
#include "shadow.hpp"
#include "sky.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class Renderer {
public:
    static constexpr int kMsaaSamples = 4;

    // Loads shaders from `shaderDir` and uploads the test scene. False if shaders fail.
    bool init(const std::string& shaderDir);
    // Recompiles shaders and re-bakes sky + materials (F5). Keeps the previous program or bake
    // if a new one fails.
    void reloadShaders();
    // Replaces / frees one streamed cell's mesh (cell-local vertices) and plants.
    void uploadCell(grid::CellCoord cell, int lod, const pack::Mesh& mesh,
                    const gen::Instances& plants);
    void evictCell(grid::CellCoord cell);
    // Replaces the showcase building mesh (plaza-relative vertices; empty = none).
    void setShowcase(const std::vector<Vertex>& vertices);
    // World y of the levelled plaza: the test scene and the showcase stand on it.
    void setPlazaHeight(double y);
    // Debug switches for pbr.frag: features whose bit is set are turned off.
    enum DebugOff : unsigned { kNoShadows = 1, kNoMullions = 2, kNoInterior = 4, kNoPainted = 8 };
    void setDebugOff(unsigned mask) { debugOff_ = mask; }
    // Leaves the window framebuffer bound with the tonemapped image in it. lodTint colours
    // cells by LOD (red 0, green 1, blue 2); seconds animates the sea.
    void draw(const Camera& camera, int width, int height, bool lodTint = false,
              double seconds = 0.0);

    // What the last draw() submitted. Pass 0 = camera, 1.. = shadow cascades.
    static constexpr int kPasses = 1 + shadow::kCascades;
    // GPU timing (GpuTimer): sections of a frame, in the order they are drawn.
    enum GpuSection { kGpuShadowMeshes, kGpuShadowPlants, kGpuSky, kGpuMeshes, kGpuPlants, kGpuOcean,
                      kGpuTonemap, kGpuSections };
    static constexpr const char* kGpuNames[kGpuSections] = {"shadow meshes", "shadow plants", "sky",
                                                            "meshes", "plants", "ocean", "tonemap"};
    struct Stats {
        std::array<int, kPasses> meshes{};          // drawn after frustum culling
        std::array<long long, kPasses> triangles{};  // meshes + instanced plants
        std::array<long long, kPasses> plants{};     // instances drawn
        int total = 0;                              // non-empty meshes resident
        std::array<float, kGpuSections> gpuMs{};  // GPU time per GpuSection, a few frames late
    };
    const Stats& stats() const { return stats_; }
    // True while a LOD fade runs (shots wait for it).
    bool fading() const { return fading_; }

private:
    struct Mesh {
        gl::Buffer buffer;  // vertices, then the indices from indexOffset
        GLsizei count = 0;  // indices
        std::size_t indexOffset = 0;
        glm::dvec3 origin{0.0};  // world position of the mesh's local origin
        cull::Aabb bounds;       // mesh-local
        int lod = 0;
        double fadeStart = -1.0;  // fading in (cells_) or out (leaving_) since; < 0 = not
    };
    static Mesh makeMesh(const pack::Mesh& mesh, glm::dvec3 origin, int lod);
    // Draws the meshes inside `frustum` (render space) with `program` (which has uOffset, and
    // uTint if tint is used); counts them in stats_ under `pass`.
    void drawMeshes(const gl::Program& program, const glm::mat4& viewProj, int pass,
                    glm::dvec3 renderOrigin, bool tint, bool lodTint);

    void resizeTarget(glm::ivec2 size);
    void createShadowMap();
    // Renders every cascade; returns render space -> [0,1]^3 shadow-map matrices for pbr.frag.
    std::array<glm::mat4, shadow::kCascades> drawShadows(const Camera& camera, float aspect,
                                                         glm::dvec3 renderOrigin);

    std::string shaderDir_;
    gl::Program pbr_, sky_, tonemap_, shadow_;
    Sky skyBake_;  // environment cubemap + SH irradiance
    Materials materials_;
    Ocean ocean_;

    // Sun shadow cascades: one layer of a depth array each, one FBO per layer.
    gl::Texture shadowMap_;
    std::array<gl::Framebuffer, shadow::kCascades> shadowFbos_;
    std::array<float, shadow::kCascades> shadowTexel_{};
    Stats stats_;
    GpuTimer<kGpuSections> gpuTimer_;
    Mesh testScene_, showcase_;
    double plazaY_ = 0.0;
    unsigned debugOff_ = 0;
    std::unordered_map<std::uint64_t, Mesh> cells_;
    std::unordered_map<std::uint64_t, Mesh> leaving_;  // replaced meshes, fading out
    double now_ = 0.0;  // seconds of the last draw(): fade clock
    bool fading_ = false;
    Instancing plants_;
    Impostors impostors_;  // tree billboards, baked from plants_ (units 6 and 7)
    bool plantsReady_ = false;
    glm::vec3 eye_{0.0f};  // camera in render space (plant LODs follow it in every pass)
    gl::VertexArray vao_;       // PackedVertex format; each mesh binds its buffer to binding 0
    gl::VertexArray emptyVao_;  // for fullscreen passes (core profile needs a VAO bound)

    // Multisampled linear HDR colour + depth.
    gl::Texture hdrColor_, hdrDepth_;
    gl::Framebuffer hdrFbo_;
    glm::ivec2 targetSize_{0, 0};
};
