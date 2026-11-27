#include "materials.hpp"

#include <cstdio>
#include <cstdlib>

namespace {

gl::Texture createArray(GLenum format, int layers = kMaterialCount, int size = Materials::kSize,
                        int levels = Materials::kLevels) {
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    glTextureStorage3D(id, levels, format, size, size, layers);
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameterf(id, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);  // ground at grazing angles
    return gl::Texture(id);
}

}  // namespace

bool Materials::bakeLeaves(const std::string& shaderDir) {
    std::string log;
    const gl::Program program = gl::compileProgram(shaderDir, "fullscreen.vert", "bake_leaves.frag", log);
    if (!program) {
        std::fprintf(stderr, "bake_leaves.frag failed, keeping previous leaves:\n%s\n", log.c_str());
        return false;
    }
    if (!leaves_) leaves_ = createArray(GL_RG8, kLeafLayers, kLeafSize, kLeafLevels);
    GLuint id = 0;
    glCreateFramebuffers(1, &id);
    const gl::Framebuffer fbo(id);
    glCreateVertexArrays(1, &id);
    const gl::VertexArray emptyVao(id);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo.get());
    glViewport(0, 0, kLeafSize, kLeafSize);
    glUseProgram(program.get());
    glBindVertexArray(emptyVao.get());
    const GLint layerLoc = glGetUniformLocation(program.get(), "uLayer");
    for (int layer = 0; layer < kLeafLayers; ++layer) {
        glNamedFramebufferTextureLayer(fbo.get(), GL_COLOR_ATTACHMENT0, leaves_.get(), 0, layer);
        glUniform1i(layerLoc, layer);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenerateTextureMipmap(leaves_.get());
    return true;
}

bool Materials::bake(const std::string& shaderDir) {
    bakeLeaves(shaderDir);
    std::string log;
    const gl::Program program =
        gl::compileProgram(shaderDir, "fullscreen.vert", "bake_material.frag", log);
    if (!program) {
        std::fprintf(stderr, "bake_material.frag failed, keeping previous materials:\n%s\n",
                     log.c_str());
        return false;
    }

    GLuint id = 0;
    if (!albedo_) {
        albedo_ = createArray(GL_SRGB8_ALPHA8);
        detail_ = createArray(GL_RGBA8);
        glCreateFramebuffers(1, &id);
        fbo_ = gl::Framebuffer(id);
        const GLenum buffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(id, 2, buffers);
    }

    glCreateVertexArrays(1, &id);
    const gl::VertexArray emptyVao(id);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_.get());
    glViewport(0, 0, kSize, kSize);
    glEnable(GL_FRAMEBUFFER_SRGB);  // encode albedo to sRGB on write
    glUseProgram(program.get());
    glBindVertexArray(emptyVao.get());
    glUniform1i(glGetUniformLocation(program.get(), "uSize"), kSize);
    const GLint materialLoc = glGetUniformLocation(program.get(), "uMaterial");
    for (int layer = 0; layer < kMaterialCount; ++layer) {
        glNamedFramebufferTextureLayer(fbo_.get(), GL_COLOR_ATTACHMENT0, albedo_.get(), 0, layer);
        glNamedFramebufferTextureLayer(fbo_.get(), GL_COLOR_ATTACHMENT1, detail_.get(), 0, layer);
        if (glCheckNamedFramebufferStatus(fbo_.get(), GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "material framebuffer incomplete\n");
            std::abort();
        }
        glUniform1i(materialLoc, layer);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenerateTextureMipmap(albedo_.get());
    glGenerateTextureMipmap(detail_.get());
    return true;
}
