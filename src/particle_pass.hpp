// Smoke and fire (GL): fx::Particles drawn as camera-facing quads after the opaque scene and
// the sea, depth-tested but not written. Sorted back to front each frame and blended
// premultiplied: smoke over what is behind it (lit by the sun from the side it faces), fire
// added as light. Puffy round edges, and faded where a quad cuts into the scene (soft
// particles: the scene depth is the copy Ocean made). Read by particle.vert from a storage
// buffer, two vec4 per particle (no vertex format).
#pragma once

#include "fx/particles.hpp"
#include "gl.hpp"

#include <glm/glm.hpp>

#include <vector>

class ParticlePass {
public:
    gl::Program program;  // compiled (and hot-reloaded) by the Renderer

    void set(const std::vector<fx::Particle>& particles) { particles_ = particles; }
    // Into the bound HDR framebuffer; reversed Z (GL_GREATER) as the scene was drawn.
    void draw(const glm::mat4& view, const glm::mat4& viewProj, glm::dvec3 renderOrigin, glm::vec3 eye, float near,
              float far, GLuint sceneDepth, GLuint emptyVao);

private:
    std::vector<fx::Particle> particles_;
    std::vector<glm::vec4> data_;  // centre (render space) and size; kind, fade, shade, seed
    gl::Buffer buffer_;
    std::size_t capacity_ = 0;  // bytes
};
