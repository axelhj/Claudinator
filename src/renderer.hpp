// Draws the scene: 2 sun shadow cascades (depth array, see shadow.hpp), then forward PBR into
// a 4x MSAA HDR target (sky first, then textured geometry lit by sun + baked sky light, with
// height fog), then tonemap to the window. The test scene is buildTestScene() (scene.hpp).
#pragma once

#include "camera.hpp"
#include "gl.hpp"
#include "materials.hpp"
#include "shadow.hpp"
#include "sky.hpp"

#include <glm/glm.hpp>

#include <array>
#include <string>

class Renderer {
public:
    static constexpr int kMsaaSamples = 4;

    // Loads shaders from `shaderDir` and uploads the test scene. False if shaders fail.
    bool init(const std::string& shaderDir);
    // Recompiles shaders and re-bakes sky + materials (F5). Keeps the previous program or bake
    // if a new one fails.
    void reloadShaders();
    // Leaves the window framebuffer bound with the tonemapped image in it.
    void draw(const Camera& camera, int width, int height);

private:
    void resizeTarget(glm::ivec2 size);
    void createShadowMap();
    // Renders every cascade; returns world -> [0,1]^3 shadow-map matrices for pbr.frag.
    std::array<glm::mat4, shadow::kCascades> drawShadows(const Camera& camera, float aspect);

    std::string shaderDir_;
    gl::Program pbr_, sky_, tonemap_, shadow_;
    Sky skyBake_;  // environment cubemap + SH irradiance
    Materials materials_;

    // Sun shadow cascades: one layer of a depth array each, one FBO per layer.
    gl::Texture shadowMap_;
    std::array<gl::Framebuffer, shadow::kCascades> shadowFbos_;
    std::array<float, shadow::kCascades> shadowTexel_{};
    gl::Buffer vertices_;
    gl::VertexArray vao_;
    gl::VertexArray emptyVao_;  // for fullscreen passes (core profile needs a VAO bound)
    GLsizei vertexCount_ = 0;

    // Multisampled linear HDR colour + depth.
    gl::Texture hdrColor_, hdrDepth_;
    gl::Framebuffer hdrFbo_;
    glm::ivec2 targetSize_{0, 0};
};
