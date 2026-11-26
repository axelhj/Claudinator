#include "cell_meshes.hpp"

#include <algorithm>
#include <utility>

namespace {

std::uint64_t cellKey(grid::CellCoord c) {
    return std::uint64_t(std::uint32_t(c.x)) << 32 | std::uint32_t(c.z);
}

// Uploads bytes [from, to) of the mesh's buffer image (vertices, then indices).
void uploadRange(const GpuMesh& g, const pack::Mesh& m, std::size_t from, std::size_t to) {
    const auto* v = reinterpret_cast<const unsigned char*>(m.vertices.data());
    const auto* i = reinterpret_cast<const unsigned char*>(m.indices.data());
    const std::size_t split = g.indexOffset;
    if (from < split) {
        const std::size_t end = std::min(to, split);
        glNamedBufferSubData(g.buffer.get(), GLintptr(from), GLsizeiptr(end - from), v + from);
        from = end;
    }
    if (from < to)
        glNamedBufferSubData(g.buffer.get(), GLintptr(from), GLsizeiptr(to - from), i + (from - split));
}

}  // namespace

GpuMesh makeGpuMesh(const pack::Mesh& mesh, glm::dvec3 origin, int lod, bool fill) {
    GpuMesh g;
    g.count = static_cast<GLsizei>(mesh.indices.size());
    g.origin = origin;
    g.lod = lod;
    if (mesh.empty()) return g;
    g.bounds = cull::bounds(mesh.vertices);
    g.indexOffset = mesh.vertices.size() * sizeof(PackedVertex);
    GLuint id = 0;
    glCreateBuffers(1, &id);
    g.buffer = gl::Buffer(id);
    glNamedBufferStorage(id, GLsizeiptr(mesh.bytes()), nullptr, GL_DYNAMIC_STORAGE_BIT);
    if (fill) uploadRange(g, mesh, 0, mesh.bytes());
    return g;
}

void CellMeshes::upload(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants) {
    std::erase_if(queue_, [cell](const Queued& q) { return q.cell == cell; });  // superseded
    const glm::dvec2 o = grid::cellOrigin(cell);
    GpuMesh g = makeGpuMesh(mesh, {o.x, 0.0, o.y}, lod, false);
    queue_.push_back({cell, std::move(mesh), std::move(plants), std::move(g), 0});
}

void CellMeshes::evict(grid::CellCoord cell, Instancing& plants) {
    std::erase_if(queue_, [cell](const Queued& q) { return q.cell == cell; });
    cells_.erase(cellKey(cell));
    leaving_.erase(cellKey(cell));
    plants.evictCell(cell);
}

void CellMeshes::install(Queued& q, Instancing& plants, double now) {
    const std::uint64_t key = cellKey(q.cell);
    const int lod = q.mesh.lod;
    const auto it = cells_.find(key);
    const bool had = it != cells_.end();
    leaving_.erase(key);
    if (had && it->second.count > 0) {
        it->second.fadeStart = now;
        leaving_[key] = std::move(it->second);
        q.mesh.fadeStart = now;
    }
    cells_[key] = std::move(q.mesh);
    plants.uploadCell(q.cell, lod, q.plants, now, had);
}

void CellMeshes::stream(std::size_t budget, Instancing& plants, double now) {
    std::size_t n = 0;  // queued meshes completed this frame (a prefix of the queue)
    for (; n < queue_.size(); ++n) {
        Queued& q = queue_[n];
        const std::size_t total = q.data.bytes();
        if (q.done < total) {
            if (budget == 0) break;
            const std::size_t to = q.done + std::min(budget, total - q.done);
            uploadRange(q.mesh, q.data, q.done, to);
            budget -= to - q.done;
            q.done = to;
            if (q.done < total) break;
        }
        install(q, plants, now);
    }
    queue_.erase(queue_.begin(), queue_.begin() + std::ptrdiff_t(n));

    std::erase_if(leaving_, [now](const auto& kv) { return now - kv.second.fadeStart >= kLodFadeSeconds; });
    fading_ = !leaving_.empty();
    for (auto& [key, m] : cells_)
        if (m.fadeStart >= 0.0 && now - m.fadeStart >= kLodFadeSeconds) m.fadeStart = -1.0;
    fading_ = plants.updateFades(now) || fading_;
}
