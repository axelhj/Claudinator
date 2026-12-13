#include "renderer.hpp"
#include "plan.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr glm::vec3 kLodTints[] = {{1.0f, .45f, .45f}, {.45f, 1.0f, .45f}, {.45f, .6f, 1.0f}};
constexpr double kFarFadeSeconds = 0.65;
constexpr int kFarMaskSide = 64;

glm::ivec2 tileAt(glm::dvec2 p, int level) {
    return glm::ivec2(glm::floor(p / world::kFarTile[std::size_t(level)]));
}

world::FarTile ancestor(const world::FarTile& tile, int level) {
    const auto at = tileAt(tile.origin(), level);
    return {level, at.x, at.y};
}
}

void Renderer::resizeTarget(glm::ivec2 size) {
    if (size == targetSize_) return;
    targetSize_ = size;

    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &id);
    hdrColor_ = gl::Texture(id);
    glTextureStorage2DMultisample(id, kMsaaSamples, GL_RGBA16F, size.x, size.y, GL_TRUE);

    glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &id);
    hdrDepth_ = gl::Texture(id);
    glTextureStorage2DMultisample(id, kMsaaSamples, GL_DEPTH_COMPONENT32F, size.x, size.y, GL_TRUE);

    glCreateFramebuffers(1, &id);
    hdrFbo_ = gl::Framebuffer(id);
    glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, hdrColor_.get(), 0);
    glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, hdrDepth_.get(), 0);
    resizeAlpha(size);
    if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "HDR framebuffer incomplete (%dx%d)\n", size.x, size.y);
        std::abort();
    }
}

float Renderer::FarVisual::weight(double now) const {
    return float(glm::smoothstep(0.0, kFarFadeSeconds, now - changedAt));
}

terrain::GroundSource Renderer::groundAt(glm::dvec3 at, int minimumLevel) const {
    const FarVisual* finest = nullptr;
    for (const auto& [key, visual] : far_) {
        if (visual.tile.level < minimumLevel || (finest && finest->tile.level <= visual.tile.level)) continue;
        const auto relative = glm::dvec2(at.x, at.z) - visual.tile.origin();
        const double size = world::kFarTile[std::size_t(visual.tile.level)];
        if (relative.x >= 0.0 && relative.y >= 0.0 && relative.x < size && relative.y < size)
            finest = &visual;
    }
    return finest ? terrain::GroundSource{finest->mesh.ground, finest->mesh.origin, finest->weight(now_)}
                  : terrain::GroundSource{};
}

void Renderer::uploadFar(const world::FarTile& tile, const pack::Mesh& mesh) {
    if (mesh.empty()) return;
    if (const auto it = far_.find(tile.key()); it != far_.end()) {
        auto& current = it->second;
        if (current.leaving) {
            farUploads_ += morphGpuGround(current.mesh, {current.mesh.ground, current.mesh.origin, current.weight(now_)});
            current.changedAt = now_;
            current.leaving = false;
        }
        return;
    }
    const auto o = tile.origin();
    const glm::dvec3 origin{o.x, 0.0, o.y};
    const auto source = groundAt(origin, tile.level + 1);
    auto gpu = makeGpuMesh(mesh, origin, tile.level, true);
    const auto morphBytes = morphGpuGround(gpu, source);
    GLuint query;
    glCreateQueries(GL_ANY_SAMPLES_PASSED_CONSERVATIVE, 1, &query);
    const bool translucent = std::any_of(mesh.vertices.begin(), mesh.vertices.end(), [](const PackedVertex& v) {
        const auto m = Material(v.normalMaterial >> 24);
        return m == Material::Fence || m == Material::CarGlass || m == Material::Impostor;
    });
    far_.emplace(tile.key(), FarVisual{tile, std::move(gpu), now_, gl::Query(query), translucent});
    farUploads_ += mesh.bytes() + morphBytes;
    farCoverageChanged_ = true;
}

void Renderer::evictFar(std::uint64_t key) {
    const auto it = far_.find(key);
    if (it == far_.end() || it->second.leaving) return;
    auto& current = it->second;
    const terrain::GroundSource from{current.mesh.ground, current.mesh.origin, current.weight(now_)};
    auto parent = groundAt(current.mesh.origin, current.tile.level + 1);
    parent.weight = 1.0f;
    if (parent.surface) farUploads_ += morphGpuGround(current.mesh, from, parent);
    else farUploads_ += morphGpuGround(current.mesh, from);
    current.changedAt = now_;
    current.leaving = true;
}

