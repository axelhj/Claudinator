#include "cloud_pass.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cstdio>

namespace {

void setCommon(const gl::Program& p, const glm::mat4& invViewProj, glm::vec3 cameraPos) {
    glUniformMatrix4fv(glGetUniformLocation(p.get(), "uInvViewProj"), 1, GL_FALSE, glm::value_ptr(invViewProj));
    glUniform3fv(glGetUniformLocation(p.get(), "uCameraPos"), 1, glm::value_ptr(cameraPos));
}

}  // namespace

void CloudPass::draw(GLuint targetFbo, glm::ivec2 size, const glm::mat4& invViewProj, glm::vec3 cameraPos,
                     glm::vec2 renderOrigin, float cloudTime, GLuint sceneDepth, GLuint cloudMap,
                     GLuint emptyVao) {
    const glm::ivec2 half = (size + 1) / 2;
    if (half != size_) {
        size_ = half;
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        color_ = gl::Texture(id);
        glTextureStorage2D(id, 1, GL_RGBA16F, half.x, half.y);
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        limit_ = gl::Texture(id);
        glTextureStorage2D(id, 1, GL_R32F, half.x, half.y);
        glCreateFramebuffers(1, &id);
        fbo_ = gl::Framebuffer(id);
        glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, color_.get(), 0);
        glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT1, limit_.get(), 0);
        const GLenum buffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(id, 2, buffers);
        if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::fprintf(stderr, "cloud framebuffer incomplete (%dx%d)\n", half.x, half.y);
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        blurred_ = gl::Texture(id);
        glTextureStorage2D(id, 1, GL_RGBA16F, half.x, half.y);
        glCreateFramebuffers(1, &id);
        blurFbo_ = gl::Framebuffer(id);
        glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, blurred_.get(), 0);
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(emptyVao);
    glBindTextureUnit(5, sceneDepth);
    glBindTextureUnit(8, cloudMap);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_.get());
    glViewport(0, 0, half.x, half.y);
    glUseProgram(march.get());
    setCommon(march, invViewProj, cameraPos);
    glUniform2fv(glGetUniformLocation(march.get(), "uRenderOrigin"), 1, glm::value_ptr(renderOrigin));
    glUniform1f(glGetUniformLocation(march.get(), "uCloudTime"), cloudTime);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, blurFbo_.get());
    glUseProgram(blur.get());
    glBindTextureUnit(10, color_.get());
    glBindTextureUnit(11, limit_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glViewport(0, 0, size.x, size.y);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);  // + light, behind x transmittance
    glUseProgram(up.get());
    setCommon(up, invViewProj, cameraPos);
    glBindTextureUnit(10, blurred_.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}
