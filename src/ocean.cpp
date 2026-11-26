#include "ocean.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cstdio>
#include <cstdlib>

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
                 float seconds, float cloudSeconds, GLuint envMap, GLuint emptyVao) const {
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
    glUniform1f(glGetUniformLocation(p, "uCloudTime"), cloudSeconds);
    glBindTextureUnit(2, envMap);
    glBindTextureUnit(5, depth_.get());

    // Depth-tested against the scene but not written: nothing after it needs the sea's depth.
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC1_COLOR);
    glBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
}
