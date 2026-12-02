#include "renderer.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>

namespace {
constexpr glm::vec3 kLodTints[] = {{1.0f, .45f, .45f}, {.45f, 1.0f, .45f}, {.45f, .6f, 1.0f}};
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
            const bool otherCaster = dither == 1 ? weight < .5f : weight >= .5f;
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
    std::vector<std::pair<float, const GpuMesh*>> visible;
    for (const auto& [key, mesh] : far_) {
        const auto bounds = mesh.bounds.offset(glm::vec3(mesh.origin - origin));
        if (!mesh.count || !cull::visible(frustum, bounds)) continue;
        const glm::vec3 delta = glm::clamp(eye_, bounds.min, bounds.max) - eye_;
        visible.emplace_back(glm::dot(delta, delta), &mesh);
        ++drawn;
        triangles += mesh.count / 3;
    }
    if (visible.empty()) return;
    std::sort(visible.begin(), visible.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const auto draw = [&](GLuint program) {
        glUseProgram(program);
        const GLint farMask = glGetUniformLocation(program, "uFarMask");
        const GLint offset = glGetUniformLocation(program, "uOffset");
        glUniform3i(farMask, mask.x, mask.y, 1);
        for (const auto& [distance, mesh] : visible) {
            glUniform3fv(offset, 1, glm::value_ptr(glm::vec3(mesh->origin - origin)));
            glVertexArrayVertexBuffer(vao_.get(), 0, mesh->buffer.get(), 0, sizeof(PackedVertex));
            glVertexArrayElementBuffer(vao_.get(), mesh->buffer.get());
            glDrawElements(GL_TRIANGLES, mesh->count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(mesh->indexOffset));
        }
        glUniform3i(farMask, 0, 0, 0);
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
