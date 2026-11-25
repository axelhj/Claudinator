// Draws the scene. Stage 1a: forward PBR into a 4x MSAA HDR target (sky first, then
// geometry with height fog), then a tonemap pass to the window.
// Test scene: an 8 m cube, a 2 m box, a roughness/metal sphere row, distant fog markers.
#pragma once

#include "camera.hpp"
#include "gl.hpp"

#include <glm/glm.hpp>

#include <string>

class Renderer {
public:
    static constexpr int kMsaaSamples = 4;

    // Loads shaders from `shaderDir` and uploads the test scene. False if shaders fail.
    bool init(const std::string& shaderDir);
    // Recompiles shaders (F5). Keeps the previous program if a new one fails.
    void reloadShaders();
    // Leaves the window framebuffer bound with the tonemapped image in it.
    void draw(const Camera& camera, int width, int height);

private:
    void resizeTarget(glm::ivec2 size);

    std::string shaderDir_;
    gl::Program pbr_, sky_, tonemap_;
    gl::Buffer vertices_;
    gl::VertexArray vao_;
    gl::VertexArray emptyVao_;  // for fullscreen passes (core profile needs a VAO bound)
    GLsizei vertexCount_ = 0;

    // Multisampled linear HDR colour + depth.
    gl::Texture hdrColor_, hdrDepth_;
    gl::Framebuffer hdrFbo_;
    glm::ivec2 targetSize_{0, 0};
};
