#include "renderer.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <cstddef>
#include <cstdio>
#include <vector>

namespace {

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 color;  // linear RGB
};

// One quad centred at c spanning ±u, ±v. Counter-clockwise seen from n = u×v.
void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, glm::vec3 color) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const glm::vec3 p[4] = {c - u - v, c + u - v, c + u + v, c - u + v};
    for (int i : {0, 1, 2, 0, 2, 3}) out.push_back({p[i], n, color});
}

// Axis-aligned box from its centre and half extents.
void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, glm::vec3 color) {
    const glm::vec3 x{h.x, 0, 0}, y{0, h.y, 0}, z{0, 0, h.z};
    addQuad(out, c + x, -z, y, color);  // +X
    addQuad(out, c - x, z, y, color);   // -X
    addQuad(out, c + y, z, x, color);   // +Y
    addQuad(out, c - y, x, z, color);   // -Y
    addQuad(out, c + z, x, y, color);   // +Z
    addQuad(out, c - z, -x, y, color);  // -Z
}

std::vector<Vertex> buildTestScene() {
    std::vector<Vertex> v;
    addQuad(v, {0, 0, 0}, {0, 0, 100}, {100, 0, 0}, {0.20f, 0.28f, 0.12f});  // 200 m ground
    addBox(v, {0, 4, 0}, {4, 4, 4}, {0.60f, 0.22f, 0.12f});                   // one 8 m tile
    addBox(v, {10, 1, 6}, {1, 1, 1}, {0.70f, 0.70f, 0.68f});                  // 2 m scale ref
    return v;
}

}  // namespace

bool Renderer::init(const std::string& shaderDir) {
    shaderDir_ = shaderDir;
    reloadShaders();
    if (!program_) return false;

    const std::vector<Vertex> verts = buildTestScene();
    vertexCount_ = static_cast<GLsizei>(verts.size());

    GLuint id = 0;
    glCreateBuffers(1, &id);
    vertices_ = gl::Buffer(id);
    glNamedBufferStorage(id, static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)),
                         verts.data(), 0);

    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    glVertexArrayVertexBuffer(id, 0, vertices_.get(), 0, sizeof(Vertex));
    const GLuint offsets[3] = {offsetof(Vertex, pos), offsetof(Vertex, normal),
                               offsetof(Vertex, color)};
    for (GLuint a = 0; a < 3; ++a) {
        glEnableVertexArrayAttrib(id, a);
        glVertexArrayAttribFormat(id, a, 3, GL_FLOAT, GL_FALSE, offsets[a]);
        glVertexArrayAttribBinding(id, a, 0);
    }
    return true;
}

void Renderer::reloadShaders() {
    std::string log;
    gl::Program p = gl::compileProgram(shaderDir_, "pbr.vert", "pbr.frag", log);
    if (!p) {
        std::fprintf(stderr, "shader reload failed, keeping previous program:\n%s\n", log.c_str());
        return;
    }
    program_ = std::move(p);
    std::printf("shaders loaded\n");
    std::fflush(stdout);
}

void Renderer::draw(const Camera& camera, int width, int height) {
    glViewport(0, 0, width, height);
    glClearColor(0.53f, 0.74f, 0.92f, 1.0f);  // sunny sky blue (sRGB)
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    const float aspect = height > 0 ? float(width) / float(height) : 1.0f;
    const glm::mat4 viewProj = camera.proj(aspect) * camera.view();
    glUseProgram(program_.get());
    glUniformMatrix4fv(glGetUniformLocation(program_.get(), "uViewProj"), 1, GL_FALSE,
                       glm::value_ptr(viewProj));
    glBindVertexArray(vao_.get());
    glDrawArrays(GL_TRIANGLES, 0, vertexCount_);
    glBindVertexArray(0);

    glDisable(GL_CULL_FACE);  // leave state the way ImGui expects
    glDisable(GL_DEPTH_TEST);
}
