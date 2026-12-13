#include "instancing.hpp"

#include "gen/car.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

namespace {

float nearTreeBand(float distance) { return std::min(14.f, distance * .30f); }

gl::Buffer makeBuffer(const void* data, std::size_t bytes, GLbitfield flags = 0) {
    GLuint id = 0;
    glCreateBuffers(1, &id);
    glNamedBufferStorage(id, static_cast<GLsizeiptr>(bytes), data, flags);
    return gl::Buffer(id);
}

}              

void setPackedVertexFormat(GLuint vao) {
    glEnableVertexArrayAttrib(vao, 0);
    glVertexArrayAttribFormat(vao, 0, 3, GL_FLOAT, GL_FALSE, offsetof(PackedVertex, pos));
    glEnableVertexArrayAttrib(vao, 1);
    glVertexArrayAttribIFormat(vao, 1, 1, GL_UNSIGNED_INT, offsetof(PackedVertex, normalMaterial));
    glEnableVertexArrayAttrib(vao, 2);
    glVertexArrayAttribFormat(vao, 2, 2, GL_FLOAT, GL_FALSE, offsetof(PackedVertex, uv));
    glEnableVertexArrayAttrib(vao, 3);
    glVertexArrayAttribFormat(vao, 3, 3, GL_UNSIGNED_INT_10F_11F_11F_REV, GL_FALSE,
                              offsetof(PackedVertex, color));
    glEnableVertexArrayAttrib(vao, 5);
    glVertexArrayAttribIFormat(vao, 5, 1, GL_UNSIGNED_INT, offsetof(PackedVertex, windowId));
    for (GLuint a : {0u, 1u, 2u, 3u, 5u}) glVertexArrayAttribBinding(vao, a, 0);
}

void Instancing::upload(ModelMesh& mm, const std::vector<Vertex>& vertices) {
    const pack::Mesh mesh = pack::indexed(vertices);
    mm.count = GLsizei(mesh.indices.size());
    if (mesh.empty()) return;
    mm.bounds = cull::bounds(mesh.vertices);
    mm.indexOffset = mesh.vertices.size() * sizeof(PackedVertex);
    std::vector<unsigned char> bytes(mesh.bytes());
    std::memcpy(bytes.data(), mesh.vertices.data(), mm.indexOffset);
    std::memcpy(bytes.data() + mm.indexOffset, mesh.indices.data(), bytes.size() - mm.indexOffset);
    mm.buffer = makeBuffer(bytes.data(), bytes.size());
}

void Instancing::init() {
    for (int m = 0; m < gen::kModelCount; ++m)
        for (int lod = 0; lod < gen::kPlantLods; ++lod) {
            std::vector<Vertex> parts[kParts];
            for (const Vertex& v : gen::plantMesh(gen::Model(m), lod))
                parts[v.material == std::uint32_t(Material::CarGlass) ? 2 : gen::isCutout(v) ? 1 : 0].push_back(v);
            for (int part = 0; part < kParts; ++part)
                upload(models_[std::size_t(m)][std::size_t(lod)][std::size_t(part)], parts[part]);
        }

    GLuint id = 0;
    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    setPackedVertexFormat(id);
    for (GLuint a : {6u, 7u}) {                                           
        glEnableVertexArrayAttrib(id, a);
        glVertexArrayAttribFormat(id, a, 4, GL_FLOAT, GL_FALSE,
                                  a == 6 ? offsetof(gen::Instance, pos) : offsetof(gen::Instance, tint));
        glVertexArrayAttribBinding(id, a, 1);
    }
    glVertexArrayBindingDivisor(id, 1, 1);
    const gen::Instance unit{glm::vec3(0.0f), 0.0f, glm::vec3(1.0f), 1.0f};
    unitInstance_ = makeBuffer(&unit, sizeof(unit));
}

