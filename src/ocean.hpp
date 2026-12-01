// The sea pass (GL). After the opaque scene is drawn into the multisampled HDR target, the
// scene's depth is copied (sample 0) into a single-sample texture, and the nested sea grids
// (shaders/ocean.vert/.frag) is drawn over it with dual-source blending: the shader reads the
// copied depth to know how much water lies in front of the ground (colour, clarity, foam).
#pragma once

#include "gl.hpp"
#include "vehicle_draw.hpp"

#include <span>

#include <glm/glm.hpp>

class Ocean {
public:
    gl::Program program;  // compiled (and hot-reloaded) by the Renderer

    // Copies the depth attachment of `sceneFbo` (size × size pixels, any sample count).
    void copyDepth(GLuint sceneFbo, glm::ivec2 size);
    GLuint depth() const { return depth_.get(); }  // the copy (the clouds read it too)
    // Draws into the bound framebuffer. Matrices and positions are in render space; renderOrigin
    // is the world xz of its origin, so the waves stay put in the world.
    void draw(const glm::mat4& viewProj, glm::vec3 cameraPos, glm::dvec2 renderOrigin,
              float seconds, float cloudSeconds, GLuint envMap, GLuint emptyVao, std::span<const BoatWake> wake) const;

private:
    gl::Texture depth_;
    gl::Framebuffer fbo_;
    glm::ivec2 size_{0, 0};
};
