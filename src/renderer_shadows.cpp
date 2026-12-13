                                                                                       
#include "renderer.hpp"

#include <glm/gtc/type_ptr.hpp>

namespace {

                                                                                 
const glm::mat4 kClipToTexture{0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 0.5f, 0, 0.5f, 0.5f, 0.5f, 1};

void setMat4(const gl::Program& p, const char* name, const glm::mat4& m) {
    glUniformMatrix4fv(glGetUniformLocation(p.get(), name), 1, GL_FALSE, glm::value_ptr(m));
}
void setVec3(const gl::Program& p, const char* name, glm::vec3 v) {
    glUniform3fv(glGetUniformLocation(p.get(), name), 1, glm::value_ptr(v));
}

}              

void Renderer::createShadowMap() {
    GLuint id = 0;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    shadowMap_ = gl::Texture(id);
    glTextureStorage3D(id, 1, GL_DEPTH_COMPONENT32F, shadow::kMapSize, shadow::kMapSize,
                       shadow::kCascades);
                                                                   
    glTextureParameteri(id, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(id, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                                                                                         
    glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1, 1, 1, 1};
    glTextureParameterfv(id, GL_TEXTURE_BORDER_COLOR, border);

    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    shadowOpacity_ = gl::Texture(id);
    glTextureStorage3D(id, 1, GL_R16F, shadow::kMapSize, shadow::kMapSize, shadow::kCascades);
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float clearOpacity[4] = {0, 0, 0, 0};
    glTextureParameterfv(id, GL_TEXTURE_BORDER_COLOR, clearOpacity);
    for (int i = 0; i < shadow::kCascades; ++i) {
        glCreateFramebuffers(1, &id);
        shadowFbos_[i] = gl::Framebuffer(id);
        glNamedFramebufferTextureLayer(id, GL_DEPTH_ATTACHMENT, shadowMap_.get(), 0, i);
        glNamedFramebufferTextureLayer(id, GL_COLOR_ATTACHMENT0, shadowOpacity_.get(), 0, i);
        glNamedFramebufferDrawBuffer(id, GL_COLOR_ATTACHMENT0);
        glNamedFramebufferReadBuffer(id, GL_NONE);
        if (glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::fprintf(stderr, "shadow framebuffer %d incomplete\n", i);
            std::abort();
        }
    }
}

std::array<glm::mat4, shadow::kCascades> Renderer::drawShadows(const Camera& camera,
                                                               float aspect,
                                                               glm::dvec3 renderOrigin) {
    // At a steady view only caster animation changes. Keep the matching matrix and map
    // together between refreshes; turns, translations and origin rebases refresh immediately.
    if (treeDetail_.farDistance() < gen::kTreeFar * .98f && now_ >= shadowTime_ && now_ - shadowTime_ < 1.0 / 30.0 &&
        shadowLens_ == glm::vec2(aspect, camera.fovY) && renderOrigin == shadowOrigin_ && glm::distance(eye_, shadowEye_) < .3f &&
        glm::dot(camera.forward(), shadowForward_) > .9999f) return cachedShadow_;
    shadowLens_ = {aspect, camera.fovY};
    shadowOrigin_ = renderOrigin;
    shadowEye_ = eye_;
    shadowForward_ = camera.forward();
    shadowTime_ = now_;
    const auto cascades = shadow::fitCascades(camera.pos, camera.forward(), camera.fovY, aspect);
    std::array<glm::mat4, shadow::kCascades> toTexture{};

    glViewport(0, 0, shadow::kMapSize, shadow::kMapSize);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);                                                         
    glUseProgram(shadow_.get());
    setVec3(shadow_, "uFacing", shadow::kSunDir);
    setVec3(shadow_, "uEye", eye_);
    glBindTextureUnit(6, impostors_.albedo());
    glBindTextureUnit(7, impostors_.normal());
    for (int i = 0; i < shadow::kCascades; ++i) {
        const float clearDepth = 1.0f;
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbos_[i].get());
        glClearNamedFramebufferfv(shadowFbos_[i].get(), GL_DEPTH, 0, &clearDepth);
        const float clearOpacity[4] = {0, 0, 0, 0};
        glClearNamedFramebufferfv(shadowFbos_[i].get(), GL_COLOR, 0, clearOpacity);
        setMat4(shadow_, "uLightViewProj", cascades[i].viewProj);
                                                                                                
        drawMeshes(shadow_, cascades[i].viewProj, 1 + i, renderOrigin, false, false);
        toTexture[i] = kClipToTexture * cascades[i].viewProj;
        shadowTexel_[i] = cascades[i].texelWorld;
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_DEPTH_TEST);
    cachedShadow_ = toTexture;
    return toTexture;
}