void Instancing::drawModel(gen::Model m, int lod, const gl::Program& program) const {
    glUniform1i(glGetUniformLocation(program.get(), "uInstanced"), 1);
    glBindVertexArray(vao_.get());
    glVertexArrayVertexBuffer(vao_.get(), 1, unitInstance_.get(), 0, sizeof(gen::Instance));
    for (const ModelMesh& mm : models_[std::size_t(m)][std::size_t(lod)]) {
        if (mm.count == 0) continue;
        glVertexArrayVertexBuffer(vao_.get(), 0, mm.buffer.get(), 0, sizeof(PackedVertex));
        glVertexArrayElementBuffer(vao_.get(), mm.buffer.get());
        glDrawElementsInstanced(GL_TRIANGLES, mm.count, GL_UNSIGNED_INT,
                                reinterpret_cast<const void*>(mm.indexOffset), 1);
    }
    glBindVertexArray(0);
}

Instancing::Set Instancing::makeSet(const gen::Instances& instances, glm::dvec3 origin, int lod) {
    Set s;
    s.origin = origin;
    s.lod = lod;
    s.instances.groups = instances.groups;
    for (const auto& g : instances.groups) {
        for (const auto& lodMeshes : models_[std::size_t(g.model)]) for (const auto& mesh : lodMeshes) {
            if (!mesh.count) continue;
            const auto extent = glm::max(glm::abs(mesh.bounds.min), glm::abs(mesh.bounds.max)) * g.maxScale;
            const float radius = glm::length(glm::vec2(extent.x, extent.z)) + 2.0f;
            const glm::vec3 pad(radius, extent.y + 2.0f, radius);
            s.bounds.min = glm::min(s.bounds.min, g.lo - pad);
            s.bounds.max = glm::max(s.bounds.max, g.hi + pad);
        }
    }
    if (!instances.empty())
        s.buffer = makeBuffer(instances.data.data(), instances.bytes(), GL_DYNAMIC_STORAGE_BIT);
    for (const gen::InstanceGroup& g : instances.groups)
        if (gen::isCar(g.model))
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i) s.cars.push_back({i, instances.data[i]});
    return s;
}

void Instancing::uploadCell(grid::CellCoord cell, int lod, const gen::Instances& instances,
                            double now, bool fade) {
    const std::uint64_t key = grid::key(cell);
    const bool has = !instances.empty() && lod < gen::kPlantLods;
    const auto it = cells_.find(key);
    double inheritedFade = it != cells_.end() ? it->second.fadeStart : now;
    if (it == cells_.end()) {
        if (const auto old = leaving_.find(key); old != leaving_.end()) {
            const float remaining = old->second.initialOpacity *
                float(1.0 - std::clamp((now - old->second.fadeStart) / kLodFadeSeconds, 0.0, 1.0));
            inheritedFade = now - remaining * kLodFadeSeconds;
        }
    }
    leaving_.erase(key);
    if (it != cells_.end()) {
        if (fade && !has) {
            it->second.initialOpacity = it->second.fadeStart < 0.0 ? 1.0f :
                float(std::clamp((now - it->second.fadeStart) / kLodFadeSeconds, 0.0, 1.0));
            it->second.fadeStart = now;
            leaving_[key] = std::move(it->second);
        }
        cells_.erase(it);
    }
    if (!has) return;
    const glm::dvec2 o = grid::cellOrigin(cell);
    Set& s = cells_[key] = makeSet(instances, {o.x, 0.0, o.y}, lod);
    s.fadeStart = inheritedFade;
    applyHidden(s);
}

void Instancing::evictCell(grid::CellCoord cell, double now) {
    const auto key = grid::key(cell);
    if (const auto it = cells_.find(key); it != cells_.end()) {
        auto& set = it->second;
        set.initialOpacity = set.fadeStart < 0.0 ? 1.0f :
            float(std::clamp((now - set.fadeStart) / kLodFadeSeconds, 0.0, 1.0));
        set.fadeStart = now;
        leaving_[key] = std::move(set);
        cells_.erase(it);
    }
}

