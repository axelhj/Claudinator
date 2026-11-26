// Skinned characters (GL): one rig's mesh (anim::Rig, bind space) with its joint indices and
// weights, drawn instanced; every character's joint matrices go in one storage buffer
// (shaders/skin.glsl). Characters are set each frame as a world origin plus joint matrices
// relative to it; draw() turns them into render space and uploads them once per frame.
#pragma once

#include "anim/rig.hpp"
#include "gl.hpp"

#include <glm/glm.hpp>

#include <vector>

class Skinned {
public:
    // Uploads the rig's mesh. Extra joints past the rig's (items) may follow in each set.
    void init(const anim::Rig& rig, const std::vector<anim::SkinVertex>& extra, int jointsPerCharacter);
    bool ready() const { return count_ > 0; }
    // Replaces the characters drawn: origins[i] gets matrices [i * joints, (i + 1) * joints).
    void set(std::vector<glm::dvec3> origins, std::vector<glm::mat4> joints);
    // Once per frame, before the passes: matrices to render space, into the storage buffer.
    void prepare(glm::dvec3 renderOrigin);
    // Draws every character with `program` (pbr or shadow); returns triangles drawn.
    long long draw(const gl::Program& program) const;

private:
    gl::Buffer mesh_, skin_, joints_;
    gl::VertexArray vao_;
    GLsizei count_ = 0;
    int perCharacter_ = 0;
    std::vector<glm::dvec3> origins_;
    std::vector<glm::mat4> local_, render_;
};
