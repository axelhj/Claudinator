#include "instancing.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstddef>

namespace {

std::uint64_t cellKey(grid::CellCoord c) {
    return std::uint64_t(std::uint32_t(c.x)) << 32 | std::uint32_t(c.z);
}

gl::Buffer makeBuffer(const void* data, std::size_t bytes) {
    GLuint id = 0;
    glCreateBuffers(1, &id);
    glNamedBufferStorage(id, static_cast<GLsizeiptr>(bytes), data, 0);
    return gl::Buffer(id);
}

}  // namespace

void Instancing::init() {
    for (int m = 0; m < gen::kModelCount; ++m)
        for (int lod = 0; lod < gen::kPlantLods; ++lod) {
            const std::vector<Vertex> v = gen::plantMesh(gen::Model(m), lod);
            ModelMesh& mm = models_[std::size_t(m)][std::size_t(lod)];
            mm.count = GLsizei(v.size());
            mm.opaque = GLsizei(gen::opaqueCount(v));
            if (v.empty()) continue;
            mm.bounds = cull::bounds(v);
            mm.vertices = makeBuffer(v.data(), v.size() * sizeof(Vertex));
        }

    GLuint id = 0;
    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    struct Attr {
        GLint size;
        GLuint offset;
        GLuint binding;
        bool integer;
    };
    const Attr attrs[] = {{3, offsetof(Vertex, pos), 0, false},
                          {3, offsetof(Vertex, normal), 0, false},
                          {2, offsetof(Vertex, uv), 0, false},
                          {3, offsetof(Vertex, color), 0, false},
                          {1, offsetof(Vertex, material), 0, true},
                          {1, offsetof(Vertex, windowId), 0, true},
                          {4, offsetof(gen::Instance, pos), 1, false},
                          {4, offsetof(gen::Instance, tint), 1, false}};
    for (GLuint a = 0; a < 8; ++a) {
        glEnableVertexArrayAttrib(id, a);
        if (attrs[a].integer)
            glVertexArrayAttribIFormat(id, a, 1, GL_UNSIGNED_INT, attrs[a].offset);
        else
            glVertexArrayAttribFormat(id, a, attrs[a].size, GL_FLOAT, GL_FALSE, attrs[a].offset);
        glVertexArrayAttribBinding(id, a, attrs[a].binding);
    }
    glVertexArrayBindingDivisor(id, 1, 1);
    const gen::Instance unit{glm::vec3(0.0f), 0.0f, glm::vec3(1.0f), 1.0f};
    unitInstance_ = makeBuffer(&unit, sizeof(unit));
}

void Instancing::drawModel(gen::Model m, int lod, const gl::Program& program) const {
    const ModelMesh& mm = models_[std::size_t(m)][std::size_t(lod)];
    if (mm.count == 0) return;
    glUniform1i(glGetUniformLocation(program.get(), "uInstanced"), 1);
    glBindVertexArray(vao_.get());
    glVertexArrayVertexBuffer(vao_.get(), 0, mm.vertices.get(), 0, sizeof(Vertex));
    glVertexArrayVertexBuffer(vao_.get(), 1, unitInstance_.get(), 0, sizeof(gen::Instance));
    glDrawArraysInstanced(GL_TRIANGLES, 0, mm.count, 1);
    glBindVertexArray(0);
}

Instancing::Set Instancing::makeSet(const gen::Instances& instances, glm::dvec3 origin, int lod) {
    Set s;
    s.origin = origin;
    s.lod = lod;
    s.instances.groups = instances.groups;
    if (!instances.empty()) s.buffer = makeBuffer(instances.data.data(), instances.bytes());
    return s;
}

void Instancing::uploadCell(grid::CellCoord cell, int lod, const gen::Instances& instances) {
    if (instances.empty() || lod >= gen::kPlantLods) {
        cells_.erase(cellKey(cell));
        return;
    }
    const glm::dvec2 o = grid::cellOrigin(cell);
    cells_[cellKey(cell)] = makeSet(instances, {o.x, 0.0, o.y}, lod);
}

