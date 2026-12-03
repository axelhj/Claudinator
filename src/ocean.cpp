#include "ocean.hpp"
#include "rng.hpp"
#include "sea.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cstdio>
#include <cstdlib>

namespace {

const std::array<glm::vec4, 20>& chopTerms() {
    static const std::array<glm::vec4, 20> terms = [] {
        std::array<glm::vec4, 20> out;
        float length = 34.0f;
        Rng r(0x5E4C);
        for (std::size_t i = 0; i < out.size(); ++i, length *= 0.82f) {
            const float k = 2.0f * std::numbers::pi_v<float> / length;
            const float angle = 0.6f + r.uniform(-1.4f, 1.4f);
            const float steep = glm::mix(0.05f, 0.14f, float(i) / float(out.size() - 1)) * r.uniform(0.6f, 1.0f);
            out[i] = {k * std::cos(angle), k * std::sin(angle), std::sqrt(9.81f * k), steep};
        }
        return out;
    }();
    return terms;
}

}  // namespace

void Ocean::copyDepth(GLuint sceneFbo, glm::ivec2 size) {
    if (size != size_) {
        size_ = size;
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        depth_ = gl::Texture(id);
        glTextureStorage2D(id, 1, GL_DEPTH_COMPONENT32F, size.x, size.y);  // = the HDR depth
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glCreateFramebuffers(1, &id);
        fbo_ = gl::Framebuffer(id);
        glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, depth_.get(), 0);
        glNamedFramebufferDrawBuffer(id, GL_NONE);
        glNamedFramebufferReadBuffer(id, GL_NONE);
        if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "ocean depth framebuffer incomplete\n");
            std::abort();
        }
    }
    glBlitNamedFramebuffer(sceneFbo, fbo_.get(), 0, 0, size.x, size.y, 0, 0, size.x, size.y,
                           GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}

void Ocean::draw(const glm::mat4& viewProj, glm::vec3 cameraPos, glm::dvec2 renderOrigin,
                 float seconds, float cloudSeconds, GLuint envMap, GLuint emptyVao, std::span<const BoatWake> wake) const {
    if (!program) return;
    const GLuint p = program.get();
    glUseProgram(p);
    glUniformMatrix4fv(glGetUniformLocation(p, "uViewProj"), 1, GL_FALSE,
                       glm::value_ptr(viewProj));
    const glm::mat4 inv = glm::inverse(viewProj);
    glUniformMatrix4fv(glGetUniformLocation(p, "uInvViewProj"), 1, GL_FALSE, glm::value_ptr(inv));
    glUniform3fv(glGetUniformLocation(p, "uCameraPos"), 1, glm::value_ptr(cameraPos));
    glUniform2f(glGetUniformLocation(p, "uRenderOrigin"), float(renderOrigin.x),
                float(renderOrigin.y));
    glUniform1f(glGetUniformLocation(p, "uTime"), seconds);
    const auto& waves = sea::swellTerms();
    glUniform4fv(glGetUniformLocation(p, "uSwell[0]"), GLsizei(waves.size()), glm::value_ptr(waves.front()));
    std::array<float, sea::kSwellCount> phase{};
    for (int i = 0; i < sea::kSwellCount; ++i)
        phase[i] = float(std::remainder(sea::wavePhase(waves[i], renderOrigin, seconds, i), 2.0 * std::numbers::pi));
    glUniform1fv(glGetUniformLocation(p, "uSwellPhase[0]"), GLsizei(phase.size()), phase.data());
    const auto& chop = chopTerms();
    glUniform4fv(glGetUniformLocation(p, "uChop[0]"), GLsizei(chop.size()), glm::value_ptr(chop.front()));
    static const float totalChop = [&] {
        float total = 0.0f;
        for (const auto& w : chop) total += w.w;
        return total;
    }();
    glUniform1f(glGetUniformLocation(p, "uChopTotal"), totalChop);
    glUniform1f(glGetUniformLocation(p, "uCloudTime"), cloudSeconds);
    std::array<glm::vec4, kWakeSamples> trail;
    std::array<glm::vec2, kWakeSamples> wakeData;
    glm::vec2 lo(1e9f), hi(-1e9f);
    int count = 0;
    for (const auto& w : wake) {
        const float age = seconds - w.seconds;
        if (age >= 5.0f || count == int(kWakeSamples)) continue;
        const glm::vec2 p(w.position - renderOrigin);
        lo = glm::min(lo, p - 6.0f), hi = glm::max(hi, p + 6.0f);
        trail[count] = glm::vec4(p, w.forward);
        wakeData[count++] = {age, w.strength};
    }
    glUniform1i(glGetUniformLocation(p, "uWakeCount"), count);
    if (count) {
        glUniform4fv(glGetUniformLocation(p, "uWake[0]"), count, glm::value_ptr(trail.front()));
        glUniform2fv(glGetUniformLocation(p, "uWakeData[0]"), count, glm::value_ptr(wakeData.front()));
        glUniform4f(glGetUniformLocation(p, "uWakeBounds"), lo.x, lo.y, hi.x, hi.y);
    }
    glBindTextureUnit(2, envMap);
    glBindTextureUnit(5, depth_.get());

    // Depth-tested against the scene but not written: nothing after it needs the sea's depth.
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC1_COLOR);
    glBindVertexArray(emptyVao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 32 * 32 * 6, 5);  // ocean.vert
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
}
