#include "cell_meshes.hpp"

#include <algorithm>
#include <utility>

namespace {

                                                                                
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

}              

float GpuMesh::fadeWeight(double now) const {
    const double progress = std::clamp((now - fadeStart) / kLodFadeSeconds, 0.0, 1.0);
    return replacesFar ? float(farMask(now)) / 255.0f : float(progress);
}

std::uint8_t GpuMesh::farMask(double now) const {
    if (!replacesFar || fadeStart < 0.0) return 255;
    return std::uint8_t(std::clamp((now - fadeStart) / kLodFadeSeconds, 0.0, 1.0) * 255.0);
}

GpuMesh makeGpuMesh(const pack::Mesh& mesh, glm::dvec3 origin, int lod, bool fill) {
    GpuMesh g;
    g.count = static_cast<GLsizei>(mesh.indices.size());
    g.opaqueCount = static_cast<GLsizei>(mesh.opaqueIndices);
    g.origin = origin;
    g.lod = lod;
    if (mesh.empty()) return g;
    g.bounds = cull::bounds(mesh.vertices);
    g.groundIndices = GLsizei(std::count_if(mesh.indices.begin(), mesh.indices.end(), [&](std::uint32_t i) {
        return (mesh.vertices[i].normalMaterial >> 24) == std::uint32_t(Material::Ground);
    }));
    g.indexOffset = mesh.vertices.size() * sizeof(PackedVertex);
    GLuint id = 0;
    glCreateBuffers(1, &id);
    g.buffer = gl::Buffer(id);
    glNamedBufferStorage(id, GLsizeiptr(mesh.bytes()), nullptr, GL_DYNAMIC_STORAGE_BIT);
    if (fill) uploadRange(g, mesh, 0, mesh.bytes());
    return g;
}

void CellMeshes::upload(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar) {
                                                                       
    std::erase_if(queue_, [&](const Queued& q) {
        if (q.cell != cell) return false;
        replacesFar = replacesFar || q.mesh.replacesFar;
        return true;
    });
    const glm::dvec2 o = grid::cellOrigin(cell);
    GpuMesh g = makeGpuMesh(mesh, {o.x, 0.0, o.y}, lod, false);
    g.replacesFar = replacesFar;
    queue_.push_back({cell, std::move(mesh), std::move(plants), std::move(g), 0});
}

void CellMeshes::evict(grid::CellCoord cell, Instancing& plants, double now, bool farReady) {
    std::erase_if(queue_, [cell](const Queued& q) { return q.cell == cell; });
    const auto key = grid::key(cell);
    if (const auto it = cells_.find(key); it != cells_.end()) {
        auto& mesh = it->second;
        if (mesh.groundIndices && !farReady) {
            retiring_.erase(key);
            retiring_.emplace(key, std::move(mesh));
        }
        cells_.erase(it);
    }
    leaving_.erase(key);
    plants.evictCell(cell, now);
}

void CellMeshes::install(Queued& q, Instancing& plants, double now) {
    const std::uint64_t key = grid::key(q.cell);
    const int lod = q.mesh.lod;
    const auto it = cells_.find(key);
    const bool had = it != cells_.end();
    const auto retired = retiring_.find(key);
    const bool replacingRetirement = retired != retiring_.end();
    retiring_.erase(key);
    leaving_.erase(key);
    if (had && it->second.count > 0) {
        it->second.fadeStart = now;
        leaving_[key] = std::move(it->second);
        q.mesh.replacesFar = false;
        q.mesh.fadeStart = now;
    } else if ((q.mesh.replacesFar || replacingRetirement) && q.mesh.count > 0) {
        q.mesh.replacesFar = true;
        q.mesh.fadeStart = now;
    }
    const bool fade = had || q.mesh.replacesFar;
    cells_[key] = std::move(q.mesh);
    plants.uploadCell(q.cell, lod, q.plants, now, fade);
}

std::size_t CellMeshes::stream(std::size_t budget, Instancing& plants, double now, glm::dvec2 camera,
                                const GroundLookup& farGround) {
    std::size_t uploaded = 0;
    // Keep retired ground drawable until its GPU-resident replacement exists.
    std::erase_if(retiring_, [&](const auto& entry) {
        const auto& retired = entry.second;
        const auto o = retired.origin;
        return (farGround && farGround(o)) ||
               glm::distance(camera, glm::dvec2(o.x, o.z)) > 12000.0;
    });
    const auto distance = [&](grid::CellCoord c) {
        const glm::dvec2 lo = grid::cellOrigin(c);
        const glm::dvec2 delta = glm::clamp(camera, lo, lo + grid::kCellSize) - camera;
        return glm::dot(delta, delta);
    };
    std::stable_sort(queue_.begin(), queue_.end(), [&](const Queued& a, const Queued& b) {
        return distance(a.cell) < distance(b.cell);
    });
    std::erase_if(queue_, [&](Queued& q) {
        const std::size_t total = q.data.bytes();
        if (q.done < total) {
            if (budget == 0) return false;
            const std::size_t to = q.done + std::min(budget, total - q.done);
            uploadRange(q.mesh, q.data, q.done, to);
            budget -= to - q.done;
            uploaded += to - q.done;
            q.done = to;
            if (q.done < total) return false;
        }
        const auto old = cells_.find(grid::key(q.cell));
                                                                               
        if (old != cells_.end() && old->second.fadeStart >= 0.0 &&
            now - old->second.fadeStart < kLodFadeSeconds) return false;
        install(q, plants, now);
        uploaded += q.plants.bytes();
        return true;
    });

    std::erase_if(leaving_, [now](const auto& kv) { return now - kv.second.fadeStart >= kLodFadeSeconds; });
    fading_ = !leaving_.empty() || !retiring_.empty();
    for (auto& [key, m] : cells_) {
        if (m.fadeStart >= 0.0 && now - m.fadeStart >= kLodFadeSeconds) m.fadeStart = -1.0;
        fading_ = fading_ || m.fadeStart >= 0.0;
    }
    fading_ = plants.updateFades(now) || fading_;
    return uploaded;
}
