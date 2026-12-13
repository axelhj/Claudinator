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
    g.groundPatch = std::make_unique<terrain::GroundPatch>(mesh);
    g.ground = std::make_shared<terrain::GroundSurface>(g.groundPatch->mesh);
    g.indexOffset = mesh.vertices.size() * sizeof(PackedVertex);
    GLuint id = 0;
    glCreateBuffers(1, &id);
    g.buffer = gl::Buffer(id);
    glNamedBufferStorage(id, GLsizeiptr(mesh.bytes()), nullptr, GL_DYNAMIC_STORAGE_BIT);
    if (fill) uploadRange(g, mesh, 0, mesh.bytes());
    return g;
}

std::size_t morphGpuGround(GpuMesh& mesh, const terrain::GroundSource& from, const terrain::GroundSource& to) {
    if (!mesh.groundPatch || mesh.groundPatch->mesh.empty()) return 0;
    auto ground = mesh.groundPatch->mesh;
    terrain::morphGround(ground, mesh.origin, from.surface.get(), from.origin, from.weight);
    if (to.surface) {
        const terrain::GroundSurface original(ground);
        const auto relative = mesh.origin - to.origin;
        for (auto& vertex : ground.vertices) {
            const auto point = glm::dvec2(vertex.pos.x, vertex.pos.z) + glm::dvec2(relative.x, relative.z);
            if (const auto height = to.surface->height(glm::vec2(point), to.weight))
                vertex.pos.y = *height - float(relative.y) + vertex.pos.y -
                               original.height({vertex.pos.x, vertex.pos.z}).value_or(vertex.pos.y);
        }
    }
    mesh.ground = std::make_shared<terrain::GroundSurface>(ground, true);
    for (const auto& vertex : ground.vertices) {
        mesh.bounds.min.y = std::min({mesh.bounds.min.y, vertex.pos.y, std::bit_cast<float>(vertex.windowId)});
        mesh.bounds.max.y = std::max({mesh.bounds.max.y, vertex.pos.y, std::bit_cast<float>(vertex.windowId)});
    }
    const auto& indices = mesh.groundPatch->gpuIndices;
    for (std::size_t first = 0; first < indices.size();) {
        std::size_t end = first + 1;
        while (end < indices.size() && indices[end] == indices[end - 1] + 1) ++end;
        glNamedBufferSubData(mesh.buffer.get(), GLintptr(indices[first] * sizeof(PackedVertex)),
                             GLsizeiptr((end - first) * sizeof(PackedVertex)), ground.vertices.data() + first);
        first = end;
    }
    return ground.vertices.size() * sizeof(PackedVertex);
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

void CellMeshes::evict(grid::CellCoord cell, Instancing& plants, double now, terrain::GroundSource target) {
    std::erase_if(queue_, [cell](const Queued& q) { return q.cell == cell; });
    const auto key = grid::key(cell);
    if (const auto it = cells_.find(key); it != cells_.end()) {
        auto& mesh = it->second;
        if (target.surface && mesh.groundPatch && !mesh.groundPatch->mesh.empty()) {
            const float weight = mesh.fadeWeight(now);
            retiring_.erase(key);
            retiring_.emplace(key, Retiring{std::move(mesh), std::move(target), weight});
        }
        cells_.erase(it);
    }
    leaving_.erase(key);
    plants.evictCell(cell, now);
}

std::size_t CellMeshes::install(Queued& q, Instancing& plants, double now, const GroundLookup& farGround) {
    const std::uint64_t key = grid::key(q.cell);
    const int lod = q.mesh.lod;
    const auto it = cells_.find(key);
    const bool had = it != cells_.end();
    const auto retired = retiring_.find(key);
    const auto source = had ? terrain::GroundSource{it->second.ground, it->second.origin, it->second.fadeWeight(now)}
        : retired != retiring_.end() ? terrain::GroundSource{retired->second.mesh.ground, retired->second.mesh.origin, retired->second.weight(now)}
        : farGround ? farGround(q.mesh.origin) : terrain::GroundSource{};
    const auto morphBytes = morphGpuGround(q.mesh, source);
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
    return morphBytes;
}

std::size_t CellMeshes::stream(std::size_t budget, Instancing& plants, double now, glm::dvec2 camera,
                                const GroundLookup& farGround) {
    std::size_t uploaded = 0;
    for (auto& [key, retired] : retiring_) {
        if (!retired.pending) continue;
        const auto bytes = retired.mesh.groundPatch->mesh.vertices.size() * sizeof(PackedVertex);
        if (budget == 0 || (uploaded > 0 && bytes > budget)) continue;
        auto target = farGround ? farGround(retired.mesh.origin) : retired.target;
        if (!target.surface) target = retired.target;
        target.weight = 1.0f;
        const auto patched = morphGpuGround(retired.mesh,
            {retired.mesh.ground, retired.mesh.origin, retired.initialWeight}, target);
        budget -= std::min(budget, patched);
        uploaded += patched;
        retired.mesh.fadeStart = now;
        retired.pending = false;
    }
    std::erase_if(retiring_, [now](const auto& entry) {
        return !entry.second.pending && now - entry.second.mesh.fadeStart >= 0.65;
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
        const std::size_t patch = q.mesh.groundPatch ? q.mesh.groundPatch->mesh.vertices.size() * sizeof(PackedVertex) : 0;
        if (patch > 0 && (budget == 0 || (uploaded > 0 && patch > budget))) return false;
        const auto patched = install(q, plants, now, farGround);
        budget -= std::min(budget, patched);
        uploaded += patched + q.plants.bytes();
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