std::array<glm::ivec2, world::kFarTile.size()> Renderer::prepareFarCoverage() {
    constexpr int levels = int(world::kFarTile.size());
    if (std::erase_if(far_, [&](const auto& entry) {
            const auto& tile = entry.second;
            if (!tile.leaving || now_ - tile.changedAt < kFarFadeSeconds) return false;
            const auto lo = tile.tile.origin();
            const auto hi = lo + world::kFarTile[std::size_t(tile.tile.level)];
            for (const auto& [key, replacement] : far_) {
                const auto at = replacement.tile.origin();
                if (replacement.tile.level < tile.tile.level && !replacement.leaving &&
                    replacement.weight(now_) < 1.0f &&
                    glm::all(glm::greaterThanEqual(at, lo)) && glm::all(glm::lessThan(at, hi)))
                    return false;
            }
            return true;
        }) > 0) farCoverageChanged_ = true;

    if (farCoverageChanged_) {
        for (auto& [key, tile] : far_) tile.overlapping = false;
        for (auto& [key, tile] : far_)
            for (int level = tile.tile.level + 1; level < levels; ++level)
                if (const auto it = far_.find(ancestor(tile.tile, level).key()); it != far_.end())
                    tile.overlapping = it->second.overlapping = true;
        farCoverageChanged_ = false;
    }

    std::array<glm::ivec2, levels> origins{};
    std::array<std::uint8_t, levels * kFarMaskSide * kFarMaskSide> mask{};
    bool overlap = false;
    farFading_ = false;
    for (int level = 0; level < levels; ++level)
        origins[std::size_t(level)] = tileAt({worldEye_.x, worldEye_.z}, level) - kFarMaskSide / 2;
    for (const auto& [key, tile] : far_) {
        if (!tile.overlapping) continue;
        const auto level = std::size_t(tile.tile.level);
        const glm::ivec2 xy = glm::ivec2(tile.tile.x, tile.tile.z) - origins[level];
        if (glm::any(glm::lessThan(xy, glm::ivec2(0))) || glm::any(glm::greaterThanEqual(xy, glm::ivec2(kFarMaskSide)))) continue;
        const float progress = tile.weight(now_);
        const float weight = tile.leaving ? 1.0f - progress : progress;
                                                                        
                                                                          
        mask[(level * kFarMaskSide + std::size_t(xy.y)) * kFarMaskSide + std::size_t(xy.x)] =
            std::uint8_t(std::clamp(weight * 255.0f, 1.0f, 255.0f));
        farFading_ = farFading_ || (weight > 0.0f && weight < 1.0f);
        overlap = true;
    }
    if (overlap) {
        if (!farHierarchy_) {
            GLuint id = 0;
            glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
            glTextureStorage3D(id, 1, GL_R8UI, kFarMaskSide, kFarMaskSide, levels);
            glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            farHierarchy_ = gl::Texture(id);
        }
        glTextureSubImage3D(farHierarchy_.get(), 0, 0, 0, 0, kFarMaskSide, kFarMaskSide, levels,
                            GL_RED_INTEGER, GL_UNSIGNED_BYTE, mask.data());
        glBindTextureUnit(14, farHierarchy_.get());
    }
    return origins;
}

void Renderer::setLandscape(const town::Plan& plan) {
    setPlazaHeight(plan.island().plazaHeight());
    const auto atlas = plan.parkAtlas();
    parkAtlasLayers_ = int(atlas.bounds.size());
    if (parkAtlasLayers_ == 0) {
        parkAtlas_ = {};
        parkAtlasBounds_ = {};
        return;
    }

    constexpr int n = town::ParkAtlas::kSide;
    GLuint texture = 0, bounds = 0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &texture);
    glTextureStorage3D(texture, std::bit_width(unsigned(n)), GL_RG8, n, n, parkAtlasLayers_);
    glTextureSubImage3D(texture, 0, 0, 0, 0, n, n, parkAtlasLayers_, GL_RG, GL_UNSIGNED_BYTE, atlas.coverage.data());
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateTextureMipmap(texture);
    parkAtlas_ = gl::Texture(texture);
    glCreateBuffers(1, &bounds);
    glNamedBufferStorage(bounds, GLsizeiptr(atlas.bounds.size() * sizeof(glm::vec4)), atlas.bounds.data(), 0);
    parkAtlasBounds_ = gl::Buffer(bounds);
}