bool Instancing::updateFades(double now) {
    std::erase_if(leaving_, [now](const auto& kv) { return now - kv.second.fadeStart >= kLodFadeSeconds; });
    bool fading = !leaving_.empty();
    for (auto& [key, s] : cells_) {
        if (s.fadeStart >= 0.0 && now - s.fadeStart >= kLodFadeSeconds) s.fadeStart = -1.0;
        fading = fading || s.fadeStart >= 0.0;
    }
    return fading;
}

void Instancing::applyHidden(Set& s) const {
    for (auto& [index, made] : s.cars) {
        const glm::dvec3 at = s.origin + glm::dvec3(made.pos);
        bool hide = false;
        for (const glm::dvec3& h : hidden_) hide = hide || glm::distance(at, h) < 0.1;
        const float scale = hide ? 0.0f : made.scale;
        glNamedBufferSubData(s.buffer.get(), GLintptr(index * sizeof(gen::Instance) + offsetof(gen::Instance, scale)),
                             sizeof(float), &scale);
    }
}

void Instancing::setHiddenCars(const std::vector<glm::dvec3>& slots) {
    if (slots == hidden_) return;
    hidden_ = slots;
    for (auto& [key, s] : cells_) applyHidden(s);
    for (auto& [key, s] : leaving_) applyHidden(s);
}

