#include "markers.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cmath>

namespace {

constexpr int kSides = 24;
constexpr float kGlow = 4.0f;  // HDR brightness of the light

// A vertical band round `c`, r out, from y0 to y1 (alpha a0 at the bottom, a1 at the top).
void band(std::vector<glm::vec4>& v, glm::vec3 c, float r, float y0, float y1, glm::vec3 colour, float a0,
          float a1) {
    const auto vert = [&](float angle, float rr, float y, float a) {
        v.push_back({c.x + rr * std::cos(angle), c.y + y, c.z + rr * std::sin(angle), 1.0f});
        v.push_back(glm::vec4(colour * (a * kGlow), a));
    };
    for (int k = 0; k < kSides; ++k) {
        const float u0 = 6.2831853f * float(k) / kSides, u1 = 6.2831853f * float(k + 1) / kSides;
        vert(u0, r, y0, a0), vert(u1, r, y0, a0), vert(u1, r, y1, a1);
        vert(u0, r, y0, a0), vert(u1, r, y1, a1), vert(u0, r, y1, a1);
    }
}

void annulus(std::vector<glm::vec4>& v, glm::vec3 c, float r0, float r1, glm::vec3 colour, float a) {
    const glm::vec4 col(colour * (a * kGlow), a);
    for (int k = 0; k < kSides; ++k) {
        const float u0 = 6.2831853f * float(k) / kSides, u1 = 6.2831853f * float(k + 1) / kSides;
        const auto at = [&](float u, float r) {
            return glm::vec4(c.x + r * std::cos(u), c.y + 0.08f, c.z + r * std::sin(u), 1.0f);
        };
        for (const glm::vec4 p : {at(u0, r0), at(u1, r0), at(u1, r1), at(u0, r0), at(u1, r1), at(u0, r1)})
            v.push_back(p), v.push_back(col);
    }
}

}  // namespace

void Markers::draw(const glm::mat4& viewProj, glm::dvec3 renderOrigin, double seconds, GLuint emptyVao) {
    if (!program || markers_.empty()) return;
    verts_.clear();
    const float pulse = 0.85f + 0.15f * float(std::sin(seconds * 3.0));
    for (const missions::Marker& m : markers_) {
        const glm::vec3 c(m.pos - renderOrigin);
        if (m.ring) {
            const float r = missions::kReach;
            band(verts_, c, r, 0.0f, 2.5f, m.colour, 0.55f * pulse, 0.0f);
            annulus(verts_, c, r - 0.35f, r, m.colour, 0.8f);
            band(verts_, c, 0.5f, 0.0f, 120.0f, m.colour, 0.5f, 0.0f);
        } else {
            band(verts_, c, 0.35f, 2.3f, 6.0f, m.colour, 0.7f * pulse, 0.0f);  // a glow over the giver's head
            annulus(verts_, c, 0.9f, 1.3f, m.colour, 0.6f);
        }
    }
    const std::size_t bytes = verts_.size() * sizeof(glm::vec4);
    if (bytes > capacity_) {
        capacity_ = bytes * 2;
        GLuint id = 0;
        glCreateBuffers(1, &id);
        buffer_ = gl::Buffer(id);
        glNamedBufferStorage(id, GLsizeiptr(capacity_), nullptr, GL_DYNAMIC_STORAGE_BIT);
    }
    glNamedBufferSubData(buffer_.get(), 0, GLsizeiptr(bytes), verts_.data());

    const GLuint p = program.get();
    glUseProgram(p);
    glUniformMatrix4fv(glGetUniformLocation(p, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffer_.get());
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts_.size() / 2));
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
}
