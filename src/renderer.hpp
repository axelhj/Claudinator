// Draws the scene. Stage 0c: a lit cube (one 8 m tile) on a ground plane.
#pragma once

#include "camera.hpp"
#include "gl.hpp"

#include <string>

class Renderer {
public:
    // Loads shaders from `shaderDir` and uploads the test scene. False if shaders fail.
    bool init(const std::string& shaderDir);
    // Recompiles shaders (F5). Keeps the previous program if the new one fails.
    void reloadShaders();
    void draw(const Camera& camera, int width, int height);

private:
    std::string shaderDir_;
    gl::Program program_;
    gl::Buffer vertices_;
    gl::VertexArray vao_;
    GLsizei vertexCount_ = 0;
};
