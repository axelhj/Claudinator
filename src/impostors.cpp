#include "impostors.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstdio>
#include <cstdlib>

namespace {

gl::Texture makeArray(GLenum format, int levels, int layers) {
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    glTextureStorage3D(id, levels, format, Impostors::kSize, Impostors::kSize, layers);
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return gl::Texture(id);
}

}  // namespace

bool Impostors::bake(const std::string& shaderDir, const Instancing& plants, GLuint materialAlbedo) {
    std::string log;
    const gl::Program program = gl::compileProgram(shaderDir, "pbr.vert", "bake_impostor.frag", log);
    if (!program) {
        std::fprintf(stderr, "bake_impostor.frag failed, keeping previous impostors:\n%s\n", log.c_str());
        return false;
    }
    const int layers = 2 * gen::kModelCount;
    if (!albedo_) {
        albedo_ = makeArray(GL_SRGB8_ALPHA8, kLevels, layers);
        normal_ = makeArray(GL_RGBA8, kLevels, layers);
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        depth_ = gl::Texture(id);
        glTextureStorage2D(id, 1, GL_DEPTH_COMPONENT24, kSize, kSize);
        glCreateFramebuffers(1, &id);
        fbo_ = gl::Framebuffer(id);
        const GLenum buffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(id, 2, buffers);
        glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, depth_.get(), 0);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_.get());
    glViewport(0, 0, kSize, kSize);
    glEnable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glUseProgram(program.get());
    glBindTextureUnit(3, materialAlbedo);
    const auto uniform = [&](const char* name) { return glGetUniformLocation(program.get(), name); };
    glUniform3f(uniform("uOffset"), 0.0f, 0.0f, 0.0f);
    glUniform3f(uniform("uTint"), 1.0f, 1.0f, 1.0f);
    const glm::mat3 sideView(1.0f);
    const glm::mat3 topView(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));  // n -> (x, -z, y)
    for (int m = 0; m < gen::kModelCount; ++m) {
        if (!gen::hasImpostor(gen::Model(m))) continue;
        const gen::ImpostorFrame f = gen::impostorFrame(gen::plantMesh(gen::Model(m), 0));
        const float r = f.radius, h = f.top - f.bottom, mid = 0.5f * (f.top + f.bottom);
        for (int view = 0; view < 2; ++view) {
            const int layer = 2 * m + view;
            glNamedFramebufferTextureLayer(fbo_.get(), GL_COLOR_ATTACHMENT0, albedo_.get(), 0, layer);
            glNamedFramebufferTextureLayer(fbo_.get(), GL_COLOR_ATTACHMENT1, normal_.get(), 0, layer);
            if (glCheckNamedFramebufferStatus(fbo_.get(), GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                std::fprintf(stderr, "impostor framebuffer incomplete\n");
                std::abort();
            }
            // Empty texels are 0 (albedo is premultiplied by coverage; impostor.glsl divides).
            const float albedo[4] = {0.0f, 0.0f, 0.0f, 0.0f}, normal[4] = {0.5f, 0.5f, 1.0f, 0.0f};
            const float depth = 1.0f;
            glClearNamedFramebufferfv(fbo_.get(), GL_COLOR, 0, albedo);
            glClearNamedFramebufferfv(fbo_.get(), GL_COLOR, 1, normal);
            glClearNamedFramebufferfv(fbo_.get(), GL_DEPTH, 0, &depth);
            glm::mat4 viewProj;
            if (view == 0)
                viewProj = glm::ortho(-r, r, -0.5f * h, 0.5f * h, 0.1f, 2.0f * r + 20.0f) *
                           glm::lookAt(glm::vec3(0, mid, r + 10.0f), glm::vec3(0, mid, 0), glm::vec3(0, 1, 0));
            else
                viewProj = glm::ortho(-r, r, -r, r, 0.1f, h + 20.0f) *
                           glm::lookAt(glm::vec3(0, f.top + 10.0f, 0), glm::vec3(0, f.bottom, 0), glm::vec3(0, 0, -1));
            glUniformMatrix4fv(uniform("uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
            glUniformMatrix3fv(uniform("uBakeView"), 1, GL_FALSE, glm::value_ptr(view == 0 ? sideView : topView));
            plants.drawModel(gen::Model(m), 0, program);
        }
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenerateTextureMipmap(albedo_.get());
    glGenerateTextureMipmap(normal_.get());
    return true;
}
