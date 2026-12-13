#include "renderer.hpp"
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <cstdlib>

void Renderer::resizeAlpha(glm::ivec2 size) {
    const auto texture = [&](GLenum format) {
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &id);
        glTextureStorage2DMultisample(id, kMsaaSamples, format, size.x, size.y, GL_TRUE);
        return gl::Texture(id);
    };
    for (int phase = 0; phase < kAlphaPhases; ++phase) {
        alphaColor_[phase] = texture(GL_RGBA16F);
        alphaIdentity_[phase] = texture(GL_R32UI);
        alphaDepth_[phase] = texture(GL_DEPTH_COMPONENT32F);
        GLuint id = 0;
        glCreateFramebuffers(1, &id);
        alphaFbo_[phase] = gl::Framebuffer(id);
        glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, alphaColor_[phase].get(), 0);
        glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT1, alphaIdentity_[phase].get(), 0);
        glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, alphaDepth_[phase].get(), 0);
        const GLenum outputs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(id, 2, outputs);
        if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "transition framebuffer incomplete%c", 10);
            std::abort();
        }
    }
}

void Renderer::drawAlpha(const glm::mat4& viewProj, glm::dvec3 origin, bool lodTint) {
    const float zero[4] = {0, 0, 0, 0};
    const GLuint empty[4] = {0, 0, 0, 0};
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(pbr_.get());
    glUniform1i(glGetUniformLocation(pbr_.get(), "uAlphaPass"), 1);

    for (int phase = 0; phase < kAlphaPhases; ++phase) {
        alphaPhase_ = phase;
        glClearNamedFramebufferfv(alphaFbo_[phase].get(), GL_COLOR, 0, zero);
        glClearNamedFramebufferuiv(alphaFbo_[phase].get(), GL_COLOR, 1, empty);
        glCopyImageSubData(hdrDepth_.get(), GL_TEXTURE_2D_MULTISAMPLE, 0, 0, 0, 0,
                           alphaDepth_[phase].get(), GL_TEXTURE_2D_MULTISAMPLE, 0, 0, 0, 0,
                           targetSize_.x, targetSize_.y, 1);
        glBindFramebuffer(GL_FRAMEBUFFER, alphaFbo_[phase].get());
        glUseProgram(pbr_.get());
        glUniform1i(glGetUniformLocation(pbr_.get(), "uAlphaPhase"), phase);
        drawMeshes(pbr_, viewProj, 0, origin, true, lodTint);
    }
    alphaPhase_ = -1;
    glUseProgram(pbr_.get());
    glUniform1i(glGetUniformLocation(pbr_.get(), "uAlphaPass"), 0);
    glUniform1i(glGetUniformLocation(pbr_.get(), "uAlphaPhase"), 0);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.get());
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(alphaComposite_.get());
    for (int phase = 0; phase < kAlphaPhases; ++phase) {
        glBindTextureUnit(phase, alphaColor_[phase].get());
        glBindTextureUnit(phase + kAlphaPhases, alphaIdentity_[phase].get());
        glBindTextureUnit(phase + 2 * kAlphaPhases, alphaDepth_[phase].get());
    }
    glBindVertexArray(emptyVao_.get());
    glEnable(GL_SAMPLE_SHADING);
    glMinSampleShading(1.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SAMPLE_SHADING);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GREATER);
}

void Renderer::updateTreeDetail(float cpuMs, float seconds) {
    float gpuMs = 0;
    for (float section : gpuTimer_.ms()) gpuMs += section;
    // Quantized changes avoid reallocating HDR, clouds and transition targets every frame.
    if (gpuMs > 0 && seconds > 0 && seconds < .25f) {
        scaleMean_ += (gpuMs - scaleMean_) * (1.f - std::exp(-seconds * 4.f));
        scaleClock_ += seconds;
        if (scaleClock_ >= 1.f && scaleMean_ > 10.f && sceneScale_ > 4) {
            --sceneScale_;
            scaleClock_ = 0;
        } else if (scaleClock_ >= 3.f && scaleMean_ < 7.f && sceneScale_ < 8) {
            ++sceneScale_;
            scaleClock_ = 0;
        }
    }
    treeDetail_.sample(std::max(cpuMs, gpuMs), seconds);
}

void Renderer::presentScene(glm::ivec2 output, const glm::mat4& viewProj, glm::vec2 jitter, glm::dvec3 origin) {
    const bool scaled = output != targetSize_;
    if (scaled && output != historySize_) {
        historySize_ = output;
        historyInput_ = {};
        for (int i = 0; i < 2; ++i) {
            GLuint texture, fbo;
            glCreateTextures(GL_TEXTURE_2D, 1, &texture);
            history_[i] = gl::Texture(texture);
            glTextureStorage2D(texture, 1, GL_RGBA8, output.x, output.y);
            glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glCreateFramebuffers(1, &fbo);
            historyFbo_[i] = gl::Framebuffer(fbo);
            glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, texture, 0);
        }
    }
    const unsigned slot = historyFrame_ % 2;
    const GLuint p = tonemap_.get();
    glBindFramebuffer(GL_FRAMEBUFFER, scaled ? historyFbo_[slot].get() : 0);
    glViewport(0, 0, output.x, output.y);
    glUseProgram(p);
    glUniform2f(glGetUniformLocation(p, "uOutputSize"), float(output.x), float(output.y));
    glUniform2f(glGetUniformLocation(p, "uHealth"), healthGrade_, deathFade_);
    glUniform2fv(glGetUniformLocation(p, "uJitter"), 1, glm::value_ptr(jitter));
    const bool reuse = scaled && historyInput_ == targetSize_ && origin == historyOrigin_;
    glUniform1i(glGetUniformLocation(p, "uHistoryReady"), reuse);
    const auto previousClip = historyView_ * glm::inverse(viewProj);
    glUniformMatrix4fv(glGetUniformLocation(p, "uPreviousClip"), 1, GL_FALSE, glm::value_ptr(previousClip));
    glBindTextureUnit(0, hdrColor_.get());
    glBindTextureUnit(1, hdrDepth_.get());
    glBindTextureUnit(2, scaled ? history_[slot ^ 1].get() : 0);
    glBindVertexArray(emptyVao_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    if (scaled) {
        glBlitNamedFramebuffer(historyFbo_[slot].get(), 0, 0, 0, output.x, output.y,
                               0, 0, output.x, output.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    historyView_ = viewProj;
    historyOrigin_ = origin;
    historyInput_ = scaled ? targetSize_ : glm::ivec2(0);
    ++historyFrame_;
}
