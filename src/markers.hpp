// Mission markers in the world (GL): glowing see-through shapes drawn additively after the
// opaque scene, depth-tested but not written. A start's marker is a short thin glow over the
// giver's head (the map shows where starts are), and a ring round their feet;
// a checkpoint is a ring (a low wall kReach round, a band on the ground) with a column in the
// middle. Rebuilt on the CPU each frame (a handful of markers) in render space and read by
// marker.vert from a storage buffer (no vertex format).
#pragma once

#include "gl.hpp"
#include "missions/director.hpp"

#include <glm/glm.hpp>

#include <vector>

class Markers {
public:
    gl::Program program;  // compiled (and hot-reloaded) by the Renderer

    void set(std::vector<missions::Marker> markers) { markers_ = std::move(markers); }
    // Into the bound HDR framebuffer; reversed Z (GL_GREATER) as the scene was drawn.
    void draw(const glm::mat4& viewProj, glm::dvec3 renderOrigin, double seconds, GLuint emptyVao);

private:
    std::vector<missions::Marker> markers_;
    std::vector<glm::vec4> verts_;  // position, then premultiplied colour, per vertex
    gl::Buffer buffer_;
    std::size_t capacity_ = 0;  // bytes
};
