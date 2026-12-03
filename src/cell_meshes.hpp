// GPU meshes of the streamed cells (GL). A mesh handed over by World is queued: its buffer is
// allocated at once and filled at most `budget` bytes per frame (glNamedBufferSubData), so a
// 15 MB LOD 0 cell takes a few frames instead of one long one. Only a complete mesh replaces the
// cell's old one, which then stays for kLodFadeSeconds as `leaving` (the renderer dithers from
// it to the new one). The cell's plants go to Instancing at the same moment.
#pragma once

#include "cull.hpp"
#include "gen/plants.hpp"
#include "gl.hpp"
#include "grid.hpp"
#include "instancing.hpp"
#include "vertex_pack.hpp"

#include <functional>

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

struct GpuMesh {
    gl::Buffer buffer;  // vertices, then the indices from indexOffset
    GLsizei opaqueCount = 0;
    GLsizei count = 0;  // indices
    std::size_t indexOffset = 0;
    glm::dvec3 origin{0.0};  // world position of the mesh's local origin
    cull::Aabb bounds;       // mesh-local
    int lod = 0;
    double fadeStart = -1.0;  // fading in (cells) or out (leaving) since; < 0 = not
    bool replacesFar = false;
    float fadeWeight(double now) const;
    std::uint8_t farMask(double now) const;
};
// Allocates the buffer; `fill` also uploads the data (otherwise CellMeshes streams it).
GpuMesh makeGpuMesh(const pack::Mesh& mesh, glm::dvec3 origin, int lod, bool fill);

class CellMeshes {
public:
    void upload(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar);
    void evict(grid::CellCoord cell, Instancing& plants);
    // Uploads up to `budget` bytes of queued meshes in order. Complete meshes replace
    // the old ones once the initial fade from far coverage finishes. `now` is the fade clock.
    using TargetLod = std::function<int(grid::CellCoord)>;
    void stream(std::size_t budget, Instancing& plants, double now, const TargetLod& target);
    bool fading() const { return fading_; }
    bool busy() const { return !queue_.empty() || fading_; }  // shots wait for this
    int queued() const { return int(queue_.size()); }

    const std::unordered_map<std::uint64_t, GpuMesh>& cells() const { return cells_; }
    const std::unordered_map<std::uint64_t, GpuMesh>& leaving() const { return leaving_; }

private:
    struct Queued {
        grid::CellCoord cell;
        pack::Mesh data;
        gen::Instances plants;
        GpuMesh mesh;
        std::size_t done = 0;  // bytes uploaded
    };
    void install(Queued& q, Instancing& plants, double now);

    std::unordered_map<std::uint64_t, GpuMesh> cells_;
    std::unordered_map<std::uint64_t, GpuMesh> leaving_;  // replaced meshes, fading out
    std::vector<Queued> queue_;
    bool fading_ = false;
};
