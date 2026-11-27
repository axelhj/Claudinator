#include "sky.hpp"

#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

bool Sky::bakeClouds(const std::string& shaderDir) {
    std::string log;
    const gl::Program program = gl::compileProgram(shaderDir, "fullscreen.vert", "bake_clouds.frag", log);
    if (!program) {
        std::fprintf(stderr, "bake_clouds.frag failed, keeping previous clouds:\n%s\n", log.c_str());
        return false;
    }
    GLuint id = 0;
    if (!cloudMap_) {
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        cloudMap_ = gl::Texture(id);
        glTextureStorage2D(id, 10, GL_RGBA16F, kCloudSize, kCloudSize);
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    glCreateFramebuffers(1, &id);
    const gl::Framebuffer fbo(id);
    glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0, cloudMap_.get(), 0);
    glCreateVertexArrays(1, &id);
    const gl::VertexArray emptyVao(id);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo.get());
    glViewport(0, 0, kCloudSize, kCloudSize);
    glUseProgram(program.get());
    glBindVertexArray(emptyVao.get());
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenerateTextureMipmap(cloudMap_.get());
    return true;
}

bool Sky::bake(const std::string& shaderDir) {
    bakeClouds(shaderDir);
    std::string log;
    gl::Program program = gl::compileProgram(shaderDir, "fullscreen.vert", "bake_sky.frag", log);
    if (!program) {
        std::fprintf(stderr, "bake_sky.frag failed, keeping previous sky:\n%s\n", log.c_str());
        return false;
    }
    program_ = std::move(program);

    GLuint id = 0;
    if (!envMap_) {
        glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &id);
        envMap_ = gl::Texture(id);
        glTextureStorage2D(id, kEnvLevels, GL_RGBA16F, kEnvSize, kEnvSize);
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glCreateFramebuffers(1, &id);
        fbo_ = gl::Framebuffer(id);
        glCreateVertexArrays(1, &id);
        emptyVao_ = gl::VertexArray(id);
    }
    refresh(glm::vec3(0.0f), 0.0f);

    constexpr int kSize = kEnvSize >> kShLevel;
    std::vector<glm::vec4> texels(6 * kSize * kSize);
    glGetTextureSubImage(envMap_.get(), kShLevel, 0, 0, 0, kSize, kSize, 6, GL_RGBA, GL_FLOAT,
                         GLsizei(texels.size() * sizeof(glm::vec4)), texels.data());
    irradiance_ = sh::toIrradiance(sh::project(texels, kSize));
    return true;
}

void Sky::refresh(glm::vec3 eye, float cloudSeconds) {
    if (!program_) return;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_.get());
    glViewport(0, 0, kEnvSize, kEnvSize);
    glUseProgram(program_.get());
    glBindVertexArray(emptyVao_.get());
    glBindTextureUnit(8, cloudMap_.get());
    glUniform3fv(glGetUniformLocation(program_.get(), "uEye"), 1, &eye.x);
    glUniform1f(glGetUniformLocation(program_.get(), "uCloudTime"), cloudSeconds);
    const GLint faceLoc = glGetUniformLocation(program_.get(), "uFace");
    for (int face = 0; face < 6; ++face) {
        glNamedFramebufferTextureLayer(fbo_.get(), GL_COLOR_ATTACHMENT0, envMap_.get(), 0, face);
        if (glCheckNamedFramebufferStatus(fbo_.get(), GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "sky framebuffer incomplete\n");
            std::abort();
        }
        glUniform1i(faceLoc, face);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // Box-filtered mips stand in for a GGX prefilter: the sky is smooth and the sun disc is
    // not in the map (pbr.frag lights the sun analytically).
    glGenerateTextureMipmap(envMap_.get());
}
