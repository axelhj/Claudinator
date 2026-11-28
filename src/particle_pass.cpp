#include "particle_pass.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <numeric>

void ParticlePass::draw(const glm::mat4& view, const glm::mat4& viewProj, glm::dvec3 renderOrigin, glm::vec3 eye,
                        float near, float far, GLuint sceneDepth, GLuint emptyVao) {
    if (!program || particles_.empty()) return;
    // Back to front from the eye.
    std::vector<std::pair<float, std::size_t>> order(particles_.size());
    for (std::size_t i = 0; i < particles_.size(); ++i)
        order[i] = {-glm::length(glm::vec3(particles_[i].pos - renderOrigin) - eye), i};
    std::sort(order.begin(), order.end());
    data_.clear();
    for (const auto& [d, i] : order) {
        const fx::Particle& p = particles_[i];
        data_.push_back(glm::vec4(glm::vec3(p.pos - renderOrigin), p.size));
        data_.push_back({p.kind == fx::Kind::Fire ? 1.0f : 0.0f, p.fade(), p.shade, float(i % 97) * 0.37f});
    }
    const std::size_t bytes = data_.size() * sizeof(glm::vec4);
    if (bytes > capacity_) {
        capacity_ = bytes * 2;
        GLuint id = 0;
        glCreateBuffers(1, &id);
        buffer_ = gl::Buffer(id);
        glNamedBufferStorage(id, GLsizeiptr(capacity_), nullptr, GL_DYNAMIC_STORAGE_BIT);
    }
    glNamedBufferSubData(buffer_.get(), 0, GLsizeiptr(bytes), data_.data());

    const GLuint p = program.get();
    glUseProgram(p);
    glUniformMatrix4fv(glGetUniformLocation(p, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
    // The camera's right and up in render space (the rows of the view's rotation).
    glUniform3f(glGetUniformLocation(p, "uRight"), view[0][0], view[1][0], view[2][0]);
    glUniform3f(glGetUniformLocation(p, "uUp"), view[0][1], view[1][1], view[2][1]);
    glUniform3fv(glGetUniformLocation(p, "uEye"), 1, glm::value_ptr(eye));
    glUniform2f(glGetUniformLocation(p, "uNearFar"), near, far);
    glBindTextureUnit(0, sceneDepth);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffer_.get());
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // premultiplied: smoke covers, fire (alpha 0) adds
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(particles_.size() * 6));
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
}