void Renderer::drawFadingOpaque(const cull::Frustum& frustum, glm::dvec3 origin, bool lodTint,
                                int& drawn, long long& triangles, bool retiringOnly) {
    struct Fading { int fadeMode; const GpuMesh* mesh; float weight; bool groundOnly; };
    std::vector<Fading> fading;
    const auto gather = [&](const auto& meshes, int fadeMode) {
        for (const auto& [key, mesh] : meshes) {
            if (!mesh.opaqueCount || mesh.fadeStart < 0.0 ||
                !cull::visible(frustum, mesh.bounds.offset(glm::vec3(mesh.origin - origin)))) continue;
            fading.push_back({fadeMode, &mesh, mesh.fadeWeight(now_), false});
            if (mesh.count == mesh.opaqueCount) ++drawn, triangles += mesh.count / 3;
        }
    };
    if (!retiringOnly) {
        gather(cells_.cells(), 1);
        gather(cells_.leaving(), 2);
    }
    for (const auto& [key, retired] : cells_.retiring()) {
        const auto& mesh = retired.mesh;
        if (cull::visible(frustum, mesh.bounds.offset(glm::vec3(mesh.origin - origin)))) {
            fading.push_back({1, &mesh, retired.weight(now_), true});
            ++drawn;
            triangles += mesh.groundPatch->mesh.indices.size() / 3;
        }
    }
    if (fading.empty()) return;
    const auto draw = [&](GLuint program) {
        glUseProgram(program);
        const GLint offset = glGetUniformLocation(program, "uOffset");
        const GLint tint = glGetUniformLocation(program, "uTint");
        const GLint fade = glGetUniformLocation(program, "uFade");
        const GLint mode = glGetUniformLocation(program, "uFadeMode");
        const GLint slack = glGetUniformLocation(program, "uShadowSlack");
        const GLint groundOnlyLoc = glGetUniformLocation(program, "uGroundOnly");
        for (const auto& [fadeMode, mesh, weight, groundOnly] : fading) {
            glUniform1i(groundOnlyLoc, groundOnly);
            const auto key = grid::key(grid::cellAt(mesh->origin.x, mesh->origin.z));
            const auto old = cells_.leaving().find(key);
            const bool otherCaster = !groundOnly && old != cells_.leaving().end() &&
                mesh->lod > std::min(old->second.lod, cells_.cells().at(key).lod);
            const glm::vec3 colour = lodTint ? kLodTints[mesh->lod] : glm::vec3(1);
            glUniform3fv(tint, 1, glm::value_ptr(colour));
            glUniform1f(fade, weight);
            glUniform1i(mode, fadeMode);
            glUniform1f(slack, otherCaster ? 2.5f : 0.0f);
            glUniform3fv(offset, 1, glm::value_ptr(glm::vec3(mesh->origin - origin)));
            glVertexArrayVertexBuffer(vao_.get(), 0, mesh->buffer.get(), 0, sizeof(PackedVertex));
            glVertexArrayElementBuffer(vao_.get(), mesh->buffer.get());
            glDrawElements(GL_TRIANGLES, mesh->opaqueCount, GL_UNSIGNED_INT, reinterpret_cast<const void*>(mesh->indexOffset));
        }
        glUniform1i(mode, 0);
        glUniform1i(groundOnlyLoc, 0);
        glUniform1f(slack, 0.0f);
    };
    if (alphaPhase_ >= 0) { draw(pbr_.get()); return; }
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    draw(pbrDepth_.get());
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    draw(pbrSolid_.get());
    glDepthFunc(GL_GREATER);
    glDepthMask(GL_TRUE);
}