void Instancing::evictCell(grid::CellCoord cell) { cells_.erase(cellKey(cell)); }

void Instancing::setShowcase(const gen::Instances& instances, glm::dvec3 origin) {
    showcase_ = makeSet(instances, origin, 0);
}

void Instancing::collect(const Set& s, const cull::Frustum& f, glm::dvec3 renderOrigin,
                         glm::vec3 eye, bool shadowPass, std::vector<Draw>& out) const {
    const glm::vec3 offset(s.origin - renderOrigin);
    for (const gen::InstanceGroup& g : s.instances.groups) {
        if (shadowPass && !gen::castsShadow(g.model)) continue;
        const glm::vec3 nearest = glm::clamp(eye, g.lo + offset, g.hi + offset);
        const float d = glm::length(glm::vec2(eye.x - nearest.x, eye.z - nearest.z));
        if (gen::isGrass(g.model) && d > gen::kGrassFar) continue;
        const float nearMesh = shadowPass && gen::hasImpostor(g.model) ? gen::kShadowNear : gen::kPlantNear;
        const int lod = std::max(s.lod, d < nearMesh ? 0 : 1);
        const ModelMesh& mm = models_[std::size_t(g.model)][std::size_t(lod)];
        if (mm.count == 0) continue;
        // Box of every instance: positions grown by the model's reach at the largest scale
        // (yaw turns it, so xz takes the larger of the model's xz extents).
        const glm::vec3 a = glm::abs(mm.bounds.min), b = glm::abs(mm.bounds.max);
        const float r = std::max(std::max(a.x, b.x), std::max(a.z, b.z)) * g.maxScale;
        const cull::Aabb box{g.lo + glm::vec3(-r, mm.bounds.min.y * g.maxScale, -r),
                             g.hi + glm::vec3(r, mm.bounds.max.y * g.maxScale, r)};
        if (!cull::visible(f, box.offset(offset))) continue;
        out.push_back({&s, &g, &mm, offset, d});
    }
}

Instancing::Counts Instancing::draw(const gl::Program& program, const glm::mat4& viewProj,
                                    glm::dvec3 renderOrigin, glm::vec3 eye, bool shadowPass) const {
    Counts counts;
    const cull::Frustum f = cull::frustum(viewProj);
    const GLint offsetLoc = glGetUniformLocation(program.get(), "uOffset");
    const GLint instancedLoc = glGetUniformLocation(program.get(), "uInstanced");
    glUniform1i(instancedLoc, 1);
    glBindVertexArray(vao_.get());
    std::vector<Draw> draws;
    collect(showcase_, f, renderOrigin, eye, shadowPass, draws);
    for (const auto& [key, s] : cells_) collect(s, f, renderOrigin, eye, shadowPass, draws);
    std::sort(draws.begin(), draws.end(), [](const Draw& a, const Draw& b) { return a.distance < b.distance; });
    for (const bool cutout : {false, true}) {
        const Set* bound = nullptr;
        for (const Draw& d : draws) {
            const GLint first = cutout ? d.mesh->opaque : 0;
            const GLsizei n = cutout ? d.mesh->count - d.mesh->opaque : d.mesh->opaque;
            if (n == 0) continue;
            if (d.set != bound) {
                glUniform3fv(offsetLoc, 1, glm::value_ptr(d.offset));
                glVertexArrayVertexBuffer(vao_.get(), 1, d.set->buffer.get(), 0, sizeof(gen::Instance));
                bound = d.set;
            }
            glVertexArrayVertexBuffer(vao_.get(), 0, d.mesh->vertices.get(), 0, sizeof(Vertex));
            glDrawArraysInstancedBaseInstance(GL_TRIANGLES, first, n, GLsizei(d.group->count), d.group->first);
        }
    }
    for (const Draw& d : draws) {
        counts.instances += d.group->count;
        counts.triangles += (long long)(d.mesh->count / 3) * d.group->count;
    }
    glUniform1i(instancedLoc, 0);
    return counts;
}