void Instancing::drawSet(const Set& s, const cull::Frustum& f, glm::dvec3 renderOrigin,
                         glm::vec3 eye, bool shadowPass, const Locations& loc, int fadeMode,
                         float weight, Only only, int phase, Counts& counts) const {
    if (s.instances.groups.empty()) return;
    const glm::vec3 offset(s.origin - renderOrigin);
    if (!cull::visible(f, s.bounds.offset(offset))) return;
    bool bound = false;
    for (const gen::InstanceGroup& g : s.instances.groups) {
        if (only == Only::Glass && !gen::isCar(g.model)) continue;
        if (shadowPass && !gen::castsShadow(g.model)) continue;
                                                                          
        const glm::vec2 e(eye.x, eye.z), lo(g.lo.x + offset.x, g.lo.z + offset.z),
            hi(g.hi.x + offset.x, g.hi.z + offset.z);
        const float d = glm::length(e - glm::clamp(e, lo, hi));
        const float far = glm::length(glm::max(glm::abs(e - lo), glm::abs(e - hi)));
        const bool crop = g.model == gen::Model::CropStalks || g.model == gen::Model::CropHead;
        const bool shrub = g.model >= gen::Model::BushA && g.model <= gen::Model::PalmettoB;
        if (gen::isGrass(g.model) && d > (crop ? 250.0f : gen::kGrassFar)) continue;
        if (shrub && d > 450.0f) continue;
        const bool tree = gen::hasImpostor(g.model);
        const float cellOpacity = s.initialOpacity * (fadeMode == 1 ? weight : fadeMode == 2 ? 1.0f - weight : 1.0f);
        const bool grassTuft = g.model == gen::Model::GrassA || g.model == gen::Model::GrassB;
        if (shadowPass && tree && d > 1000.0f) continue;
        if (tree && !shadowPass && glm::distance(eye, glm::clamp(eye, g.lo + offset, g.hi + offset)) >= gen::kTreeCanopyEnd)
            continue;
        const float nearBand = grassTuft ? 2.0f : shadowPass ? gen::kShadowFade : tree ? nearTreeBand(treeNear_) : gen::kPlantFade;
        const float nearMesh = grassTuft ? 10.0f : tree ? (shadowPass ? gen::kShadowNear : treeNear_) : gen::kPlantNear;
        const bool thinTrees = tree && !shadowPass;
        const float farBand = thinTrees ? std::min(28.f, treeFar_ * .09f) : nearBand;
                                                                                        
                                                                                  
        const bool wantNear = !(shadowPass && tree) && (tree || s.lod == 0) && d < nearMesh + nearBand;
        const bool wantCoarse = (!tree && s.lod >= 2) || (thinTrees && far > treeFar_ - farBand);
        const bool wantMid = (tree || s.lod < 2) && ((!tree && s.lod > 0) || far > nearMesh - nearBand || (shadowPass && tree)) &&
                             (!thinTrees || d < treeFar_ + farBand);
        const bool crossNear = wantNear && wantMid, crossFar = wantMid && wantCoarse;
        for (int k = 0; k < kParts * gen::kPlantLods; ++k) {
            const int lod = k / kParts, part = k % kParts;                                               
            if (!(lod == 0 ? wantNear : lod == 1 ? wantMid : wantCoarse)) continue;
            const ModelMesh& mm = models_[std::size_t(g.model)][std::size_t(lod)][std::size_t(part)];
            if (mm.count == 0) continue;
                                                                                               
                                                                                
            const glm::vec3 a = glm::abs(mm.bounds.min), b = glm::abs(mm.bounds.max);
            const float r = std::max(std::max(a.x, b.x), std::max(a.z, b.z)) * g.maxScale;
            const cull::Aabb box{g.lo + glm::vec3(-r, mm.bounds.min.y * g.maxScale, -r),
                                 g.hi + glm::vec3(r, mm.bounds.max.y * g.maxScale, r)};
            if (!cull::visible(f, box.offset(offset))) continue;
            const int mode = crossNear && crossFar ? (lod == 1 ? 5 : lod == 0 ? 1 : 2) : crossNear ? 1 + lod : crossFar ? lod : 0;
            if (phase >= 0 && (tree || grassTuft)) {
                // Binary leaf masks resolve in the opaque pass. Only fading representations
                // contribute to these layers. Impostors also crossfade side and top views.
                const bool atlas = tree && lod == 2;
                const int first = mode == 2 || (mode == 0 && fadeMode == 2) ? 1 : 0;
                if (atlas && mode == 0 && cellOpacity >= .999f) {
                    const auto bounds = box.offset(offset);
                    const float rise = std::max(eye.y - bounds.min.y, 0.0f);
                    const float run = std::max(d - 1.42f * r, 0.0f);
                    const auto extent = glm::max(glm::abs(eye - bounds.min), glm::abs(eye - bounds.max));
                    // Below the side/top blend and before the canopy fade, the atlas is opaque.
                    if (3.0f * rise * rise <= run * run && glm::dot(extent, extent) < 1200.f * 1200.f) continue;
                }
                if (phase < first || phase > first + int(atlas || mode == 5) ||
                    (!atlas && mode == 0 && cellOpacity >= .999f)) continue;
            }
            const bool solid = !shadowPass && mode == 0 && part == 0 && cellOpacity >= .999f;
            const bool glass = part == 2;
            if ((shadowPass && glass) || (only == Only::Solid && !solid) ||
                (only == Only::Cutout && (solid || glass)) || (only == Only::Glass && !glass)) continue;
            if (phase >= 0 && !tree && !grassTuft && mode == 0 && cellOpacity >= .999f && !glass) continue;
            if (phase > 0 && !tree && mode == 0 && fadeMode != 2) continue;
            if (!bound) {
                glUniform3fv(loc.offset, 1, glm::value_ptr(offset));
                glVertexArrayVertexBuffer(vao_.get(), 1, s.buffer.get(), 0, sizeof(gen::Instance));
                bound = true;
            }
            glUniform2f(loc.visibility, shrub ? 320.0f : 0.0f, shrub ? 450.0f : 0.0f);
            glUniform1i(loc.transitionSide, fadeMode == 2 ? 1 : fadeMode == 1 ? 0 : -1);
            glUniform1f(loc.cellOpacity, cellOpacity);
            glUniform1i(loc.midTree, tree && lod == 1);
            glUniform1i(loc.fadeMode, mode);
            glUniform1f(loc.fade, weight);
            const bool farEdge = crossFar && !(crossNear && lod == 0);
            const float edge = farEdge ? treeFar_ : nearMesh, band = farEdge ? farBand : nearBand;
            glUniform2f(loc.fadeRange, edge - band, mode == 0 ? 0.0f : edge + band);
            glVertexArrayVertexBuffer(vao_.get(), 0, mm.buffer.get(), 0, sizeof(PackedVertex));
            glVertexArrayElementBuffer(vao_.get(), mm.buffer.get());
            glDrawElementsInstancedBaseInstance(GL_TRIANGLES, mm.count, GL_UNSIGNED_INT,
                                                reinterpret_cast<const void*>(mm.indexOffset),
                                                GLsizei(g.count), g.first);
            counts.instances += g.count;
            counts.triangles += (long long)(mm.count / 3) * g.count;
        }
    }
}