void Renderer::drawFar(const glm::mat4& viewProj, const cull::Frustum& frustum, glm::ivec2 mask, glm::dvec3 origin,
                       bool lodTint, int& drawn, long long& triangles) {
    if (alphaPhase_ < 0) {
        farOrigins_ = prepareFarCoverage();
        farAlphaOnly_ = !fadingCells() && std::none_of(far_.begin(), far_.end(),
            [&](const auto& entry) { return entry.second.weight(now_) < 1.f; });
    }
    if (alphaPhase_ >= 0) {
        glUseProgram(pbr_.get());
        const glm::vec3 tint = lodTint ? kLodTints[2] : glm::vec3(1);
        glUniform3fv(glGetUniformLocation(pbr_.get(), "uTint"), 1, glm::value_ptr(tint));
    }
    std::vector<std::pair<float, const FarVisual*>> visible;
    for (const auto& [key, visual] : far_) {
        if (alphaPhase_ >= 0 && farAlphaOnly_ && !visual.translucent) continue;
        const auto& mesh = visual.mesh;
        const auto bounds = mesh.bounds.offset(glm::vec3(mesh.origin - origin));
        if (!mesh.count || !cull::visible(frustum, bounds)) continue;
        const glm::vec3 delta = glm::clamp(eye_, bounds.min, bounds.max) - eye_;
        visible.emplace_back(glm::dot(delta, delta), &visual);
        ++drawn;
        triangles += mesh.count / 3;
    }
    if (visible.empty()) return;
    std::sort(visible.begin(), visible.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    // Test conservative bounds against this frame's nearby opaque depth. The driver
    // consumes the result directly, so a moving camera never uses stale visibility.
    if (alphaPhase_ < 0) {
        const GLuint p = boundsProgram_.get();
        glUseProgram(p);
        glUniformMatrix4fv(glGetUniformLocation(p, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        const GLint lo = glGetUniformLocation(p, "uMin"), hi = glGetUniformLocation(p, "uMax");
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(emptyVao_.get());
        for (const auto& [distance, visual] : visible) {
            if (distance < 1.f) continue;
            const auto box = visual->mesh.bounds.offset(glm::vec3(visual->mesh.origin - origin));
            glUniform3fv(lo, 1, glm::value_ptr(box.min - .5f));
            glUniform3fv(hi, 1, glm::value_ptr(box.max + .5f));
            glBeginQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE, visual->visibility.get());
            glDrawArrays(GL_TRIANGLES, 0, 36);
            glEndQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE);
        }
        glBindVertexArray(vao_.get());
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
    }
    const auto draw = [&](GLuint program) {
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "uFadeMode"), 0);
        glUniform1f(glGetUniformLocation(program, "uCellOpacity"), 1.0f);
        glUniform1i(glGetUniformLocation(program, "uTransitionSide"), -1);
        const GLint farMask = glGetUniformLocation(program, "uFarMask");
        const GLint offset = glGetUniformLocation(program, "uOffset");
        const GLint farLevel = glGetUniformLocation(program, "uFarTileLevel");
        const GLint morph = glGetUniformLocation(program, "uTerrainMorph");
        glUniform2iv(glGetUniformLocation(program, "uFarTileOrigins"), GLsizei(farOrigins_.size()), glm::value_ptr(farOrigins_[0]));
        for (const auto& [distance, visual] : visible) {
            const auto& mesh = visual->mesh;
            glUniform3i(farMask, mask.x, mask.y, visual->tile.level + 1);
            glUniform1i(farLevel, visual->overlapping ? visual->tile.level : -1);
            glUniform1f(morph, visual->weight(now_));
            glUniform1f(glGetUniformLocation(program, "uFarOpacity"),
                        visual->leaving ? 1.0f - visual->weight(now_) : visual->weight(now_));
            glUniform1i(glGetUniformLocation(program, "uTransitionSide"), visual->leaving ? 1 : 0);
            glUniform3fv(offset, 1, glm::value_ptr(glm::vec3(mesh.origin - origin)));
            glVertexArrayVertexBuffer(vao_.get(), 0, mesh.buffer.get(), 0, sizeof(PackedVertex));
            glVertexArrayElementBuffer(vao_.get(), mesh.buffer.get());
            if (distance >= 1.f) glBeginConditionalRender(visual->visibility.get(), GL_QUERY_BY_REGION_WAIT);
            glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(mesh.indexOffset));
            if (distance >= 1.f) glEndConditionalRender();
        }
        glUniform3i(farMask, 0, 0, 0);
        glUniform1i(farLevel, -1);
        glUniform1f(glGetUniformLocation(program, "uFarOpacity"), 1.0f);
        glUniform1i(glGetUniformLocation(program, "uTransitionSide"), -1);
        glUniform1f(morph, -1.0f);
    };
                                                                                           
    if (alphaPhase_ >= 0) { draw(pbr_.get()); return; }
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    draw(pbrDepth_.get());
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    const GLuint solid = pbrSolid_.get();
    glUseProgram(solid);
    const glm::vec3 tint = lodTint ? kLodTints[2] : glm::vec3(1);
    glUniform3fv(glGetUniformLocation(solid, "uTint"), 1, glm::value_ptr(tint));
    draw(solid);
    glDepthFunc(GL_GREATER);
    glDepthMask(GL_TRUE);
}
