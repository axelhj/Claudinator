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
    if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "HDR framebuffer incomplete (%dx%d)\n", size.x, size.y);
        std::abort();
    }
}

float Renderer::FarVisual::weight(double now) const {
    const float t = float(glm::smoothstep(0.0, kFarFadeSeconds, now - changedAt));
    return glm::mix(initial, leaving ? 0.0f : 1.0f, t);
}

void Renderer::uploadFar(const world::FarTile& tile, const pack::Mesh& mesh) {
    if (mesh.empty()) return;
    if (const auto it = far_.find(tile.key()); it != far_.end()) {
        auto& current = it->second;
        current.initial = current.weight(now_);
        current.changedAt = now_;
        current.leaving = false;
        return;
    }

    float coverage = 1.0f;
    for (int level = tile.level + 1; level < int(world::kFarTile.size()); ++level)
        if (far_.contains(ancestor(tile, level).key())) {
            coverage = 0.0f;
            break;
        }
    const auto o = tile.origin();
    far_.emplace(tile.key(), FarVisual{tile, makeGpuMesh(mesh, {o.x, 0.0, o.y}, tile.level, true), now_, coverage});
    farUploads_ += mesh.bytes();
    farCoverageChanged_ = true;
}

void Renderer::evictFar(std::uint64_t key) {
    const auto it = far_.find(key);
    if (it == far_.end() || it->second.leaving) return;
    auto& current = it->second;
    current.initial = current.weight(now_);
    current.changedAt = now_;
    current.leaving = true;
}

std::array<glm::ivec2, world::kFarTile.size()> Renderer::prepareFarCoverage() {
    constexpr int levels = int(world::kFarTile.size());
    if (std::erase_if(far_, [&](const auto& entry) {
            const auto& tile = entry.second;
            return tile.leaving && now_ - tile.changedAt >= kFarFadeSeconds;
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
        const float weight = tile.weight(now_);
        // The coarsest available surface remains the fallback until its
        // replacement has fully arrived, including the first blend frame.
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
                                int& drawn, long long& triangles) {
    std::vector<std::pair<int, const GpuMesh*>> fading;
    const auto gather = [&](const auto& meshes, int dither) {
        for (const auto& [key, mesh] : meshes) {
            if (!mesh.opaqueCount || mesh.fadeStart < 0.0 ||
                !cull::visible(frustum, mesh.bounds.offset(glm::vec3(mesh.origin - origin)))) continue;
            fading.emplace_back(dither, &mesh);
            if (mesh.count == mesh.opaqueCount) ++drawn, triangles += mesh.count / 3;
        }
    };
    gather(cells_.cells(), 1);
    gather(cells_.leaving(), 2);
    if (fading.empty()) return;
    const auto draw = [&](GLuint program) {
        glUseProgram(program);
        const GLint offset = glGetUniformLocation(program, "uOffset");
        const GLint tint = glGetUniformLocation(program, "uTint");
        const GLint fade = glGetUniformLocation(program, "uFade");
        const GLint mode = glGetUniformLocation(program, "uDither");
        const GLint slack = glGetUniformLocation(program, "uShadowSlack");
        for (const auto& [dither, mesh] : fading) {
            const float weight = mesh->fadeWeight(now_);
            const auto key = grid::key(grid::cellAt(mesh->origin.x, mesh->origin.z));
            const auto old = cells_.leaving().find(key);
            const bool otherCaster = old != cells_.leaving().end() &&
                mesh->lod > std::min(old->second.lod, cells_.cells().at(key).lod);
            const glm::vec3 colour = lodTint ? kLodTints[mesh->lod] : glm::vec3(1);
            glUniform3fv(tint, 1, glm::value_ptr(colour));
            glUniform1f(fade, weight);
            glUniform1i(mode, dither);
            glUniform1f(slack, otherCaster ? 2.5f : 0.0f);
            glUniform3fv(offset, 1, glm::value_ptr(glm::vec3(mesh->origin - origin)));
            glVertexArrayVertexBuffer(vao_.get(), 0, mesh->buffer.get(), 0, sizeof(PackedVertex));
            glVertexArrayElementBuffer(vao_.get(), mesh->buffer.get());
            glDrawElements(GL_TRIANGLES, mesh->opaqueCount, GL_UNSIGNED_INT, reinterpret_cast<const void*>(mesh->indexOffset));
        }
        glUniform1i(mode, 0);
        glUniform1f(slack, 0.0f);
    };
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    draw(pbrDepth_.get());
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_EQUAL);
    draw(pbrSolid_.get());
    glDepthFunc(GL_GREATER);
    glDepthMask(GL_TRUE);
}

void Renderer::drawFar(const cull::Frustum& frustum, glm::ivec2 mask, glm::dvec3 origin,
                       bool lodTint, int& drawn, long long& triangles) {
    const auto farOrigins = prepareFarCoverage();
    std::vector<std::pair<float, const FarVisual*>> visible;
    for (const auto& [key, visual] : far_) {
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
    const auto draw = [&](GLuint program) {
        glUseProgram(program);
        const GLint farMask = glGetUniformLocation(program, "uFarMask");
        const GLint offset = glGetUniformLocation(program, "uOffset");
        const GLint farLevel = glGetUniformLocation(program, "uFarTileLevel");
        glUniform2iv(glGetUniformLocation(program, "uFarTileOrigins"), GLsizei(farOrigins.size()), glm::value_ptr(farOrigins[0]));
        for (const auto& [distance, visual] : visible) {
            const auto& mesh = visual->mesh;
            glUniform3i(farMask, mask.x, mask.y, visual->tile.level + 1);
            glUniform1i(farLevel, visual->overlapping ? visual->tile.level : -1);
            glUniform3fv(offset, 1, glm::value_ptr(glm::vec3(mesh.origin - origin)));
            glVertexArrayVertexBuffer(vao_.get(), 0, mesh.buffer.get(), 0, sizeof(PackedVertex));
            glVertexArrayElementBuffer(vao_.get(), mesh.buffer.get());
            glDrawElements(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(mesh.indexOffset));
        }
        glUniform3i(farMask, 0, 0, 0);
        glUniform1i(farLevel, -1);
    };
    // Both passes respect the cell coverage mask. Shade only the foremost surviving layer.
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
