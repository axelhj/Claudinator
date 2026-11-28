#include "skinned.hpp"

#include "instancing.hpp"
#include "vehicle_draw.hpp"
#include "vertex_pack.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>
#include <utility>

namespace {

struct SkinAttrib {
    std::uint8_t joints[4];
    std::uint8_t weights[4];  // unorm
};

}  // namespace

void Skinned::init(const std::vector<anim::SkinVertex>& vertices, int jointsPerInstance) {
    std::vector<PackedVertex> verts;
    std::vector<SkinAttrib> skin;
    const auto add = [&](const anim::SkinVertex& v) {
        verts.push_back(pack::vertex({v.pos, v.normal, v.uv, v.color,
                                      std::uint32_t(v.material), v.windowId}));
        // Weights sum to exactly 255: the matrices carry the offset to the render origin, so
        // a sum off by 1/255 would move the vertex by 0.4% of that distance.
        SkinAttrib a{};
        int sum = 0, largest = 0;
        for (int k = 0; k < 4; ++k) {
            a.joints[k] = v.joints[k];
            a.weights[k] = std::uint8_t(glm::clamp(v.weights[k], 0.0f, 1.0f) * 255.0f + 0.5f);
            sum += a.weights[k];
            if (a.weights[k] > a.weights[largest]) largest = k;
        }
        a.weights[largest] = std::uint8_t(a.weights[largest] + 255 - sum);
        skin.push_back(a);
    };
    for (const anim::SkinVertex& v : vertices) add(v);
    count_ = GLsizei(verts.size());
    perCharacter_ = jointsPerInstance;

    GLuint id = 0;
    glCreateBuffers(1, &id);
    mesh_ = gl::Buffer(id);
    glNamedBufferStorage(id, GLsizeiptr(verts.size() * sizeof(PackedVertex)), verts.data(), 0);
    glCreateBuffers(1, &id);
    skin_ = gl::Buffer(id);
    glNamedBufferStorage(id, GLsizeiptr(skin.size() * sizeof(SkinAttrib)), skin.data(), 0);
    glCreateBuffers(1, &id);
    joints_ = gl::Buffer(id);
    glCreateBuffers(1, &id);
    tints_ = gl::Buffer(id);

    glCreateVertexArrays(1, &id);
    vao_ = gl::VertexArray(id);
    setPackedVertexFormat(id);
    glVertexArrayVertexBuffer(id, 0, mesh_.get(), 0, sizeof(PackedVertex));
    glEnableVertexArrayAttrib(id, 8);
    glVertexArrayAttribIFormat(id, 8, 4, GL_UNSIGNED_BYTE, offsetof(SkinAttrib, joints));
    glVertexArrayAttribBinding(id, 8, 2);
    glEnableVertexArrayAttrib(id, 9);
    glVertexArrayAttribFormat(id, 9, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(SkinAttrib, weights));
    glVertexArrayAttribBinding(id, 9, 2);
    glVertexArrayVertexBuffer(id, 2, skin_.get(), 0, sizeof(SkinAttrib));
}

void Skinned::set(std::vector<glm::dvec3> origins, std::vector<glm::mat4> joints, std::vector<glm::vec4> tints) {
    origins_ = std::move(origins);
    local_ = std::move(joints);
    tint_ = std::move(tints);
    tint_.resize(origins_.size(), glm::vec4(1.0f));
}

void Skinned::prepare(glm::dvec3 renderOrigin) {
    if (origins_.empty() || perCharacter_ == 0) return;
    render_.resize(local_.size());
    for (std::size_t i = 0; i < origins_.size(); ++i) {
        const glm::vec3 move(origins_[i] - renderOrigin);
        for (int j = 0; j < perCharacter_; ++j) {
            const std::size_t k = i * std::size_t(perCharacter_) + std::size_t(j);
            render_[k] = movedJoint(local_[k], move);  // a flat tyre's data stays (vehicle_draw.hpp)
        }
    }
    glNamedBufferData(joints_.get(), GLsizeiptr(render_.size() * sizeof(glm::mat4)), render_.data(),
                      GL_STREAM_DRAW);
    glNamedBufferData(tints_.get(), GLsizeiptr(tint_.size() * sizeof(glm::vec4)), tint_.data(), GL_STREAM_DRAW);
}

long long Skinned::draw(const gl::Program& program) const {
    if (count_ == 0 || origins_.empty()) return 0;
    const GLuint p = program.get();
    glUniform1i(glGetUniformLocation(p, "uSkinBase"), 0);
    glUniform1i(glGetUniformLocation(p, "uJointCount"), perCharacter_);
    glUniform3f(glGetUniformLocation(p, "uOffset"), 0.0f, 0.0f, 0.0f);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, joints_.get());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, tints_.get());
    glBindVertexArray(vao_.get());
    glDrawArraysInstanced(GL_TRIANGLES, 0, count_, GLsizei(origins_.size()));
    glUniform1i(glGetUniformLocation(p, "uSkinBase"), -1);
    return (long long)(count_ / 3) * (long long)origins_.size();
}