Instancing::Counts Instancing::draw(const gl::Program& program, const glm::mat4& viewProj,
                                    glm::dvec3 renderOrigin, glm::vec3 eye, bool shadowPass,
                                    double now, Only only, int phase) const {
    Counts counts;
    const cull::Frustum f = cull::frustum(viewProj);
    const GLuint p = program.get();
    const Locations loc{glGetUniformLocation(p, "uOffset"), glGetUniformLocation(p, "uFadeMode"),
                        glGetUniformLocation(p, "uFade"), glGetUniformLocation(p, "uFadeRange"),
                        glGetUniformLocation(p, "uPlantVisibility"), glGetUniformLocation(p, "uMidTree"),
                        glGetUniformLocation(p, "uCellOpacity"), glGetUniformLocation(p, "uTransitionSide")};
    const GLint instancedLoc = glGetUniformLocation(p, "uInstanced");
    glUniform1i(instancedLoc, 1);
    glUniform2f(glGetUniformLocation(p, "uNearTreeFade"), treeNear_ - nearTreeBand(treeNear_), treeNear_ + nearTreeBand(treeNear_));
    const std::size_t bends = std::min(bends_.size(), kBends);
    const GLint bendCount = glGetUniformLocation(p, "uBendCount");
    for (std::size_t i = 0; i < bends; ++i) {
        const glm::vec3 at(bends_[i].base - renderOrigin);
        glUniform4f(glGetUniformLocation(p, ("uBendAt[" + std::to_string(i) + "]").c_str()), at.x, at.y, at.z, bends_[i].height);
        glUniform2f(glGetUniformLocation(p, ("uBendBy[" + std::to_string(i) + "]").c_str()), bends_[i].by.x, bends_[i].by.y);
    }
    glUniform1i(bendCount, GLint(bends));
    glBindVertexArray(vao_.get());
    auto weight = [now](const Set& s) {
        return float(std::clamp((now - s.fadeStart) / kLodFadeSeconds, 0.0, 1.0));
    };
    for (const auto& [key, s] : cells_) {
        const bool fading = s.fadeStart >= 0.0;
        drawSet(s, f, renderOrigin, eye, shadowPass, loc, fading ? 1 : 0, fading ? weight(s) : 1.0f, only, phase, counts);
    }
    for (const auto& [key, s] : leaving_)
        drawSet(s, f, renderOrigin, eye, shadowPass, loc, 2, weight(s), only, phase, counts);
    glUniform1i(instancedLoc, 0);
    glUniform1i(bendCount, 0);
    glUniform1i(loc.fadeMode, 0);
    glUniform1i(loc.midTree, 0);
    glUniform1f(loc.cellOpacity, 1.0f);
    glUniform1i(loc.transitionSide, -1);
    glUniform2f(loc.visibility, 0, 0);
    glUniform2f(loc.fadeRange, 0.0f, 0.0f);
    return counts;
}
