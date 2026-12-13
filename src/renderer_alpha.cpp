#include "renderer.hpp"
#include <cstdio>
#include <cstdlib>

void Renderer::resizeAlpha(glm::ivec2 size) {
    const auto texture = [&](GLenum format) {
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &id);
        glTextureStorage2DMultisample(id, kMsaaSamples, format, size.x, size.y, GL_TRUE);
        return gl::Texture(id);
    };
    alphaColor_ = texture(GL_RGBA16F);
    alphaReveal_ = texture(GL_R16F);
    GLuint id = 0;
    glCreateFramebuffers(1, &id);
    alphaFbo_ = gl::Framebuffer(id);
    glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, alphaColor_.get(), 0);
    glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT1, alphaReveal_.get(), 0);
    glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, hdrDepth_.get(), 0);
    const GLenum outputs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glNamedFramebufferDrawBuffers(id, 2, outputs);
    if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "alpha framebuffer incomplete\n");
        std::abort();
    }
}

void Renderer::drawAlpha(const glm::mat4& viewProj, glm::dvec3 origin, bool lodTint) {
    const float zero[4] = {0, 0, 0, 0}, one[4] = {1, 1, 1, 1};
    glClearNamedFramebufferfv(alphaFbo_.get(), GL_COLOR, 0, zero);
    glClearNamedFramebufferfv(alphaFbo_.get(), GL_COLOR, 1, one);
    glBindFramebuffer(GL_FRAMEBUFFER, alphaFbo_.get());
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    // Clear the ocean pass dual-source factors on every draw buffer.
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendFunci(1, GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
    glUseProgram(pbr_.get());
    glUniform1i(glGetUniformLocation(pbr_.get(), "uAlphaPass"), 1);
    alphaPass_ = true;
    drawMeshes(pbr_, viewProj, 0, origin, true, lodTint);
    alphaPass_ = false;
    glUseProgram(pbr_.get());
    glUniform1i(glGetUniformLocation(pbr_.get(), "uAlphaPass"), 0);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_.get());
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(alphaComposite_.get());
    glBindTextureUnit(0, alphaColor_.get());
    glBindTextureUnit(5, alphaReveal_.get());
    glBindVertexArray(emptyVao_.get());
    glEnable(GL_SAMPLE_SHADING);
    glMinSampleShading(1.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_SAMPLE_SHADING);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GREATER);
}
