// Instanced plants (GL): one vertex buffer per plant model and LOD (gen::plantMesh), one
// instance buffer per streamed cell (gen::Instances). Each instance group (one model in one
// chunk) is culled by its box and drawn with one glDrawArraysInstancedBaseInstance call, LOD
// mesh chosen by the distance from the camera. pbr.vert / shadow.vert apply the instance
// transform when uInstanced is set. Groups that straddle a mesh switch draw both meshes,
// dither-faded per instance by its distance (lod_fade.glsl). A cell whose plants appear or go
// with a LOD change (LOD 1 <-> 2) fades its whole set in or out over kLodFadeSeconds.
#pragma once

#include "bushes.hpp"
#include "cull.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "grid.hpp"
#include "vertex_pack.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

// PackedVertex attributes at binding 0 (pbr.vert locations 0-3 and 5).
void setPackedVertexFormat(GLuint vao);

inline constexpr double kLodFadeSeconds = 0.6;  // cell LOD changes dither over this long

class Instancing {
public:
    void init();  // builds and uploads every model mesh
    // `now` (s) starts a fade in or out when `fade` is set (the cell had a mesh before) and
    // neither the old nor the new set is LOD 0 (those swap invisibly: past kPlantNear both
    // draw the same billboards).
    void uploadCell(grid::CellCoord cell, int lod, const gen::Instances& instances, double now,
                    bool fade);
    void evictCell(grid::CellCoord cell);
    // Drops sets that have faded out and ends finished fade-ins; true while any fade runs.
    bool updateFades(double now);
    // Plaza-relative instances standing at `origin` (the `plants` view row).
    void setShowcase(const gen::Instances& instances, glm::dvec3 origin);
    // Car instances standing on these world xz (within 0.1 m) are not drawn (scale 0): their
    // car moves on its own now (Renderer::setVehicles).
    void setHiddenCars(const std::vector<glm::dvec3>& slots);
    void setShowcaseOrigin(glm::dvec3 origin) { showcase_.origin = origin; }
    // Bushes pushed aside (bend.glsl): at most kBends, the rest stand.
    static constexpr std::size_t kBends = 8;
    void setBends(const std::vector<phys::BushBend>& bends) { bends_ = bends; }

    struct Counts {
        long long instances = 0, triangles = 0;
    };
    // Which draws: Solid = the opaque part of each model (not gen::isCutout) where it is not
    // fading (no discard: it goes with early depth tests), Cutout = the rest, All = both.
    enum class Only { All, Solid, Cutout };
    // Draws every visible group with `program` (uniforms uOffset, uInstanced); the mesh LOD
    // follows the distance from `eye` (render space, the camera even in shadow passes).
    // `shadowPass` skips models that cast no shadow and draws trees as billboards from
    // gen::kShadowNear.
    Counts draw(const gl::Program& program, const glm::mat4& viewProj, glm::dvec3 renderOrigin,
                glm::vec3 eye, bool shadowPass, double now, Only only = Only::All) const;
    std::size_t cells() const { return cells_.size(); }
    // Draws one model's mesh as a single instance at the origin (impostor bakes).
    void drawModel(gen::Model m, int lod, const gl::Program& program) const;

private:
    std::vector<glm::dvec3> hidden_;
    std::vector<phys::BushBend> bends_;
    struct Set {
        gl::Buffer buffer;
        gen::Instances instances;  // groups (data is only kept on the GPU)
        glm::dvec3 origin{0.0};
        int lod = 0;
        double fadeStart = -1.0;  // fading in (cells_) or out (leaving_) since; < 0 = not
        std::vector<std::pair<std::uint32_t, gen::Instance>> cars;  // index in the buffer, as made
    };
    void applyHidden(Set& s) const;
    struct Locations {
        GLint offset, dither, fade, fadeRange;
    };
    struct ModelMesh {
        gl::Buffer buffer;  // vertices, then the indices from indexOffset
        GLsizei count = 0;  // indices
        std::size_t indexOffset = 0;
        cull::Aabb bounds;
    };
    static void upload(ModelMesh& mm, const std::vector<Vertex>& vertices);
    static Set makeSet(const gen::Instances& instances, glm::dvec3 origin, int lod);
    // dither 0 = distance fades per group; 1 / 2 = the whole set fades in / out at `weight`.
    void drawSet(const Set& s, const cull::Frustum& f, glm::dvec3 renderOrigin, glm::vec3 eye,
                 bool shadowPass, const Locations& loc, int dither, float weight, Only only,
                 Counts& counts) const;

    // [model][lod][0 opaque, 1 cut-out]
    std::array<std::array<std::array<ModelMesh, 2>, gen::kPlantLods>, gen::kModelCount> models_;
    std::unordered_map<std::uint64_t, Set> cells_;
    std::unordered_map<std::uint64_t, Set> leaving_;  // old sets fading out
    Set showcase_;
    gl::VertexArray vao_;  // PackedVertex at binding 0, Instance at binding 1 (divisor 1)
    gl::Buffer unitInstance_;  // one instance: origin, no turn, scale 1
};
