// Skinned meshes (GL): one mesh whose vertices are bound to joints (a character's rig, or a
// car's body and wheels), drawn instanced; every instance's joint matrices go in one storage
// buffer (shaders/skin.glsl). Instances are set each frame as a world origin plus joint
// matrices relative to it; prepare() turns them into render space and uploads them.
#pragma once

#include "anim/rig.hpp"
#include "gl.hpp"

#include <glm/glm.hpp>

#include <vector>

class Skinned {
public:
    // Uploads the mesh; each instance has `jointsPerInstance` matrices.
    void init(const std::vector<anim::SkinVertex>& vertices, int jointsPerInstance);
    bool ready() const { return count_ > 0; }
    // Replaces the instances drawn: origins[i] gets matrices [i * joints, (i + 1) * joints)
    // and tints[i] on its Material::CarPaint parts (white if tints is short).
    void set(std::vector<glm::dvec3> origins, std::vector<glm::mat4> joints, std::vector<glm::vec4> tints = {});
    // Once per frame, before the passes: matrices to render space, into the storage buffer.
    void prepare(glm::dvec3 renderOrigin);
    // Draws every character with `program` (pbr or shadow); returns triangles drawn.
    long long draw(const gl::Program& program) const;

private:
    gl::Buffer mesh_, skin_, joints_, tints_;
    gl::VertexArray vao_;
    GLsizei count_ = 0;
    int perCharacter_ = 0;
    std::vector<glm::dvec3> origins_;
    std::vector<glm::mat4> local_, render_;
    std::vector<glm::vec4> tint_;
};
