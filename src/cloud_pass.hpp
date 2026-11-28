// The cloud pass (GL) at half resolution: clouds.frag marches into a half-size target (light,
// transmittance, and the march limit it used, i.e. the scene's depth), cloud_blur.frag
// averages its jitter away at half size (3x3, by the limits), then cloud_up.frag
// composites it over the HDR target, blended (ONE, SRC_ALPHA), weighting the four half-size
// texels round each pixel by how near their limit is to the pixel's own: clouds keep to the
// edges of buildings and hills. About a third of the cost of marching every pixel.
#pragma once

#include "gl.hpp"

#include <glm/glm.hpp>

class CloudPass {
public:
    gl::Program march, blur, up;  // compiled (and hot-reloaded) by the Renderer

    // Draws over `targetFbo` (size pixels). sceneDepth: the resolved opaque depth (Ocean).
    // Leaves `targetFbo` bound, blending off.
    void draw(GLuint targetFbo, glm::ivec2 size, const glm::mat4& invViewProj, glm::vec3 cameraPos,
              glm::vec2 renderOrigin, float cloudTime, GLuint sceneDepth, GLuint cloudMap, GLuint emptyVao);

private:
    gl::Texture color_, limit_, blurred_;
    gl::Framebuffer fbo_, blurFbo_;
    glm::ivec2 size_{0, 0};
};
